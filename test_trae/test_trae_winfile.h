// test_trae/test_trae_winfile.h
// 测试中宽路径文件读写工具。mingw libstdc++ 不支持 std::ofstream(std::wstring)，
// 按 PROJECT.md 9.3 节的做法统一用 Win32 API。

#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace trae_file {

// 写入整个文件（宽路径）
inline bool WriteAll(const std::wstring& path, const char* data, std::size_t len)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, data, (DWORD)len, &written, nullptr);
    CloseHandle(h);
    return ok && written == len;
}

inline bool WriteAll(const std::wstring& path, const std::string& content)
{
    return WriteAll(path, content.data(), content.size());
}

// 读取整个文件到 string
inline std::string ReadAll(const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER li;
    GetFileSizeEx(h, &li);
    std::string out((std::size_t)li.QuadPart, '\0');
    DWORD read = 0;
    ReadFile(h, out.data(), (DWORD)out.size(), &read, nullptr);
    out.resize(read);
    CloseHandle(h);
    return out;
}

// 以二进制方式写入固定大小填充数据
inline bool WriteFill(const std::wstring& path, char fill, std::size_t size)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const std::size_t kChunk = 64 * 1024;
    std::vector<char> buf(kChunk, fill);
    std::size_t remaining = size;
    while (remaining > 0)
    {
        std::size_t n = std::min(remaining, kChunk);
        DWORD written = 0;
        if (!WriteFile(h, buf.data(), (DWORD)n, &written, nullptr))
        {
            CloseHandle(h);
            return false;
        }
        remaining -= n;
    }
    CloseHandle(h);
    return true;
}

} // namespace trae_file
