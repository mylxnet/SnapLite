#include "settings/LanguageOptions.h"

#include <cwctype>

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

constexpr int kCustomIndex = 4;

} // namespace

const std::vector<LanguageOption>& LanguageOptions()
{
    static const std::vector<LanguageOption> options = {
        {L"简体中文 + 英文", L"chi_sim+eng"},
        {L"仅英文", L"eng"},
        {L"仅简体中文", L"chi_sim"},
        {L"繁体中文 + 英文", L"chi_tra+eng"},
        {L"自定义…", L""},
    };
    return options;
}

int LanguageIndexFor(const std::wstring& code)
{
    const std::wstring trimmed = Trim(code);
    const std::vector<LanguageOption>& options = LanguageOptions();
    // 只比较前 4 个预设项；第 5 项 code 为空，不能参与匹配
    for (int i = 0; i < kCustomIndex; ++i)
    {
        if (trimmed == options[static_cast<size_t>(i)].code)
            return i;
    }
    return kCustomIndex;
}

std::wstring LanguageCodeFor(int index, const std::wstring& custom)
{
    const std::vector<LanguageOption>& options = LanguageOptions();
    if (index >= 0 && index < kCustomIndex)
        return options[static_cast<size_t>(index)].code;
    return Trim(custom);
}

} // namespace snaplite::settings
