#include "app/App.h"

#include <commctrl.h>

#include "app/InstanceGuard.h"
#include "app/AutoStart.h"
#include "app/DialogPolicy.h"
#include "capture/CaptureSession.h"
#include "dialogs/AboutDialog.h"
#include "dialogs/HelpDialog.h"
#include "record/RecordOptions.h"
#include "settings/HotkeyEdit.h"
#include "settings/SettingsDialog.h"
#include "ui/OverlayLayout.h"
#include "util/Logger.h"
#include "util/SaveDialog.h"

namespace snaplite::app {

namespace {
// 启动后进入框选：投递给自己，等消息循环开始后再执行
constexpr UINT kStartCaptureMessage = WM_APP + 70;
} // namespace
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteAppWindow";
constexpr int kHotkeyId = 1;
constexpr int kRecordHotkeyId = 2;      // v1.0.3 区域录制热键
App* g_app = nullptr;

} // namespace

App::App(HINSTANCE instance, const settings::Settings& settings, bool background)
    : background_(background),
      instance_(instance),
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
    // Common Controls v6（manifest 已声明依赖）；失败只影响控件外观，仍继续启动
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    if (!InitCommonControlsEx(&icc))
        log::WarnW(L"InitCommonControlsEx 失败，设置 / 帮助 / 关于窗口可能使用旧版控件外观");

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
    recordHotkeys_.SetTarget(hwnd_, kRecordHotkeyId);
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

    // v1.0.3：录制热键独立注册；失败只提示，不影响截图功能
    {
        std::wstring recordError;
        if (!RegisterRecordHotkey(recordError))
            tray_.ShowBalloon(L"SnapLite", L"录制快捷键 " + settings_.recordHotkey +
                              L" 未生效：" + recordError);
    }

    log::InfoW(L"SnapLite 已就绪");

    // 双击 exe 启动（非 --background）时直接进入框选；开机自启带 --background，只在托盘待命
    if (!background_)
        PostMessageW(hwnd_, kStartCaptureMessage, 0, 0);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    hotkeys_.Unregister();
    recordHotkeys_.Unregister();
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
        log::InfoW(L"收到第二实例的唤醒消息：进入框选");
        StartCaptureOrActivateDialog();
        return 0;
    }

    if (msg == kStartCaptureMessage)
    {
        StartCaptureOrActivateDialog();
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
            // 双击托盘图标 = 进入框选（用户 2026-12-09 决定），设置从右键菜单打开
            StartCaptureOrActivateDialog();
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
        case TrayIcon::kCmdRecord:
            StartRecord();
            break;
        case TrayIcon::kCmdSettings:
            OpenSettings();
            break;
        case TrayIcon::kCmdHelp:
            OpenHelp();
            break;
        case TrayIcon::kCmdAbout:
            OpenAbout();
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
            log::InfoW(L"截图热键触发");
            StartCapture();
        }
        else if (wp == kRecordHotkeyId)
        {
            log::InfoW(L"录制热键触发");
            StartRecord();
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

app::HotkeyDef App::CurrentHotkey() const
{
    const ParseResult parsed = ParseHotkey(settings_.hotkey);
    if (parsed.ok)
        return parsed.def;
    return ParseHotkey(L"Control|Shift|O").def;
}

void App::OpenSettings()
{
    if (settingsDialogOpen_)
        return;

    // 三个窗口互斥：已有任一窗口时只激活并闪烁，不打开新的（§8.4）
    if (DecideDialog(CurrentDialogKind(), DialogKind::Settings) == DialogAction::ActivateExisting)
    {
        ActivateCurrentDialog();
        return;
    }

    if (capture::CaptureSession::IsRunning())
    {
        tray_.ShowBalloon(L"SnapLite", L"截图进行中，完成后再打开设置");
        return;
    }

    settingsDialogOpen_ = true;
    const settings::SettingsDialogResult result = settings::ShowSettingsDialog(
        instance_, nullptr, settings_, nullptr,
        [this](bool paused) {
            // 录入快捷键期间暂停全局热键，避免录入的组合直接触发截图（§8.3）
            if (paused)
            {
                hotkeys_.Unregister();
                recordHotkeys_.Unregister();   // 录入快捷键期间两个全局热键都暂停
                return;
            }
            // 恢复注册当前生效的设置；失败必须让用户看到
            const ParseResult parsed = ParseHotkey(settings_.hotkey);
            std::wstring error;
            if (!parsed.ok || !hotkeys_.Register(parsed.def, &error))
                tray_.ShowBalloon(L"SnapLite", L"快捷键恢复注册失败，请到设置中更换");
            std::wstring recordError;
            if (!RegisterRecordHotkey(recordError))
                tray_.ShowBalloon(L"SnapLite", L"录制快捷键恢复注册失败：" + recordError);
        });
    settingsDialogOpen_ = false;

    if (result.saved)
        ApplySavedSettings(result.value);
}

void App::OpenHelp()
{
    if (DecideDialog(CurrentDialogKind(), DialogKind::Help) == DialogAction::ActivateExisting)
    {
        ActivateCurrentDialog();
        return;
    }
    dialogs::ShowHelpDialog(instance_, CurrentHotkey());
}

void App::OpenAbout()
{
    if (DecideDialog(CurrentDialogKind(), DialogKind::About) == DialogAction::ActivateExisting)
    {
        ActivateCurrentDialog();
        return;
    }
    dialogs::ShowAboutDialog(instance_);
}

void App::ActivateCurrentDialog()
{
    const HWND hwnd = CurrentDialogHwnd();
    if (!hwnd)
        return;

    ShowWindow(hwnd, SW_RESTORE);
    if (!SetForegroundWindow(hwnd))
    {
        // 前台权限被系统拒绝时退回到 SetActiveWindow，并记录错误码
        log::WarnW(L"前置已打开对话框失败，错误码 " + std::to_wstring(GetLastError()));
        SetActiveWindow(hwnd);
    }

    FLASHWINFO info{};
    info.cbSize = sizeof(info);
    info.hwnd = hwnd;
    info.dwFlags = FLASHW_CAPTION;   // 只闪标题栏
    info.uCount = 3;                 // 闪烁 3 次
    info.dwTimeout = 0;              // 0 = 使用系统默认闪烁间隔（毫秒）
    if (!FlashWindowEx(&info))
        log::WarnW(L"闪烁对话框标题栏失败，错误码 " + std::to_wstring(GetLastError()));
}

void App::ApplySavedSettings(const settings::Settings& saved)
{
    const settings::Settings previous = settings_;

    if (!settings::Save(saved))
    {
        MessageBoxW(nullptr, L"设置保存失败：无法写入配置文件，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        return;
    }

    const app::ParseResult oldParsed = ParseHotkey(previous.hotkey);
    const app::ParseResult newParsed = ParseHotkey(saved.hotkey);
    const bool hotkeyChanged =
        !(oldParsed.ok && newParsed.ok &&
          oldParsed.def.mods == newParsed.def.mods &&
          oldParsed.def.vk == newParsed.def.vk);

    if (hotkeyChanged)
    {
        // 对话框已拦截无效快捷键，这里仅作防御，避免把无法注册的值留在配置里
        if (!newParsed.ok)
        {
            if (!settings::Save(previous))
                log::ErrorW(L"快捷键无效时恢复旧配置失败");
            MessageBoxW(nullptr, L"快捷键配置无效，已保留原设置。",
                        L"SnapLite", MB_OK | MB_ICONERROR);
            return;
        }

        hotkeys_.Unregister();
        std::wstring error;
        if (!hotkeys_.Register(newParsed.def, &error))
        {
            // 回滚：重新注册旧快捷键，并把旧值写回内存和配置文件
            if (oldParsed.ok)
            {
                std::wstring rollbackError;
                if (!hotkeys_.Register(oldParsed.def, &rollbackError))
                    log::ErrorW(L"回滚旧快捷键失败：" + rollbackError);
            }

            settings_ = previous;
            if (!settings::Save(previous))
                log::ErrorW(L"快捷键注册失败后恢复旧配置失败");

            const std::wstring text =
                L"快捷键 " + settings::HotkeyDisplay(newParsed.def) +
                L" 注册失败：" + error + L"\n已恢复原快捷键。";
            MessageBoxW(nullptr, text.c_str(), L"SnapLite", MB_OK | MB_ICONERROR);
            return;
        }
    }

    settings_ = saved;

    // 开机自启失败不阻止设置生效，但必须提示
    if (!AutoStart::Apply(settings_.runAtStartup))
        tray_.ShowBalloon(L"SnapLite", L"开机自启设置失败，请检查系统权限");

    // 截图热键变化后可能与录制热键冲突：先注销再按「不得与截图热键相同」规则重注册
    recordHotkeys_.Unregister();
    std::wstring recordError;
    if (!RegisterRecordHotkey(recordError))
        tray_.ShowBalloon(L"SnapLite", L"录制快捷键未生效：" + recordError);

    if (hotkeyChanged)
        tray_.ShowBalloon(L"SnapLite", L"设置已保存，快捷键 " +
                          settings::HotkeyDisplay(newParsed.def) + L" 已生效");
    else
        tray_.ShowBalloon(L"SnapLite", L"设置已保存");
}

bool App::RegisterRecordHotkey(std::wstring& error)
{
    const ParseResult shot = ParseHotkey(settings_.hotkey);
    const ParseResult record = ParseHotkey(settings_.recordHotkey);
    if (!record.ok)
    {
        error = L"录制快捷键配置无效，请检查 settings.json 的 RecordHotkey";
        log::WarnW(error + L"：" + settings_.recordHotkey);
        return false;
    }
    if (shot.ok && shot.def.mods == record.def.mods && shot.def.vk == record.def.vk)
    {
        error = L"与截图快捷键冲突，请更换 RecordHotkey";
        log::WarnW(L"录制快捷键与截图快捷键相同，未注册：" + settings_.recordHotkey);
        return false;
    }
    return recordHotkeys_.Register(record.def, &error);
}

// 有设置 / 帮助 / 关于窗口开着时切到该窗口（不进入框选，避免盖住正在做的设置）；否则进入框选
void App::StartCaptureOrActivateDialog()
{
    if (CurrentDialogKind() != DialogKind::None)
    {
        ActivateCurrentDialog();
        return;
    }
    StartCapture();
}

void App::StartCapture()
{
    // 设置窗口打开时不进入截图；会话未结束时忽略新的触发
    if (settingsDialogOpen_)
        return;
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
    case capture::CaptureSession::Result::Recorded:
        tray_.ShowBalloon(L"SnapLite", L"已生成视频：" + outcome.savedPath);
        break;
    case capture::CaptureSession::Result::RecordFailed:
        tray_.ShowBalloon(L"SnapLite", L"录制失败：" +
                          (outcome.error.empty() ? std::wstring(L"详见日志") : outcome.error));
        break;
    default:
        break;   // 取消：不提示
    }
}

void App::StartRecord()
{
    // 与 StartCapture 共用 CaptureSession 的串行锁；设置窗口打开时不进入
    if (settingsDialogOpen_)
        return;
    if (capture::CaptureSession::IsRunning())
        return;

    // v1.0.7：热键 / 托盘「录制区域」直接进入框选，不再弹录制设置对话框
    SYSTEMTIME now{};
    GetLocalTime(&now);
    record::RecordOptions defaults;
    defaults.dir = util::DefaultVideoSaveFolder();
    if (defaults.dir.empty())
        defaults.dir = L"C:\\Users\\Public\\Videos";
    // 与 record::DefaultFileName() 格式一致（SnapLite_yyyyMMdd_HHmmss.mp4）；沿用已验证的 util 实现
    defaults.fileName = util::DefaultVideoSaveName(now);
    log::InfoW(L"开始录制（热键 / 托盘入口，直接进入框选）");

    capture::GdiScreenSource source;
    const capture::CaptureSession::Outcome outcome =
        capture::CaptureSession::RunRecord(instance_, source, defaults);

    switch (outcome.result)
    {
    case capture::CaptureSession::Result::Recorded:
        tray_.ShowBalloon(L"SnapLite", L"已生成视频：" + outcome.savedPath);
        break;
    case capture::CaptureSession::Result::RecordFailed:
        tray_.ShowBalloon(L"SnapLite", L"录制失败：" +
                          (outcome.error.empty() ? std::wstring(L"详见日志") : outcome.error));
        break;
    case capture::CaptureSession::Result::Cancelled:
        if (!outcome.error.empty())
            tray_.ShowBalloon(L"SnapLite", outcome.error);
        break;
    default:
        break;   // 取消 / 放弃：不提示
    }
}

LRESULT CALLBACK App::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_app)
        return g_app->HandleMessage(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::app
