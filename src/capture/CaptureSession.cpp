#include "capture/CaptureSession.h"

#include <atomic>

#include "capture/OverlayWindow.h"
#include "ui/OverlayLayout.h"
#include "util/Logger.h"

namespace snaplite::capture {
namespace {

std::atomic<bool> g_running{false};

// 无论从哪条路径返回都释放串行锁
struct RunningGuard
{
    ~RunningGuard() { g_running.store(false); }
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

} // namespace snaplite::capture
