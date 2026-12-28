#include "capture/CaptureSession.h"

#include <atomic>

#include "capture/OverlayWindow.h"
#include "record/RecordControlBar.h"
#include "record/RecordController.h"
#include "ui/OverlayLayout.h"
#include "util/Logger.h"
#include "util/SaveDialog.h"

namespace snaplite::capture {
namespace {

std::atomic<bool> g_running{false};

// 无论从哪条路径返回都释放串行锁
struct RunningGuard
{
    ~RunningGuard() { g_running.store(false); }
};

// 默认录制控制：只负责弹出 MP4 另存为；状态通知走日志，测试可注入假实现
class SystemRecordControl : public CaptureSession::IRecordControl
{
public:
    bool ConfirmSavePath(HWND owner, const std::wstring& defaultName, std::wstring& path) override
    {
        return util::SystemSaveDialog().ShowVideo(owner, defaultName, path);
    }
    void OnState(const std::wstring& text) override { log::InfoW(L"录制状态：" + text); }
};

} // namespace

bool CaptureSession::IsRunning()
{
    return g_running.load();
}

CaptureSession::Outcome CaptureSession::Run(HINSTANCE inst, IScreenSource& source, IMonitorProvider* monitors,
                                            settings::Settings* settings)
{
    return Run(inst, source, monitors, Services{}, settings);
}

CaptureSession::Outcome CaptureSession::Run(HINSTANCE inst, IScreenSource& source,
                                            IMonitorProvider* monitors, Services services,
                                            settings::Settings* settings)
{
    Outcome outcome{};
    outcome.result = Result::Failed;
    Rect overlaySelection;   // 会话结束时的选区（仅用于日志）

    // 串行锁：会话未结束时忽略新的触发
    bool expected = false;
    if (!g_running.compare_exchange_strong(expected, true))
    {
        log::WarnW(L"截图会话已在运行，忽略本次触发");
        outcome.error = L"截图会话已在运行";
        return outcome;
    }
    RunningGuard guard;

    // 1. 先截图，再建窗口；截图失败不建窗口
    Image shot;
    VirtualScreen vs;
    if (!source.Capture(shot, vs) || shot.Empty())
    {
        log::ErrorW(L"截取虚拟屏失败");
        outcome.error = L"截取虚拟屏失败";
        return outcome;
    }

    // 2. 显示器布局：外部注入或系统
    std::vector<MonitorDesc> monitorList;
    if (monitors)
    {
        monitorList = monitors->Monitors();
    }
    else
    {
        SystemMonitorProvider system({vs.bounds.x, vs.bounds.y});
        monitorList = system.Monitors();
    }

    log::InfoW(L"截图会话开始：虚拟屏 " + ui::SizeLabelText(vs.bounds) +
               L"，显示器 " + std::to_wstring(monitorList.size()) + L" 个");

    // 3. 遮罩窗口 + 模态循环；复制和保存在遮罩窗口内完成，作用域结束即释放全屏位图和 D2D 资源
    {
        OverlayWindow overlay(inst, std::move(shot), vs, monitorList, services.clipboard, services.saveDialog,
                              settings);
        if (!overlay.Create())
        {
            outcome.error = L"初始化遮罩窗口失败";
            return outcome;
        }

        overlay.Run();
        overlaySelection = overlay.Selection();

        // 样式记忆：属性栏改动已写回内存设置，这里只在确有变化时落盘；失败只记日志
        if (settings && overlay.StyleChanged())
        {
            if (!settings::Save(*settings))
                log::WarnW(L"标注样式保存失败，本次会话的样式只在内存中生效");
        }

        switch (overlay.Reason())
        {
        case OverlayWindow::EndReason::Copied:
            outcome.result = Result::Copied;
            outcome.selection = overlaySelection;
            break;
        case OverlayWindow::EndReason::Saved:
            outcome.result = Result::Saved;
            outcome.selection = overlaySelection;
            outcome.savedPath = overlay.SavedPath();
            break;
        case OverlayWindow::EndReason::PanelDone:
            outcome.result = Result::PanelDone;
            outcome.notice = overlay.DoneNotice();
            break;
        case OverlayWindow::EndReason::Confirmed:
            outcome.result = Result::Confirmed;
            outcome.selection = overlaySelection;
            break;
        case OverlayWindow::EndReason::Cancelled:
            outcome.result = Result::Cancelled;
            break;
        default:
            // 消息循环异常退出：按失败处理
            log::ErrorW(L"遮罩消息循环异常退出");
            outcome.error = L"遮罩消息循环异常退出";
            break;
        }
    }

    const wchar_t* how = outcome.result == Result::Copied ? L"复制"
                        : outcome.result == Result::Saved ? L"保存"
                        : outcome.result == Result::Cancelled ? L"取消"
                        : outcome.result == Result::Confirmed ? L"确认"
                                                               : L"失败";
    std::wstring line = L"截图会话结束：";
    line += how;
    if (!overlaySelection.Empty())
        line += L"，选区 " + ui::SizeLabelText(overlaySelection);
    if (outcome.result == Result::Saved)
        line += L"，路径 " + outcome.savedPath;
    log::InfoW(line);
    return outcome;
}


// ============ v1.0.3 区域录制会话 ============
// 与 Run 共享 g_running 串行锁；遮罩销毁后先弹另存为，再启动双线程编码，
// 主线程只跑控制条消息循环与计时刷新，绝不访问 IMFSinkWriter。
CaptureSession::Outcome CaptureSession::RunRecord(HINSTANCE inst, IScreenSource& source,
                                                   const settings::Settings& settings,
                                                   IRecordControl* control)
{
    Outcome outcome{};
    outcome.result = Result::RecordFailed;

    bool expected = false;
    if (!g_running.compare_exchange_strong(expected, true))
    {
        log::WarnW(L"截图/录制会话已在运行，忽略本次触发");
        outcome.error = L"截图或录制会话已在运行";
        return outcome;
    }
    RunningGuard guard;

    // 1. 冻结底图（与截图会话一致：先截图再建遮罩，避免遮罩被录进冻结画面）
    Image shot;
    VirtualScreen vs;
    if (!source.Capture(shot, vs) || shot.Empty())
    {
        log::ErrorW(L"截取虚拟屏失败，录制中止");
        outcome.error = L"截取虚拟屏失败";
        return outcome;
    }
    SystemMonitorProvider system({vs.bounds.x, vs.bounds.y});
    const std::vector<MonitorDesc> monitors = system.Monitors();
    log::InfoW(L"录制会话开始：虚拟屏 " + ui::SizeLabelText(vs.bounds) +
               L"，显示器 " + std::to_wstring(monitors.size()) + L" 个");

    // 2. 录制模式框选；作用域结束即销毁遮罩（防自录关键约束）
    Rect localSel;
    {
        OverlayWindow overlay(inst, std::move(shot), vs, monitors, nullptr, nullptr, nullptr, true);
        if (!overlay.Create())
        {
            outcome.error = L"初始化录制遮罩窗口失败";
            return outcome;
        }
        overlay.Run();
        if (overlay.Reason() != OverlayWindow::EndReason::Record)
        {
            outcome.result = Result::Cancelled;
            log::InfoW(L"录制会话取消：未确认选区");
            return outcome;
        }
        localSel = overlay.Selection();
    }
    if (localSel.Empty())
    {
        outcome.error = L"录制区域为空";
        log::ErrorW(outcome.error);
        return outcome;
    }

    // 3. 遮罩销毁后才弹另存为；取消不启动录制、不产生文件
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::wstring path;
    SystemRecordControl defaultControl;
    IRecordControl& ctl = control ? *control : defaultControl;
    if (!ctl.ConfirmSavePath(nullptr, util::DefaultVideoSaveName(now), path) || path.empty())
    {
        outcome.result = Result::Cancelled;
        log::InfoW(L"录制取消：未选择保存路径");
        return outcome;
    }

    // 4. 局部坐标（截图位图）→ 屏幕 DC 绝对坐标（BitBlt 源），多显示器负坐标必须换算
    const Rect absSel{localSel.x + vs.bounds.x, localSel.y + vs.bounds.y, localSel.w, localSel.h};
    record::RecordController controller;
    std::wstring err;
    if (!controller.Start(absSel, settings.recordFps, settings.recordBitrateMbps, path, err))
    {
        outcome.error = err.empty() ? L"启动录制失败" : err;
        ctl.OnState(L"录制失败：" + outcome.error);
        return outcome;   // Start 已删除 0 字节目标文件
    }
    ctl.OnState(L"开始录制");

    // 5. 悬浮控制条：按钮回调只切状态，不做编码
    unsigned dpi = 96;
    if (const MonitorDesc* monitor = MonitorForRect(monitors, localSel))
        dpi = monitor->dpi;
    record::RecordControlBar bar;
    const bool barOk = bar.Create(inst, nullptr, localSel, dpi,
        [&controller] { controller.TogglePause(); },
        [&controller] { controller.RequestStop(); },
        [&controller] { controller.Discard(); });
    if (!barOk)
    {
        // 没有控制条就无法停止，必须放弃而不是留下一个停不下来的录制
        log::ErrorW(L"创建录制控制条失败，已放弃本次录制");
        controller.Discard();
        controller.WaitUntilFinished();
        outcome.result = Result::Cancelled;
        outcome.error = L"创建录制控制条失败";
        return outcome;
    }

    // 6. 主线程消息循环：50ms 轮询刷新计时与暂停态；Finalize 由 encoder 线程完成
    bool quit = false;
    while (controller.IsActive())
    {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                quit = true;
                controller.Discard();
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit)
            break;
        bar.UpdateElapsed(controller.ElapsedText());
        bar.SetPaused(controller.GetState() == record::State::Paused);
        if (controller.GetState() == record::State::Stopping)
            bar.SetProgress(-1);   // 收尾阶段无可测百分比，用不确定态 + 「正在生成视频」
        Sleep(50);
    }
    bar.Destroy();
    controller.WaitUntilFinished();

    // 7. 结果判定：放弃 = 取消，失败 = 中文原因，成功 = 路径用于托盘气泡
    if (controller.WasDiscarded() || quit)
    {
        outcome.result = Result::Cancelled;
        ctl.OnState(L"已放弃录制");
    }
    else if (controller.GetState() == record::State::Finished)
    {
        outcome.result = Result::Recorded;
        outcome.savedPath = path;
        outcome.selection = localSel;             // Outcome.selection 语义为截图位图局部坐标
        ctl.OnState(L"已生成视频：" + path);
        log::InfoW(L"录制完成：" + path + L"，写入 " +
                   std::to_wstring(controller.WrittenFrames()) + L" 帧，丢帧 " +
                   std::to_wstring(controller.DroppedFrames()));
    }
    else
    {
        outcome.error = controller.LastError();
        if (outcome.error.empty())
            outcome.error = L"录制失败，详见日志";
        ctl.OnState(L"录制失败：" + outcome.error);
    }
    if (quit)
        PostQuitMessage(0);        // 不吞掉录制期间收到的退出消息
    return outcome;
}

} // namespace snaplite::capture
