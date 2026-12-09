#pragma once

#include <string>
#include <vector>

namespace snaplite::settings {

// 识别语言下拉框的一项；code 为空表示「自定义…」
struct LanguageOption
{
    const wchar_t* label;
    const wchar_t* code;
};

// 固定顺序：简体中文 + 英文 / 仅英文 / 仅简体中文 / 繁体中文 + 英文 / 自定义…
const std::vector<LanguageOption>& LanguageOptions();

// 由保存值找下拉框下标：去首尾空白后与 0～3 的 code 完全相同（区分大小写）
// → 对应下标；其他（含空串 / 自定义代码）→ 4
int LanguageIndexFor(const std::wstring& code);

// 由下标和自定义文字得到保存值：0～3 → 对应 code；4（或越界）→ 去首尾空白后的 custom
std::wstring LanguageCodeFor(int index, const std::wstring& custom);

} // namespace snaplite::settings
