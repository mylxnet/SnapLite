#pragma once

#include <windows.h>

#include "app/HotkeyService.h"
#include "app/TrayIcon.h"
#include "settings/Settings.h"

namespace snaplite::app {

// 主应用：不可见的普通顶层窗口（HWND_MESSAGE 收不到广播消息），
// 负责装配托盘、热键，并处理唤醒 / 托盘菜单 / 热键 / Explorer 重启。
class App
{
public:
    App(HINSTANCE instance, const settings::Settings& settings);
    ~App();

    int Run();

private:
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void StartCapture();   // 热键 / 托盘「立即截图」：运行截图会话并按结果弹气泡
    void OpenSettings();   // 托盘「设置」/ 双击 / 唤醒：模态设置对话框
    void OpenHelp();       // 托盘「帮助手册」
    void OpenAbout();      // 托盘「关于」
    void ActivateCurrentDialog();   // 已有窗口时激活并闪烁标题栏（§8.4）
    void ApplySavedSettings(const settings::Settings& saved);   // 保存后应用热键 / 自启
    app::HotkeyDef CurrentHotkey() const;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static UINT TaskbarCreatedMessage();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    TrayIcon tray_;
    HotkeyService hotkeys_;
    settings::Settings settings_;
    bool settingsDialogOpen_ = false;
};

} // namespace snaplite::app
