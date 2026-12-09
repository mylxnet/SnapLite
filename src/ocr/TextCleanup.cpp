#include "ocr/TextCleanup.h"

#include <vector>

namespace snaplite::ocr {
namespace {

// 「空白」在本模块的定义：半角空格、制表符、全角空格 U+3000。
bool IsSpace(wchar_t c)
{
    return c == L' ' || c == L'\t' || c == L'\u3000';
}

// CJK 判断范围（接口第 3 节）：
//   U+3000–U+303F、U+3400–U+4DBF、U+4E00–U+9FFF、U+FF00–U+FFEF
bool IsCjk(wchar_t c)
{
    const unsigned int u = static_cast<unsigned int>(c);
    return (u >= 0x3000 && u <= 0x303F) || (u >= 0x3400 && u <= 0x4DBF) ||
           (u >= 0x4E00 && u <= 0x9FFF) || (u >= 0xFF00 && u <= 0xFFEF);
}

std::vector<std::wstring> SplitLines(const std::wstring& text)
{
    std::vector<std::wstring> lines;
    std::wstring current;
    for (wchar_t c : text)
    {
        if (c == L'\n')
        {
            lines.push_back(current);
            current.clear();
        }
        else
        {
            current.push_back(c);
        }
    }
    lines.push_back(current);
    return lines;
}

std::wstring JoinLines(const std::vector<std::wstring>& lines)
{
    std::wstring out;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (i != 0)
            out.push_back(L'\n');
        out += lines[i];
    }
    return out;
}

} // namespace

std::wstring CleanupText(const std::wstring& raw)
{
    if (raw.empty())
        return {};

    // 1. 统一换行：\r\n、\r → \n
    std::wstring normalized;
    normalized.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] == L'\r')
        {
            if (i + 1 < raw.size() && raw[i + 1] == L'\n')
                ++i; // 跳过 \r\n 中的 \n
            normalized.push_back(L'\n');
        }
        else
        {
            normalized.push_back(raw[i]);
        }
    }

    // 2. 每行去掉行尾空白
    std::vector<std::wstring> lines = SplitLines(normalized);
    for (std::wstring& line : lines)
    {
        while (!line.empty() && IsSpace(line.back()))
            line.pop_back();
    }
    normalized = JoinLines(lines);

    // 3. 删除两个 CJK 字符之间的空白（中英文之间、英文之间的空格保留）
    std::wstring noCjkGap;
    noCjkGap.reserve(normalized.size());
    for (size_t i = 0; i < normalized.size();)
    {
        if (!IsSpace(normalized[i]))
        {
            noCjkGap.push_back(normalized[i]);
            ++i;
            continue;
        }

        size_t j = i;
        while (j < normalized.size() && IsSpace(normalized[j]))
            ++j;

        const bool prevCjk = i > 0 && IsCjk(normalized[i - 1]);
        const bool nextCjk = j < normalized.size() && IsCjk(normalized[j]);
        if (!(prevCjk && nextCjk))
            noCjkGap.append(normalized, i, j - i);
        i = j;
    }

    // 4. 连续空行合并：最多保留 1 个空行（即最多两个连续 \n）
    lines = SplitLines(noCjkGap);
    std::vector<std::wstring> collapsed;
    collapsed.reserve(lines.size());
    bool previousEmpty = false;
    for (const std::wstring& line : lines)
    {
        if (line.empty())
        {
            if (previousEmpty)
                continue; // 已经有一个空行，后续空行丢弃
            previousEmpty = true;
        }
        else
        {
            previousEmpty = false;
        }
        collapsed.push_back(line);
    }

    // 5. 去掉开头和结尾的空行
    size_t begin = 0;
    while (begin < collapsed.size() && collapsed[begin].empty())
        ++begin;
    size_t end = collapsed.size();
    while (end > begin && collapsed[end - 1].empty())
        --end;

    return JoinLines(std::vector<std::wstring>(collapsed.begin() + static_cast<long>(begin),
                                               collapsed.begin() + static_cast<long>(end)));
}

} // namespace snaplite::ocr
