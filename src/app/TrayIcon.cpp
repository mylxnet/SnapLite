#include "app/TrayIcon.h"

#include <shellapi.h>

#include <cwchar>

#include "util/Logger.h"

namespace snaplite::app {
namespace {

constexpr UINT kTrayId = 1;

template <typename T, size_t N>
constexpr size_t CountOf(T (&)[N]) { return N; }

void CopyTip(wchar_t* dest, size_t count, const std::wstring& text)
{
    if (count == 0)
        return;
    std::wcsncpy(dest, text.c_str(), count - 1);
    dest[count - 1] = L'\0';
}

} // namespace

TrayIcon::TrayIcon(HWND hwnd, HINSTANCE instance)
    : hwnd_(hwnd), instance_(instance)
{
    icon_ = LoadIconW(instance_, MAKEINTRESOURCEW(1));
}

TrayIcon::~TrayIcon()
{
    Remove();
}

bool TrayIcon::Add()
{
    if (added_)
        return true;

    if (!icon_ && instance_)
        icon_ = LoadIconW(instance_, MAKEINTRESOURCEW(1));

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = CallbackMessage();
    nid.hIcon = icon_;
    CopyTip(nid.szTip, CountOf(nid.szTip), L"SnapLite v1.0.0");

    const BOOL ok = Shell_NotifyIconW(NIM_ADD, &nid);
    added_ = ok != FALSE;
    if (!added_)
        log::ErrorW(L"托盘图标添加失败");
    return added_;
}

void TrayIcon::Remove()
{
    if (!added_)
        return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    added_ = false;
}

void TrayIcon::Rebuild()
{
    if (added_)
        Remove();
    Add();
    log::InfoW(L"Explorer 重启，托盘图标已重建");
}

void TrayIcon::ShowBalloon(const std::wstring& title, const std::wstring& text)
{
    if (!added_)
        return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    CopyTip(nid.szInfoTitle, CountOf(nid.szInfoTitle), title);
    CopyTip(nid.szInfo, CountOf(nid.szInfo), text);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayIcon::ShowMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;

    AppendMenuW(menu, MF_STRING, kCmdCapture, L"立即截图");
    AppendMenuW(menu, MF_STRING, kCmdSettings, L"设置...");
    AppendMenuW(menu, MF_STRING, kCmdHelp, L"帮助手册");
    AppendMenuW(menu, MF_STRING, kCmdAbout, L"关于");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdQuit, L"退出");

    POINT pt{};
    GetCursorPos(&pt);

    // 标准做法：先置前台，再弹出菜单，最后投一个 WM_NULL 保证菜单能正常关闭
    SetForegroundWindow(hwnd_);
    TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_RIGHTBUTTON,
                     pt.x, pt.y, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    DestroyMenu(menu);
}

} // namespace snaplite::app
