#pragma once

#include <windows.h>

#include <string>

namespace snaplite::app {

class TrayIcon
{
public:
    // 右键菜单命令 ID（通过 WM_COMMAND 回投给 App）
    enum Command : UINT
    {
        kCmdCapture = 1,
        kCmdRecord,                // v1.0.3 区域录制
        kCmdSettings,
        kCmdHelp,
        kCmdAbout,
        kCmdQuit,
    };

    TrayIcon() = default;
    TrayIcon(HWND hwnd, HINSTANCE instance);
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    void SetTarget(HWND hwnd, HINSTANCE instance)
    {
        hwnd_ = hwnd;
        instance_ = instance;
    }

    bool Add();
    void Remove();
    void Rebuild(); // Explorer 重启（TaskbarCreated）后重建图标

    void ShowBalloon(const std::wstring& title, const std::wstring& text);
    void ShowMenu();

    static UINT CallbackMessage() { return WM_APP + 1; }

private:
    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HICON icon_ = nullptr;
    bool iconOwned_ = false;   // LoadImage 返回的图标需要 DestroyIcon；LoadIcon 的共享图标不需要
    bool added_ = false;
};

} // namespace snaplite::app
