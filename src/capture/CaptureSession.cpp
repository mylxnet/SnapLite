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

// 默认录制控制：状态通知走日志，测试可注入假实现
class SystemRecordControl : public CaptureSession::IRecordControl
{
public:
    void OnState(const std::wstring& text) override { log::InfoW(L"录制状态：" + text); }
};

// 已有选区与录制设置后的录制流程（两条入口共用）：启动编码 / 音频 → 边框/控制条消息循环 → 结果判定。
// 调用方必须持 g_running 串行锁，且遮罩窗口已经销毁（防自录）。
CaptureSession::Outcome StartRecording(HINSTANCE inst, const VirtualScreen& vs, const Rect& localSel,
                                       const std::vector<MonitorDesc>& monitors,
                                       CaptureSession::IRecordControl* control,
                                       const record::RecordOptions& options)
{
    using CS = CaptureSession;
    CS::Outcome outcome{};
    outcome.result = CS::Result::RecordFailed;
    const std::wstring path = record::JoinRecordPath(options.dir, options.fileName);
    if (localSel.Empty() || path.empty())
    {
        outcome.error = L"录制区域或保存路径为空";
        log::ErrorW(outcome.error);
        return outcome;
    }

    SystemRecordControl defaultControl;
    CS::IRecordControl& ctl = control ? *control : defaultControl;

    // 4. 局部坐标（截图位图）→ 屏幕 DC 绝对坐标（BitBlt 源），多显示器负坐标必须换算
    const Rect absSel{localSel.x + vs.bounds.x, localSel.y + vs.bounds.y, localSel.w, localSel.h};
    record::RecordControlBar bar;
    record::RecordController controller;
    std::wstring err;
    if (!controller.Start(absSel, options, options.pointerHighlight, err))
    {
        outcome.error = err.empty() ? L"启动录制失败" : err;
        ctl.OnState(L"录制失败：" + outcome.error);
        return outcome;   // Start 已删除 0 字节目标文件
    }
    ctl.OnState(L"开始录制");

    // 5. 选区边框 + 左上角录制控制条：按钮回调只切状态，不做编码
    unsigned dpi = 96;
    if (const MonitorDesc* monitor = MonitorForRect(monitors, localSel))
        dpi = monitor->dpi;
    const bool barOk = bar.Create(inst, nullptr, localSel, dpi,
        [&controller] { controller.TogglePause(); },
        [&controller] { controller.RequestStop(); },
        [&controller] { controller.Discard(); },
        options.audio != record::AudioMode::Off);
    if (!barOk)
    {
        // 没有控制条就无法停止，必须放弃而不是留下一个停不下来的录制
        log::ErrorW(L"创建录制边框/控制条失败，已放弃本次录制");
        controller.Discard();
        controller.WaitUntilFinished();
        outcome.result = CS::Result::Cancelled;
        outcome.error = L"创建录制边框/控制条失败";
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
        bar.SetAudioLevel(controller.GetAudioLevel());   // 仅在 UI 线程刷新电平条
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
        outcome.result = CS::Result::Cancelled;
        ctl.OnState(L"已放弃录制");
    }
    else if (controller.GetState() == record::State::Finished)
    {
        outcome.result = CS::Result::Recorded;
        outcome.savedPath = path;
        outcome.selection = localSel;             // Outcome.selection 语义为截图位图局部坐标
        ctl.OnState(L"已生成视频：" + path);
        log::InfoW(L"录制完成：" + path + L"，写入 " +
                   std::to_wstring(controller.WrittenFrames()) + L" 帧，丢帧 " +
                   std::to_wstring(controller.DroppedFrames()) + L"，音频块 " +
                   std::to_wstring(controller.WrittenAudioChunks()) + L"，丢弃音频块 " +
                   std::to_wstring(controller.DroppedAudioChunks()));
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


// ============ v1.0.4 区域录制会话 ============
// 与 Run 共享 g_running 串行锁；设置已在打开前确认，录制模式框选松手即进入待录制，
// 可调整选区，点左上角「开始录制」才开始；遮罩销毁后再启动编码 / 音频线程，
// 主线程只跑控制条消息循环与计时刷新，绝不访问 IMFSinkWriter。
CaptureSession::Outcome CaptureSession::RunRecord(HINSTANCE inst, IScreenSource& source,
                                                   const record::RecordOptions& options,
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

    // 2. 录制模式框选（松开即待录制）→ 调整选区 → 左上角「开始录制」；作用域结束销毁遮罩（防自录）
    Rect localSel;
    record::RecordOptions confirmed;
    {
        OverlayWindow overlay(inst, std::move(shot), vs, monitors, nullptr, nullptr, nullptr, true);
        overlay.SetRecordConfig(options);
        if (!overlay.Create())
        {
            outcome.error = L"初始化录制遮罩窗口失败";
            return outcome;
        }
        overlay.Run();
        if (overlay.Reason() != OverlayWindow::EndReason::Record)
        {
            outcome.result = Result::Cancelled;
            log::InfoW(L"录制会话取消：未开始录制");
            return outcome;
        }
        localSel = overlay.Selection();
        confirmed = overlay.RecordConfig();
    }
    return StartRecording(inst, vs, localSel, monitors, control, confirmed);
}

} // namespace snaplite::capture
