#include "settings/Validate.h"

#include <cwchar>
#include <cwctype>

#include "app/HotkeyDef.h"
#include "ocr/TessdataManager.h"
#include "settings/LanguageOptions.h"

namespace snaplite::settings {
namespace {

std::wstring Trim(const std::wstring& text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::iswspace(text[begin]))
        ++begin;
    while (end > begin && std::iswspace(text[end - 1]))
        --end;
    return text.substr(begin, end - begin);
}

// 前缀比较（不区分大小写）；text 长度不足时返回 false
bool StartsWithNoCase(const std::wstring& text, const wchar_t* prefix)
{
    const size_t length = std::wcslen(prefix);
    if (text.size() < length)
        return false;
    for (size_t i = 0; i < length; ++i)
    {
        if (std::towlower(text[i]) != std::towlower(prefix[i]))
            return false;
    }
    return true;
}

} // namespace

bool IsValidRecordFps(int fps)
{
    return fps == 15 || fps == 24 || fps == 30 || fps == 60;
}

std::vector<FieldError> ValidateSettings(const Settings& s)
{
    std::vector<FieldError> errors;

    // 1. 截图快捷键：解析失败时直接使用 ParseHotkey 的错误文字
    const app::ParseResult hotkey = app::ParseHotkey(s.hotkey);
    if (!hotkey.ok)
        errors.push_back({Field::Hotkey, hotkey.error});

    // 2. 录制快捷键：解析必须成功，且不得与截图快捷键重复
    const app::ParseResult recordHotkey = app::ParseHotkey(s.recordHotkey);
    if (!recordHotkey.ok)
        errors.push_back({Field::RecordHotkey, recordHotkey.error});
    else if (hotkey.ok && recordHotkey.def.mods == hotkey.def.mods &&
             recordHotkey.def.vk == hotkey.def.vk)
        errors.push_back({Field::RecordHotkey, L"录制快捷键不能与截图快捷键相同"});
    if (!IsValidRecordFps(s.recordFps))
        errors.push_back({Field::RecordHotkey, L"录制帧率只能是 15 / 24 / 30 / 60"});

    // 3. 语言：只有本地识别（Tesseract）需要；预设 4 项不校验，
    //    只有下拉框选中「自定义…」（LanguageIndexFor 返回 4）时才校验代码格式
    if (s.engine != L"HttpApi" && LanguageIndexFor(s.language) == 4)
    {
        if (ocr::SplitLanguages(s.language).empty())
            errors.push_back({Field::Language, L"语言代码格式不正确，例如 jpn+eng"});
    }

    // 4. 接口地址：只有在线识别（HttpApi）需要，必须以 http:// 或 https:// 开头
    if (s.engine == L"HttpApi")
    {
        const std::wstring url = Trim(s.apiUrl);
        if (url.empty())
            errors.push_back({Field::ApiUrl, L"请填写接口地址"});
        else if (!StartsWithNoCase(url, L"http://") && !StartsWithNoCase(url, L"https://"))
            errors.push_back({Field::ApiUrl, L"地址需以 http:// 或 https:// 开头"});
    }

    return errors;
}

} // namespace snaplite::settings
