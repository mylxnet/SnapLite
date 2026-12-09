#pragma once

#include <string>

namespace snaplite::util {

// 是否为可打开的网址：去首尾空白后以 http:// 或 https:// 开头（不区分大小写），
// 且不含控制字符、不含空格。纯函数。
bool IsOpenableUrl(const std::wstring& s);

// 校验后调用 ShellExecuteW 用默认浏览器打开。
// 成功返回 true；失败返回 false 并写 error（可为 nullptr）。
bool OpenUrl(const std::wstring& s, std::wstring* error);

} // namespace snaplite::util
