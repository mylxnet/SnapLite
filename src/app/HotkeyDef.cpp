#include "app/HotkeyDef.h"

#include <windows.h>

#include <cwchar>
#include <cwctype>
#include <vector>

namespace snaplite::app {
namespace {

std::wstring Trim(const std::wstring& s)
{
    size_t begin = 0;
    size_t end = s.size();
    while (begin < end && std::iswspace(s[begin]))
        ++begin;
    while (end > begin && std::iswspace(s[end - 1]))
        --end;
    return s.substr(begin, end - begin);
}

std::vector<std::wstring> Split(const std::wstring& text, wchar_t sep)
{
    std::vector<std::wstring> parts;
    size_t begin = 0;
    while (true)
    {
        const size_t pos = text.find(sep, begin);
        if (pos == std::wstring::npos)
        {
            parts.push_back(text.substr(begin));
            break;
        }
        parts.push_back(text.substr(begin, pos - begin));
        begin = pos + 1;
    }
    return parts;
}

} // namespace

int VkFromKeyName(const std::wstring& name)
{
    if (name.size() == 1)
    {
        const wchar_t c = name[0];
        if (c >= L'A' && c <= L'Z')
            return c;
        if (c >= L'a' && c <= L'z')
            return c - L'a' + L'A';
        if (c >= L'0' && c <= L'9')
            return c; // 兼容直接写 0-9
    }

    if (name.size() >= 2 && name.size() <= 3)
    {
        const wchar_t first = static_cast<wchar_t>(std::towlower(name[0]));
        if (first == L'd' && name.size() == 2 && name[1] >= L'0' && name[1] <= L'9')
            return name[1];
        if (first == L'f' && name.size() == 2 && name[1] >= L'1' && name[1] <= L'9')
            return VK_F1 + (name[1] - L'1');
        if (first == L'f' && name.size() == 3)
        {
            if (name[1] == L'1' && name[2] >= L'0' && name[2] <= L'2')
                return VK_F10 + (name[2] - L'0');
        }
    }
    return 0;
}

std::wstring KeyNameFromVk(int vk)
{
    if (vk >= 'A' && vk <= 'Z')
        return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= '0' && vk <= '9')
        return L"D" + std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= VK_F1 && vk <= VK_F12)
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    return {};
}

std::wstring HotkeyDef::Serialize() const
{
    std::wstring out;
    auto add = [&out](const wchar_t* name) {
        if (!out.empty())
            out.push_back(L'|');
        out += name;
    };

    if (mods & kModControl) add(L"Control");
    if (mods & kModShift)   add(L"Shift");
    if (mods & kModAlt)     add(L"Alt");
    if (mods & kModWindows) add(L"Windows");

    const std::wstring key = keyName.empty() ? KeyNameFromVk(vk) : keyName;
    if (!key.empty())
    {
        if (!out.empty())
            out.push_back(L'|');
        out += key;
    }
    return out;
}

ParseResult ParseHotkey(const std::wstring& text)
{
    ParseResult result;
    const std::vector<std::wstring> tokens = Split(text, L'|');

    HotkeyDef def;
    bool hasKey = false;

    for (const std::wstring& raw : tokens)
    {
        const std::wstring token = Trim(raw);
        if (token.empty())
        {
            result.error = L"快捷键中存在空段";
            return result;
        }

        // F3：同一修饰键（含别名）出现两次视为重复，按键重复仍走原有逻辑
        auto addModifier = [&](uint8_t bit) -> bool {
            if (def.mods & bit)
            {
                result.error = L"修饰键重复：" + token;
                return false;
            }
            def.mods |= bit;
            return true;
        };

        // F2：修饰键名大小写不敏感；Serialize() 仍输出规范写法
        if (!_wcsicmp(token.c_str(), L"Control") ||
            !_wcsicmp(token.c_str(), L"Ctrl"))
        {
            if (!addModifier(kModControl)) return result;
        }
        else if (!_wcsicmp(token.c_str(), L"Shift"))
        {
            if (!addModifier(kModShift)) return result;
        }
        else if (!_wcsicmp(token.c_str(), L"Alt"))
        {
            if (!addModifier(kModAlt)) return result;
        }
        else if (!_wcsicmp(token.c_str(), L"Windows") ||
                 !_wcsicmp(token.c_str(), L"Win"))
        {
            if (!addModifier(kModWindows)) return result;
        }
        else
        {
            if (hasKey)
            {
                result.error = L"快捷键中存在多个按键";
                return result;
            }
            const int vk = VkFromKeyName(token);
            if (vk == 0)
            {
                result.error = L"无法识别的按键：" + token;
                return result;
            }
            def.vk = vk;
            def.keyName = KeyNameFromVk(vk);
            hasKey = true;
        }
    }

    if (!hasKey)
    {
        result.error = L"快捷键缺少按键";
        return result;
    }

    // F1：与 HotkeyDef::Valid() 保持一致，ok==true 时 def 必须通过校验
    if (def.mods == 0)
    {
        result.error = L"快捷键必须包含至少一个修饰键（Ctrl / Shift / Alt / Win）";
        return result;
    }

    result.ok = true;
    result.def = def;
    return result;
}

} // namespace snaplite::app
