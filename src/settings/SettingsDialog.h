#pragma once

#include <windows.h>

#include <functional>

#include "settings/HotkeyEdit.h"
#include "settings/Settings.h"

namespace snaplite::settings {

struct SettingsDialogResult
{
    bool saved = false;
    Settings value;
};

// 模态运行（owner 可为 nullptr）；current 为当前设置；hotkeyProbe 用于占用检测（可注入，nullptr = 系统实现）。
// onHotkeyPause：快捷键录入框获得焦点时为 true、失去焦点或窗口关闭时为 false（成对调用，nullptr = 不暂停）。
// 每种窗口同时只开一个：已打开时激活已有窗口并返回未保存。
SettingsDialogResult ShowSettingsDialog(HINSTANCE inst, HWND owner, const Settings& current,
                                        IHotkeyProbe* hotkeyProbe = nullptr,
                                        std::function<void(bool paused)> onHotkeyPause = nullptr);

} // namespace snaplite::settings
