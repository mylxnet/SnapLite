#include "util/Strings.h"

#include <windows.h>

namespace snaplite::strings {

std::string ToUtf8(const std::wstring& text)
{
    if (text.empty())
        return {};

    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                      static_cast<int>(text.size()),
                                      nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return {};

    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring ToWide(const std::string& text)
{
    if (text.empty())
        return {};

    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                      static_cast<int>(text.size()),
                                      nullptr, 0);
    if (n <= 0)
        return {};

    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        out.data(), n);
    return out;
}

} // namespace snaplite::strings
