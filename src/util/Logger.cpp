#include "util/Logger.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "util/Paths.h"
#include "util/Strings.h"

namespace snaplite::log {
namespace {

constexpr int kKeepDays = 14;

std::mutex g_mutex;
std::wstring g_dir;
bool g_ready = false;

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

// 清理 14 天前修改过的日志文件。dir 是Init 时拷贝的局部值，无需加锁。
void CleanExpiredLogs(const std::wstring& dir)
{
    const std::wstring pattern = dir + L"\\SnapLite_*.log";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;

    SYSTEMTIME now{};
    GetSystemTime(&now);
    FILETIME nowFt{};
    SystemTimeToFileTime(&now, &nowFt);
    ULARGE_INTEGER nowValue{};
    nowValue.LowPart = nowFt.dwLowDateTime;
    nowValue.HighPart = nowFt.dwHighDateTime;
    const ULONGLONG expiredBefore = nowValue.QuadPart -
                                    static_cast<ULONGLONG>(kKeepDays) * 86400ULL * 10000000ULL;

    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        ULARGE_INTEGER modified{};
        modified.LowPart = fd.ftLastWriteTime.dwLowDateTime;
        modified.HighPart = fd.ftLastWriteTime.dwHighDateTime;
        if (modified.QuadPart < expiredBefore)
            DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));

    FindClose(h);
}

void Write(const char* level, const std::string& message)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_ready)
        return;

    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t fileName[MAX_PATH]{};
    std::swprintf(fileName, MAX_PATH, L"SnapLite_%04d%02d%02d.log",
                  st.wYear, st.wMonth, st.wDay);

    char line[4096]{};
    std::snprintf(line, sizeof(line),
                  "%04d-%02d-%02d %02d:%02d:%02d.%03d [%s] [%lu] %s\n",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                  st.wMilliseconds, level,
                  static_cast<unsigned long>(GetCurrentThreadId()),
                  message.c_str());

    HANDLE h = CreateFileW((g_dir + L"\\" + fileName).c_str(), GENERIC_WRITE,
                           FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return;

    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(h, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
    CloseHandle(h);
}

} // namespace

bool Init(const std::wstring& logDir)
{
    const std::wstring dir = Normalize(logDir);
    if (!paths::EnsureDir(dir))
        return false;

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_dir = dir;
        g_ready = true;
    }

    CleanExpiredLogs(dir);
    return true;
}

void Shutdown()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_ready = false;
    g_dir.clear();
}

void Info(const std::string& message) { Write("INFO", message); }
void Warn(const std::string& message) { Write("WARN", message); }
void Error(const std::string& message) { Write("ERROR", message); }

void InfoW(const std::wstring& message) { Info(strings::ToUtf8(message)); }
void WarnW(const std::wstring& message) { Warn(strings::ToUtf8(message)); }
void ErrorW(const std::wstring& message) { Error(strings::ToUtf8(message)); }

} // namespace snaplite::log
