#pragma once

#include <string>

namespace snaplite::strings {

// UTF-8 与 UTF-16 互转；转换失败时返回空串
std::string ToUtf8(const std::wstring& text);
std::wstring ToWide(const std::string& text);

} // namespace snaplite::strings
