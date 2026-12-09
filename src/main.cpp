// SnapLite v1.0.0 程序入口
// 启动顺序：DPI 感知 → COM → 单实例 → 日志 → 设置加载（含迁移）→ App → 消息循环。
// --selftest 分支在 COM 之后、单实例之前执行，避免产生托盘 / 热键副作用。

#include <windows.h>
#include <dbghelp.h>
#include <objbase.h>
#include <psapi.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

#include "app/App.h"
#include "app/AutoStart.h"
#include "app/InstanceGuard.h"
#include "capture/Monitor.h"
#include "capture/OverlayWindow.h"
#include "capture/ScreenShot.h"
#include "selftest.h"
#include "settings/Migration.h"
#include "settings/Settings.h"
#include "util/Logger.h"
#include "util/Paths.h"
#include "util/Strings.h"
#include "version.h"

namespace {

// 优先使用 Per-Monitor V2；老系统回退到 SetProcessDPIAware
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
void SetDpiAwareness()
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    using ContextFn = BOOL (WINAPI*)(void*);
    auto setContext = reinterpret_cast<ContextFn>(
        GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (setContext)
    {
        // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 == -3
        setContext(reinterpret_cast<void*>(static_cast<intptr_t>(-3)));
        return;
    }

    using PlainFn = BOOL (WINAPI*)();
    auto setPlain = reinterpret_cast<PlainFn>(
        GetProcAddress(user32, "SetProcessDPIAware"));
    if (setPlain)
        setPlain();
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// 未处理异常：写日志和 minidump 到日志目录
LONG WINAPI CrashFilter(EXCEPTION_POINTERS* exception)
{
    snaplite::log::Error("未处理异常，正在写 minidump");

    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t fileName[128]{};
    std::swprintf(fileName, 128, L"SnapLite_crash_%04d%02d%02d_%02d%02d%02d.dmp",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    const std::wstring dir = snaplite::paths::GetLogDir();
    snaplite::paths::EnsureDir(dir);
    HANDLE h = CreateFileW((dir + L"\\" + fileName).c_str(), GENERIC_WRITE,
                           0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION info{};
        info.ThreadId = GetCurrentThreadId();
        info.ExceptionPointers = exception;
        info.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), h,
                          MiniDumpNormal, &info, nullptr, nullptr);
        CloseHandle(h);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// --memtest 的轮数；未指定返回 0
int MemTestRounds()
{
    const wchar_t* p = std::wcsstr(GetCommandLineW(), L"--memtest");
    if (!p)
        return 0;
    p += std::wcslen(L"--memtest");
    while (*p == L' ' || *p == L'\t' || *p == L'=')
        ++p;
    const long value = std::wcstol(p, nullptr, 10);
    return value > 0 ? static_cast<int>(value) : 0;
}

// 内存自测（仅测试用）：截图 → 建遮罩窗口 → 立即销毁，不调用 ShowWindow / Run。
// 每轮把 WorkingSetSize 与 PrivateUsage（字节）写到 exe 同级 memtest_result.txt，一行两个数。
int RunMemTest(HINSTANCE instance, int rounds)
{
    wchar_t module[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
    {
        std::printf("memtest: 无法取得 exe 路径\n");
        return 1;
    }

    std::wstring path(module, length);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
    {
        std::printf("memtest: exe 路径没有目录部分\n");
        return 1;
    }
    path.erase(slash + 1);
    path += L"memtest_result.txt";

    std::string output;
    output.reserve(static_cast<size_t>(rounds) * 32);

    for (int i = 1; i <= rounds; ++i)
    {
        {
            snaplite::capture::GdiScreenSource source;
            snaplite::capture::Image shot;
            snaplite::capture::VirtualScreen vs;
            if (!source.Capture(shot, vs) || shot.Empty())
            {
                std::printf("memtest: 第 %d 轮截图失败\n", i);
                return 1;
            }

            snaplite::capture::SystemMonitorProvider provider(
                snaplite::capture::Point{vs.bounds.x, vs.bounds.y});
            std::vector<snaplite::capture::MonitorDesc> monitors = provider.Monitors();

            // Create 只建隐藏窗口与 D2D 资源；离开作用域立即销毁，全程不显示
            snaplite::capture::OverlayWindow overlay(instance, std::move(shot), vs, std::move(monitors));
            if (!overlay.Create())
            {
                std::printf("memtest: 第 %d 轮创建遮罩失败\n", i);
                return 1;
            }
        }

        PROCESS_MEMORY_COUNTERS_EX counters{};
        counters.cb = sizeof(counters);
        if (!GetProcessMemoryInfo(GetCurrentProcess(),
                                  reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                                  sizeof(counters)))
        {
            std::printf("memtest: 第 %d 轮读取内存计数失败\n", i);
            return 1;
        }

        char line[96]{};
        std::snprintf(line, sizeof(line), "%llu %llu\n",
                      static_cast<unsigned long long>(counters.WorkingSetSize),
                      static_cast<unsigned long long>(counters.PrivateUsage));
        output += line;
    }

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        std::printf("memtest: 无法写入 memtest_result.txt\n");
        return 1;
    }

    DWORD written = 0;
    const BOOL ok = WriteFile(file, output.data(), static_cast<DWORD>(output.size()), &written, nullptr);
    CloseHandle(file);
    return ok && written == output.size() ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    SetDpiAwareness();

    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // 内存自测：只建隐藏窗口，不显示，不影响托盘与单实例
    const int memtestRounds = MemTestRounds();
    if (memtestRounds > 0)
    {
        const int rc = RunMemTest(hInstance, memtestRounds);
        if (SUCCEEDED(comResult))
            CoUninitialize();
        return rc;
    }

    // 自测只需要 COM / WIC，不需要走单实例与托盘
    if (std::wcsstr(GetCommandLineW(), L"--selftest") != nullptr)
    {
        const int rc = snaplite::selftest::RunSelfTest();
        if (SUCCEEDED(comResult))
            CoUninitialize();
        return rc;
    }

    // 单实例：第二个实例广播唤醒消息后以 0 退出
    snaplite::app::InstanceGuard guard;
    if (!guard.Acquired())
    {
        PostMessageW(HWND_BROADCAST, snaplite::app::GetWakeupMessage(), 0, 0);
        if (SUCCEEDED(comResult))
            CoUninitialize();
        return 0;
    }

    snaplite::log::Init(snaplite::paths::GetLogDir());
    snaplite::log::Info(std::string("SnapLite v") + SNAPLITE_VERSION + " 启动");

    // 配置迁移失败不影响启动，随后 Load() 会用默认值
    snaplite::settings::MigrateFromV1();
    const snaplite::settings::Settings settings = snaplite::settings::Load();

    if (!snaplite::app::AutoStart::Apply(settings.runAtStartup))
        snaplite::log::WarnW(L"开机自启状态同步失败");

    SetUnhandledExceptionFilter(&CrashFilter);

    int rc = 1;
    {
        const bool background = std::wcsstr(GetCommandLineW(), L"--background") != nullptr;
        snaplite::app::App app(hInstance, settings, background);
        rc = app.Run();
    }

    snaplite::log::InfoW(L"SnapLite 退出，退出码 " + std::to_wstring(rc));
    snaplite::log::Shutdown();

    if (SUCCEEDED(comResult))
        CoUninitialize();
    return rc;
}
