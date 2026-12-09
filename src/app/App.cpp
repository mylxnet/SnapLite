#include "app/App.h"

#include "app/InstanceGuard.h"
#include "capture/CaptureSession.h"
#include "ui/OverlayLayout.h"
#include "util/Logger.h"

namespace snaplite::app {
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteAppWindow";
constexpr int kHotkeyId = 1;
App* g_app = nullptr;

} // namespace

App::App(HINSTANCE instance, const settings::Settings& settings)
    : instance_(instance),
      settings_(settings)
{
}

App::~App()
{
    g_app = nullptr;
}

UINT App::TaskbarCreatedMessage()
{
    static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}

int App::Run()
{
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = 0;
    wc.lpfnWndProc = &App::WndProc;
    wc.hInstance = instance_;
    wc.hCursor = nullptr;
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册窗口类失败");
        return 1;
    }

    // 隐藏的普通顶层窗口：HWND_MESSAGE 窗口无法收到 PostMessage(HWND_BROADCAST)
    g_app = this;
    hwnd_ = CreateWindowExW(0, kWindowClass, L"SnapLite", WS_OVERLAPPEDWINDOW,
                            0, 0, 0, 0, nullptr, nullptr, instance_, nullptr);
    if (!hwnd_)
    {
        log::ErrorW(L"创建消息窗口失败");
        return 1;
    }

    tray_.SetTarget(hwnd_, instance_);
    hotkeys_.SetTarget(hwnd_, kHotkeyId);
    if (!tray_.Add())
        log::ErrorW(L"托盘图标初始化失败");

    const ParseResult parsed = ParseHotkey(settings_.hotkey);
    if (parsed.ok)
    {
        std::wstring error;
        if (!hotkeys_.Register(parsed.def, &error))
            tray_.ShowBalloon(L"SnapLite", L"快捷键 " + parsed.def.Serialize() +
                              L" 注册失败，请到设置中更换");
        else
            tray_.ShowBalloon(L"SnapLite", L"已就绪，按 " +
                              parsed.def.Serialize() + L" 截图");
    }
    else
    {
        log::WarnW(L"设置中的快捷键无法解析：" + settings_.hotkey);
        tray_.ShowBalloon(L"SnapLite", L"快捷键配置无效，请到设置中更换");
    }

    log::InfoW(L"SnapLite 已就绪");

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    hotkeys_.Unregister();
    tray_.Remove();
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    return 0;
}

LRESULT App::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)hwnd;

    if (msg == GetWakeupMessage())
    {
        log::InfoW(L"收到第二实例的唤醒消息");
        tray_.ShowBalloon(L"SnapLite", L"SnapLite 已在后台运行");
        return 0;
    }

    if (msg == TaskbarCreatedMessage())
    {
        tray_.Rebuild();
        return 0;
    }

    if (msg == TrayIcon::CallbackMessage())
    {
        if (lp == WM_LBUTTONDBLCLK)
        {
            // 双击 = 设置（阶段 1 先提示开发中）
            tray_.ShowBalloon(L"SnapLite", L"功能开发中");
        }
        else if (lp == WM_RBUTTONUP)
        {
            tray_.ShowMenu();
        }
        return 0;
    }

    switch (msg)
    {
    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case TrayIcon::kCmdCapture:
            StartCapture();
            break;
        case TrayIcon::kCmdSettings:
            tray_.ShowBalloon(L"SnapLite", L"功能开发中");
            break;
        case TrayIcon::kCmdHelp:
            tray_.ShowBalloon(L"SnapLite", L"功能开发中");
            break;
        case TrayIcon::kCmdAbout:
            tray_.ShowBalloon(L"SnapLite", L"功能开发中");
            break;
        case TrayIcon::kCmdQuit:
            PostQuitMessage(0);
            break;
        default:
            break;
        }
        return 0;

    case WM_HOTKEY:
        if (wp == kHotkeyId)
        {
            log::InfoW(L"热键触发");
            StartCapture();
        }
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

void App::StartCapture()
{
    // 串行锁：会话未结束时忽略新的触发
    if (capture::CaptureSession::IsRunning())
        return;

    capture::GdiScreenSource source;
    const capture::CaptureSession::Outcome outcome =
        capture::CaptureSession::Run(instance_, source, nullptr, &settings_);

    switch (outcome.result)
    {
    case capture::CaptureSession::Result::Copied:
        tray_.ShowBalloon(L"SnapLite", L"已复制到剪贴板（" + ui::SizeLabelText(outcome.selection) + L"）");
        break;
    case capture::CaptureSession::Result::Saved:
        tray_.ShowBalloon(L"SnapLite", L"已保存：" + outcome.savedPath);
        break;
    case capture::CaptureSession::Result::PanelDone:
        tray_.ShowBalloon(L"SnapLite", outcome.notice);
        break;
    case capture::CaptureSession::Result::Failed:
        tray_.ShowBalloon(L"SnapLite", L"截图失败");
        break;
    default:
        break;   // 取消：不提示
    }
}

LRESULT CALLBACK App::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_app)
        return g_app->HandleMessage(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::app
