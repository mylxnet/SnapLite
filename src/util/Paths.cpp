#include "util/Paths.h"

#include <windows.h>

namespace snaplite::paths {
namespace {

std::wstring g_test_root;

std::wstring Normalize(const std::wstring& path)
{
    std::wstring out = path;
    for (wchar_t& c : out)
    {
        if (c == L'/')
            c = L'\\';
    }
    return out;
}

std::wstring Join(const std::wstring& parent, const wchar_t* child)
{
    std::wstring out = Normalize(parent);
    if (!out.empty() && out.back() != L'\\')
        out.push_back(L'\\');
    out += child;
    return out;
}

std::wstring AppDataRoot()
{
    if (!g_test_root.empty())
        return Normalize(g_test_root);

    wchar_t buffer[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", buffer, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return Normalize(std::wstring(buffer, n));

    // 环境变量缺失时的兜底：exe 同级，保证程序仍能启动
    return GetExeDir();
}

} // namespace

void SetAppDataRootForTest(const std::wstring& root)
{
    g_test_root = Normalize(root);
}

void ResetAppDataRootForTest()
{
    g_test_root.clear();
}

std::wstring GetExePath()
{
    wchar_t buffer[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    return std::wstring(buffer, n);
}

std::wstring GetExeDir()
{
    const std::wstring path = GetExePath();
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring{L"\\"} : path.substr(0, pos + 1);
}

std::wstring GetAppDataDir()
{
    return Join(AppDataRoot(), L"SnapLite");
}

std::wstring GetLegacyAppDataDir()
{
    return Join(AppDataRoot(), L"QuickOcr");
}

std::wstring GetLogDir()
{
    return Join(GetAppDataDir(), L"logs");
}

std::wstring GetTessdataDir()
{
    return Join(GetAppDataDir(), L"tessdata");
}

std::wstring GetLegacyTessdataDir()
{
    return Join(GetLegacyAppDataDir(), L"tessdata");
}

std::wstring GetSettingsPath()
{
    return Join(GetAppDataDir(), L"settings.json");
}

std::wstring GetLegacySettingsPath()
{
    return Join(GetLegacyAppDataDir(), L"settings.json");
}

bool EnsureDir(const std::wstring& dir)
{
    const std::wstring normalized = Normalize(dir);
    if (normalized.empty())
        return false;

    // 逐级创建父目录，CreateDirectoryW 不会自动创建中间目录
    for (size_t i = 0; i < normalized.size(); ++i)
    {
        if (normalized[i] != L'\\')
            continue;
        const std::wstring prefix = normalized.substr(0, i + 1);
        // 盘符根目录（如 C:\）已存在，创建它会返回 ERROR_ACCESS_DENIED
        if (prefix.size() <= 3)
            continue;
        if (!CreateDirectoryW(prefix.c_str(), nullptr) &&
            GetLastError() != ERROR_ALREADY_EXISTS)
            return false;
    }

    if (normalized.back() != L'\\')
    {
        if (!CreateDirectoryW(normalized.c_str(), nullptr) &&
            GetLastError() != ERROR_ALREADY_EXISTS)
            return false;
    }
    return true;
}

bool FileExists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

} // namespace snaplite::paths
