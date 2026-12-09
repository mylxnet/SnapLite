#pragma once

#include <windows.h>

#include <string>
#include <utility>
#include <vector>

#include "app/HotkeyDef.h"

namespace snaplite::dialogs {

// 帮助表格内容（纯函数）：第一行是传入的快捷键，其余 9 行与接口约定一致，共 10 行。
std::vector<std::pair<std::wstring, std::wstring>> HelpRows(const app::HotkeyDef& hotkey);

// 非模态帮助窗口；同一种窗口只开一个，再次打开时激活并刷新快捷键行。
void ShowHelpDialog(HINSTANCE inst, const app::HotkeyDef& hotkey);

} // namespace snaplite::dialogs
