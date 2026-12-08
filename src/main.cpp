// SnapLite v1.0.0 程序入口
// 启动顺序：DPI 感知 → COM → 单实例 → 日志 → 设置加载（含迁移）→ App → 消息循环。
// --selftest 分支在 COM 之后、单实例之前执行，避免产生托盘 / 热键副作用。

#include <windows.h>
#include <dbghelp.h>
#include <objbase.h>

#include <cstdint>
#include <cwchar>
#include <string>

#include "app/App.h"
#include "app/AutoStart.h"
#include "app/InstanceGuard.h"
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

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    SetDpiAwareness();

    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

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
        snaplite::app::App app(hInstance, settings);
        rc = app.Run();
    }

    snaplite::log::InfoW(L"SnapLite 退出，退出码 " + std::to_wstring(rc));
    snaplite::log::Shutdown();

    if (SUCCEEDED(comResult))
        CoUninitialize();
    return rc;
}
