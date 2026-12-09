#pragma once

#include <windows.h>

namespace snaplite::app {

// 三个独立窗口（设置 / 帮助 / 关于）的种类
enum class DialogKind
{
    None,
    Settings,
    Help,
    About,
};

// 请求打开窗口时，对「已打开窗口」的处理方式
enum class DialogAction
{
    OpenNew,           // 当前没有窗口：正常打开
    ActivateExisting,  // 已有窗口：不打开新的，激活并闪烁已有窗口
};

// 纯函数：open == None → OpenNew；否则一律 ActivateExisting（§8.4）
DialogAction DecideDialog(DialogKind open, DialogKind want);

// 当前对话框登记：三个 Show*Dialog 创建窗口后登记、WM_NCDESTROY 时注销。
// 同一时刻只保留一个（新登记会覆盖旧的，用于容错）。
void RegisterDialog(DialogKind kind, HWND hwnd);
void UnregisterDialog(HWND hwnd);

// 当前打开的窗口；窗口已被销毁时自动清空登记并返回 None / nullptr
DialogKind CurrentDialogKind();
HWND CurrentDialogHwnd();

} // namespace snaplite::app
