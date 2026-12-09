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

CaptureSession::Outcome CaptureSession::Run(HINSTANCE inst, IScreenSource& source,
                                            IMonitorProvider* monitors)
{
    Outcome outcome{Result::Failed, Rect{}};
    Rect overlaySelection;   // 会话结束时的选区（仅用于日志）

    // 串行锁：会话未结束时忽略新的触发
    bool expected = false;
    if (!g_running.compare_exchange_strong(expected, true))
    {
        log::WarnW(L"截图会话已在运行，忽略本次触发");
        return outcome;
    }
    RunningGuard guard;

    // 1. 先截图，再建窗口；截图失败不建窗口
    Image shot;
    VirtualScreen vs;
    if (!source.Capture(shot, vs) || shot.Empty())
    {
        log::ErrorW(L"截取虚拟屏失败");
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

    // 3. 遮罩窗口 + 模态循环；作用域结束即释放全屏位图和 D2D 资源
    {
        OverlayWindow overlay(inst, std::move(shot), vs, monitorList);
        if (!overlay.Create())
            return outcome;

        overlay.Run();
        overlaySelection = overlay.Selection();
        if (overlay.Reason() == OverlayWindow::EndReason::Confirmed)
        {
            outcome.result = Result::Confirmed;
            outcome.selection = overlay.Selection();
        }
        else if (overlay.Reason() == OverlayWindow::EndReason::Cancelled)
        {
            outcome.result = Result::Cancelled;
        }
    }

    const wchar_t* how = outcome.result == Result::Confirmed ? L"确认"
                        : outcome.result == Result::Cancelled ? L"取消"
                                                              : L"失败";
    std::wstring line = L"截图会话结束：";
    line += how;
    if (!overlaySelection.Empty())
        line += L"，选区 " + ui::SizeLabelText(overlaySelection);
    log::InfoW(line);
    return outcome;
}

} // namespace snaplite::capture
