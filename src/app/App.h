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
    // background = true：开机自启（--background），启动后只在托盘待命，不进入框选
    App(HINSTANCE instance, const settings::Settings& settings, bool background = false);
    ~App();

    int Run();

private:
    void StartCaptureOrActivateDialog();   // 双击 exe / 双击托盘 / 唤醒：有对话框则激活，否则进入框选
    bool background_ = false;
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void StartCapture();   // 热键 / 托盘「立即截图」：运行截图会话并按结果弹气泡
    void StartRecord();    // v1.0.7 热键 / 托盘「录制区域」：直接框选 → 待录制 → 开录
    bool RegisterRecordHotkey(std::wstring& error);   // 检测与截图热键冲突后注册第二热键
    void OpenSettings();   // 托盘右键「设置...」：模态设置对话框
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
    HotkeyService recordHotkeys_;      // v1.0.3：两个独立 HotkeyService 实例
    settings::Settings settings_;
    bool settingsDialogOpen_ = false;
};

} // namespace snaplite::app
