#pragma once

#include <windows.h>

#include <string>

namespace snaplite::dialogs {

// 纯函数：返回 L"v" + SNAPLITE_VERSION + L" by Mr lin"
std::wstring AboutVersionLine();

// 非模态关于窗口；同一种窗口只开一个，再次打开时激活已有窗口。
void ShowAboutDialog(HINSTANCE inst);

} // namespace snaplite::dialogs
