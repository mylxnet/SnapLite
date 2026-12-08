// 独立复测 / 回归测试 —— 开机自启（T-AUTO）
// 依据：PROJECT.md 第 4.5 节、第 5.1 节、第 7 节；stage1.md 第 B.6 节
// 回归：编码 Agent 已新增 SetRegistryRootForTest() 接口（TP-1 修复），
//   测试使用 HKCU\Software\SnapLiteTraeTest\Run_<随机>，结束后删除。

#include <doctest/doctest.h>

#include "app/AutoStart.h"

#include <cwchar>
#include <random>
#include <string>
#include <windows.h>

using namespace snaplite::app;

namespace {

// 生成一个随机子键名，确保每次测试用独立的注册表路径
std::wstring MakeTestSubKey()
{
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(0, 0x7FFFFFFF);
    wchar_t buf[64];
    swprintf_s(buf, L"Software\\SnapLiteTraeTest\\Run_%08X", dist(gen));
    return buf;
}

// 测试完成后清理注册表：删除我们自己创建的子键
void CleanupTestKey(const std::wstring& subKey)
{
    // 先删除 value（如果有）
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS)
    {
        RegDeleteValueW(key, L"SnapLite");
        RegCloseKey(key);
    }
    // 再删除子键本身
    RegDeleteKeyW(HKEY_CURRENT_USER, subKey.c_str());
}

// 确保子键存在（RegCreateKeyExW），因为 AutoStart::Apply 假设父键已存在
void EnsureSubKeyExists(const std::wstring& subKey)
{
    HKEY key = nullptr;
    RegCreateKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, nullptr,
                    0, KEY_ALL_ACCESS, nullptr, &key, nullptr);
    if (key) RegCloseKey(key);
}

} // namespace

TEST_CASE("T-AUTO-01 QuotedExePath 返回带引号的可执行路径" * doctest::test_suite("AutoStart"))
{
    auto p = AutoStart::QuotedExePath();
    CHECK_FALSE(p.empty());
    CHECK(p.front() == L'"');
    CHECK(p.back() == L'"');
}

TEST_CASE("T-AUTO-02 Apply(true) 写入 Run 项" * doctest::test_suite("AutoStart"))
{
    const std::wstring subKey = MakeTestSubKey();
    EnsureSubKeyExists(subKey);
    AutoStart::SetRegistryRootForTest(HKEY_CURRENT_USER, subKey);

    // 恢复函数：重置到默认注册表路径，并清理测试键
    auto cleanup = [&]() {
        AutoStart::SetRegistryRootForTest(nullptr, L"");
        CleanupTestKey(subKey);
    };
    struct Guard {
        decltype(cleanup)* f;
        ~Guard() { (*f)(); }
    } guard{&cleanup};

    // 初始状态：未启用
    CHECK_FALSE(AutoStart::IsEnabled());

    // 启用
    CHECK(AutoStart::Apply(true));
    CHECK(AutoStart::IsEnabled());

    // 幂等：再次启用仍返回成功
    CHECK(AutoStart::Apply(true));
    CHECK(AutoStart::IsEnabled());
}

TEST_CASE("T-AUTO-03 Apply(false) 删除 Run 项" * doctest::test_suite("AutoStart"))
{
    const std::wstring subKey = MakeTestSubKey();
    EnsureSubKeyExists(subKey);
    AutoStart::SetRegistryRootForTest(HKEY_CURRENT_USER, subKey);

    auto cleanup = [&]() {
        AutoStart::SetRegistryRootForTest(nullptr, L"");
        CleanupTestKey(subKey);
    };
    struct Guard { decltype(cleanup)* f; ~Guard() { (*f)(); } } guard{&cleanup};

    // 先开启
    REQUIRE(AutoStart::Apply(true));
    REQUIRE(AutoStart::IsEnabled());

    // 再关闭
    CHECK(AutoStart::Apply(false));
    CHECK_FALSE(AutoStart::IsEnabled());

    // 幂等：对不存在的值调用 Apply(false) 仍成功（代码里视为成功）
    CHECK(AutoStart::Apply(false));
    CHECK_FALSE(AutoStart::IsEnabled());
}

TEST_CASE("T-AUTO-04 IsEnabled 独立子键互不干扰" * doctest::test_suite("AutoStart"))
{
    const std::wstring k1 = MakeTestSubKey();
    const std::wstring k2 = MakeTestSubKey();
    EnsureSubKeyExists(k1);
    EnsureSubKeyExists(k2);

    auto cleanup = [&]() {
        AutoStart::SetRegistryRootForTest(nullptr, L"");
        CleanupTestKey(k1);
        CleanupTestKey(k2);
    };
    struct Guard { decltype(cleanup)* f; ~Guard() { (*f)(); } } guard{&cleanup};

    // 在 k1 里开启
    AutoStart::SetRegistryRootForTest(HKEY_CURRENT_USER, k1);
    REQUIRE(AutoStart::Apply(true));
    REQUIRE(AutoStart::IsEnabled());

    // 切换到 k2——应该看不到 k1 的设置
    AutoStart::SetRegistryRootForTest(HKEY_CURRENT_USER, k2);
    CHECK_FALSE(AutoStart::IsEnabled());

    // 切回 k1——仍在
    AutoStart::SetRegistryRootForTest(HKEY_CURRENT_USER, k1);
    CHECK(AutoStart::IsEnabled());
}

TEST_CASE("T-AUTO-05 SetRegistryRootForTest(nullptr) 恢复默认" * doctest::test_suite("AutoStart"))
{
    // 当前在默认路径下 IsEnabled 可能真的有值，这里只验证 SetRegistryRootForTest 调用本身不崩溃
    AutoStart::SetRegistryRootForTest(nullptr, L"");
    // 不检查 IsEnabled 返回值——那取决于用户真实机器上的设置
    CHECK_NOTHROW(AutoStart::IsEnabled());
}
