#include "app/AutoStart.h"

#include <windows.h>

#include "util/Paths.h"

namespace snaplite::app {
namespace {

constexpr const wchar_t* kRunKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"SnapLite";

// F4：可被测试替换的根键与子键，默认指向真实的 Run 键
HKEY g_root = HKEY_CURRENT_USER;
std::wstring g_subKey = kRunKey;

} // namespace

void AutoStart::SetRegistryRootForTest(HKEY root, const std::wstring& subKey)
{
    if (root == nullptr)
    {
        g_root = HKEY_CURRENT_USER;
        g_subKey = kRunKey;
    }
    else
    {
        g_root = root;
        g_subKey = subKey;
    }
}

// 开机自启的完整命令：带引号的 exe 路径 + " --background"（只在托盘待命）
std::wstring AutoStart::RunCommand()
{
    return QuotedExePath() + L" --background";
}

std::wstring AutoStart::QuotedExePath()
{
    return L"\"" + paths::GetExePath() + L"\"";
}

bool AutoStart::IsEnabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(g_root, g_subKey.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;

    wchar_t buffer[2048]{};
    DWORD size = static_cast<DWORD>(sizeof(buffer));
    const LONG rc = RegQueryValueExW(key, kValueName, nullptr, nullptr,
                                     reinterpret_cast<BYTE*>(buffer), &size);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

bool AutoStart::Apply(bool enable)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(g_root, g_subKey.c_str(), 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return false;

    LONG rc = ERROR_SUCCESS;
    if (enable)
    {
        // 开机自启带 --background：启动后只在托盘待命，不弹出框选
        const std::wstring value = RunCommand();
        rc = RegSetValueExW(key, kValueName, 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(value.c_str()),
                            static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    }
    else
    {
        rc = RegDeleteValueW(key, kValueName);
        // 值本来就不存在时视为成功
        if (rc == ERROR_FILE_NOT_FOUND)
            rc = ERROR_SUCCESS;
    }

    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

} // namespace snaplite::app
