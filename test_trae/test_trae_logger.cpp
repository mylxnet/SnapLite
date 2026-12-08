// 独立复测 —— 日志（T-LOG）
// 依据：PROJECT.md 第 8 节

#include <doctest/doctest.h>

#include "test_trae_winfile.h"
#include "util/Logger.h"

#include <filesystem>
#include <string>
#include <thread>
#include <vector>
#include <regex>
#include <sstream>
#include <windows.h>

namespace fs = std::filesystem;
using namespace snaplite;

static std::wstring TodayFileName()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf_s(buf, L"SnapLite_%04d%02d%02d.log",
               st.wYear, st.wMonth, st.wDay);
    return buf;
}

TEST_CASE("T-LOG-01 日志文件名格式 SnapLite_yyyyMMdd.log" * doctest::test_suite("Logger"))
{
    wchar_t tempdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempdir);
    wchar_t name[128];
    swprintf_s(name, L"snaplite_trae_log_%08X", GetTickCount());
    std::wstring log_dir = std::wstring(tempdir) + name;
    fs::create_directories(log_dir);

    REQUIRE(log::Init(log_dir));
    log::Info("hello");
    log::Shutdown();

    fs::path expected = fs::path(log_dir) / TodayFileName();
    CHECK(fs::exists(expected));

    std::error_code ec;
    fs::remove_all(log_dir, ec);
}

TEST_CASE("T-LOG-02 多线程并发写不丢行、不交错" * doctest::test_suite("Logger"))
{
    wchar_t tempdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempdir);
    wchar_t name[128];
    swprintf_s(name, L"snaplite_trae_log2_%08X", GetTickCount());
    std::wstring log_dir = std::wstring(tempdir) + name;
    fs::create_directories(log_dir);

    REQUIRE(log::Init(log_dir));

    const int kThreads = 4;
    const int kPerThread = 100;

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t)
    {
        threads.emplace_back([t]()
        {
            for (int i = 0; i < kPerThread; ++i)
            {
                log::InfoW(std::wstring(L"T") + std::to_wstring(t) + L" msg " + std::to_wstring(i));
            }
        });
    }
    for (auto& th : threads) th.join();

    log::Shutdown();

    fs::path logfile = fs::path(log_dir) / TodayFileName();
    REQUIRE(fs::exists(logfile));
    std::string content = trae_file::ReadAll(logfile.wstring());

    int line_count = 0;
    for (char c : content)
        if (c == '\n') ++line_count;
    CHECK(line_count == kThreads * kPerThread);

    std::regex line_re(R"(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} \[(INFO|WARN|ERROR)\])");
    std::stringstream ss(content);
    std::string line;
    int bad_lines = 0;
    while (std::getline(ss, line))
    {
        if (line.empty()) continue;
        if (!std::regex_search(line, line_re)) ++bad_lines;
    }
    CHECK(bad_lines == 0);

    std::error_code ec;
    fs::remove_all(log_dir, ec);
}

TEST_CASE("T-LOG-03 超过 14 天的旧日志被清理" * doctest::test_suite("Logger"))
{
    wchar_t tempdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempdir);
    wchar_t name[128];
    swprintf_s(name, L"snaplite_trae_log3_%08X", GetTickCount());
    std::wstring log_dir = std::wstring(tempdir) + name;
    fs::create_directories(log_dir);

    // 造一个文件名 SnapLite_19700101.log，肯定过期
    fs::path old_file = fs::path(log_dir) / L"SnapLite_19700101.log";
    trae_file::WriteAll(old_file.wstring(), "old log entry\n");

    // 用 SetFileTime 把时间戳也设到 20 天前
    FILETIME ft_now;
    GetSystemTimeAsFileTime(&ft_now);
    ULARGE_INTEGER ul;
    ul.LowPart = ft_now.dwLowDateTime;
    ul.HighPart = ft_now.dwHighDateTime;
    ul.QuadPart -= (ULONGLONG)20 * 24 * 3600 * 10000000ULL;
    FILETIME ft_old = { (DWORD)ul.LowPart, (DWORD)ul.HighPart };

    HANDLE h = CreateFileW(old_file.wstring().c_str(), FILE_WRITE_ATTRIBUTES, 0, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE)
    {
        SetFileTime(h, &ft_old, &ft_old, &ft_old);
        CloseHandle(h);
    }

    REQUIRE(log::Init(log_dir));
    log::Info("today's log");
    log::Shutdown();

    CHECK_FALSE(fs::exists(old_file));

    fs::path today_file = fs::path(log_dir) / TodayFileName();
    CHECK(fs::exists(today_file));

    std::error_code ec;
    fs::remove_all(log_dir, ec);
}
