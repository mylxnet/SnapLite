#pragma once

#include <windows.h>

#include <cwchar>
#include <string>

#include "util/Paths.h"

namespace testutil {

inline void DeleteTree(const std::wstring& dir)
{
    const std::wstring pattern = dir + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;

    do
    {
        if (std::wcscmp(fd.cFileName, L".") == 0 ||
            std::wcscmp(fd.cFileName, L"..") == 0)
            continue;
        const std::wstring full = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            DeleteTree(full);
        else
            DeleteFileW(full.c_str());
    } while (FindNextFileW(h, &fd));

    FindClose(h);
    RemoveDirectoryW(dir.c_str());
}

inline std::wstring ParentDir(const std::wstring& path)
{
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring{} : path.substr(0, pos);
}

inline bool WriteText(const std::wstring& path, const std::string& content)
{
    const std::wstring parent = ParentDir(path);
    if (!parent.empty())
        snaplite::paths::EnsureDir(parent);

    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(h, content.data(),
                              static_cast<DWORD>(content.size()), &written, nullptr);
    CloseHandle(h);
    return ok && written == content.size();
}

inline std::string ReadText(const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return {};

    LARGE_INTEGER size{};
    GetFileSizeEx(h, &size);
    std::string out(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!out.empty())
        ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr);
    CloseHandle(h);
    out.resize(read);
    return out;
}

// 让 Paths 指向临时目录，析构时清理，避免污染真实 %AppData%
class TempRoot
{
public:
    explicit TempRoot(const wchar_t* tag)
    {
        wchar_t temp[MAX_PATH]{};
        GetTempPathW(MAX_PATH, temp);
        root_ = std::wstring(temp) + L"SnapLite_UT_" + tag + L"_" +
                std::to_wstring(GetCurrentProcessId());
        DeleteTree(root_);
        snaplite::paths::SetAppDataRootForTest(root_);
    }

    ~TempRoot()
    {
        snaplite::paths::ResetAppDataRootForTest();
        DeleteTree(root_);
    }

    const std::wstring& Root() const { return root_; }

private:
    std::wstring root_;
};

} // namespace testutil
