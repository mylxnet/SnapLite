// F4 / F5：AutoStart 注册表注入接口测试。
// 只在 HKCU\Software\SnapLiteTest 下建测试键，不读写真实的 Run 项。
// RegDeleteTreeW / GetTickCount64 需要 Vista 及以上声明。
#define _WIN32_WINNT 0x0600
#include <windows.h>

#include <doctest/doctest.h>

#include <string>

#include "app/AutoStart.h"

using namespace snaplite::app;

namespace {

const wchar_t* kTestParent = L"Software\\SnapLiteTest";

// 随机子键，避免并发或多次运行相互干扰
std::wstring RandomSubKey()
{
    return L"Software\\SnapLiteTest\\Run_" + std::to_wstring(GetTickCount64());
}

// 负责建测试键、注入根键；析构时恢复默认并删除整个测试键树
class TestRegistryRoot
{
public:
    explicit TestRegistryRoot(const std::wstring& subKey)
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, kTestParent); // 清理上次残留
        HKEY key = nullptr;
        created_ = RegCreateKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, nullptr, 0,
                                   KEY_ALL_ACCESS, nullptr, &key, nullptr) == ERROR_SUCCESS;
        if (created_)
            RegCloseKey(key);
        AutoStart::SetRegistryRootForTest(HKEY_CURRENT_USER, subKey);
    }

    ~TestRegistryRoot()
    {
        AutoStart::SetRegistryRootForTest(nullptr, L"");       // 恢复 HKCU\...\Run
        RegDeleteTreeW(HKEY_CURRENT_USER, kTestParent);        // 删除整个测试键
    }

    bool Created() const { return created_; }

private:
    bool created_ = false;
};

} // namespace

TEST_CASE("F4 AutoStart Apply/IsEnabled 使用可替换注册表键")
{
    const std::wstring subKey = RandomSubKey();
    TestRegistryRoot root(subKey);
    REQUIRE(root.Created());

    CHECK_FALSE(AutoStart::IsEnabled());

    // 开启：写入带引号的 exe 路径
    REQUIRE(AutoStart::Apply(true));
    CHECK(AutoStart::IsEnabled());

    const std::wstring expected = AutoStart::RunCommand();   // 2026-12-09：开机自启带 --background
    wchar_t buffer[2048]{};
    DWORD size = static_cast<DWORD>(sizeof(buffer));
    HKEY key = nullptr;
    REQUIRE(RegOpenKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, KEY_READ, &key) == ERROR_SUCCESS);
    const LONG rc = RegQueryValueExW(key, L"SnapLite", nullptr, nullptr,
                                     reinterpret_cast<BYTE*>(buffer), &size);
    RegCloseKey(key);
    REQUIRE(rc == ERROR_SUCCESS);

    const std::wstring actual(buffer);
    CHECK(actual == expected);
    REQUIRE(actual.size() >= 2);
    CHECK(actual.front() == L'"');
    CHECK(actual.find(L"\" --background") != std::wstring::npos);

    // 关闭：删除值
    REQUIRE(AutoStart::Apply(false));
    CHECK_FALSE(AutoStart::IsEnabled());
}
