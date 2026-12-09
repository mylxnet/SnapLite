#include "util/UrlPolicy.h"

#include <windows.h>
#include <shellapi.h>

namespace snaplite::util {
namespace {

bool IsTrimSpace(wchar_t c)
{
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == L'\u3000';
}

std::wstring Trim(const std::wstring& s)
{
    size_t begin = 0;
    while (begin < s.size() && IsTrimSpace(s[begin]))
        ++begin;
    size_t end = s.size();
    while (end > begin && IsTrimSpace(s[end - 1]))
        --end;
    return s.substr(begin, end - begin);
}

wchar_t LowerAscii(wchar_t c)
{
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
}

bool StartsWithIgnoreCase(const std::wstring& s, const wchar_t* prefix)
{
    size_t i = 0;
    for (; prefix[i] != L'\0'; ++i)
    {
        if (i >= s.size() || LowerAscii(s[i]) != prefix[i])
            return false;
    }
    return true;
}

} // namespace

bool IsOpenableUrl(const std::wstring& s)
{
    const std::wstring trimmed = Trim(s);
    if (trimmed.empty())
        return false;

    // 只接受 http / https
    if (!StartsWithIgnoreCase(trimmed, L"http://") && !StartsWithIgnoreCase(trimmed, L"https://"))
        return false;

    for (wchar_t c : trimmed)
    {
        const unsigned int u = static_cast<unsigned int>(c);
        // 控制字符（含 \t \r \n）与空格一律拒绝
        if (u <= 0x20 || u == 0x7F || c == L'\u3000')
            return false;
    }
    return true;
}

bool OpenUrl(const std::wstring& s, std::wstring* error)
{
    if (!IsOpenableUrl(s))
    {
        if (error)
            *error = L"不是可打开的网址";
        return false;
    }

    const std::wstring trimmed = Trim(s);
    const HINSTANCE result = ShellExecuteW(nullptr, L"open", trimmed.c_str(),
                                           nullptr, nullptr, SW_SHOWNORMAL);
    // ShellExecuteW 返回值 <= 32 表示失败
    if (reinterpret_cast<INT_PTR>(result) <= 32)
    {
        if (error)
            *error = L"打开链接失败（错误码 " +
                     std::to_wstring(static_cast<long long>(reinterpret_cast<INT_PTR>(result))) + L"）";
        return false;
    }
    return true;
}

} // namespace snaplite::util
