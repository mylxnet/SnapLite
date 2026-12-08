// 独立复测 —— 快捷键（T-HK）
// 依据：PROJECT.md 第 4.1 节、第 12.1 节 U14/U15；stage1.md 第 B.5 节、第 C 节 H1
//
// 覆盖点：
//   - Control|Shift|O、Alt|F1、Control|Windows|D5 解析与往返
//   - 无修饰键无效
//   - 未知键名、空串、重复修饰键、大小写、多余空格、| 结尾等非法输入不崩溃且判无效
//   - A–Z、D0–D9、F1–F12 全覆盖

#include <doctest/doctest.h>

#include <windows.h>

#include "app/HotkeyDef.h"

using namespace snaplite::app;

TEST_CASE("T-HK-01 正常组合解析与往返" * doctest::test_suite("Hotkey"))
{
    // Control|Shift|O
    {
        auto r = ParseHotkey(L"Control|Shift|O");
        REQUIRE(r.ok);
        CHECK(r.def.mods == (kModControl | kModShift));
        CHECK(r.def.vk == 'O');
        CHECK(r.def.Serialize() == L"Control|Shift|O");
    }
    // Alt|F1
    {
        auto r = ParseHotkey(L"Alt|F1");
        REQUIRE(r.ok);
        CHECK(r.def.mods == kModAlt);
        CHECK(r.def.vk == VK_F1);
        CHECK(r.def.Serialize() == L"Alt|F1");
    }
    // Control|Windows|D5 — D5 按 WPF Key 名应为主键盘 '5'（VK 0x35），而非 VK_NUMPAD5
    {
        auto r = ParseHotkey(L"Control|Windows|D5");
        REQUIRE(r.ok);
        CHECK(r.def.mods == (kModControl | kModWindows));
        CHECK(r.def.vk == '5');
        CHECK(r.def.Serialize() == L"Control|Windows|D5");
    }
}

TEST_CASE("T-HK-02 无修饰键无效" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"O");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(r.error.empty());
}

TEST_CASE("T-HK-03 未知键名无效" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"Control|Shift|XYZ");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(r.error.empty());
}

TEST_CASE("T-HK-04 空串无效" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(r.error.empty());
}

TEST_CASE("T-HK-05 重复修饰键（如 Control|Control|O）无效" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"Control|Control|O");
    CHECK_FALSE(r.ok);
}

TEST_CASE("T-HK-06 大小写不敏感" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"control|shift|o");
    REQUIRE(r.ok);
    CHECK(r.def.Serialize() == L"Control|Shift|O");
}

TEST_CASE("T-HK-07 多余空格（前后或中间）" * doctest::test_suite("Hotkey"))
{
    // 前后空格应被接受
    auto r = ParseHotkey(L"  Control | Shift | O  ");
    CHECK(r.ok);
    // 或者实现可能拒绝 —— 不崩溃即可，但我们倾向于认为应能 trim
}

TEST_CASE("T-HK-08 | 结尾无效" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"Control|Shift|");
    CHECK_FALSE(r.ok);
}

TEST_CASE("T-HK-09 修饰键结尾无效（如 Control|Shift）" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"Control|Shift");
    CHECK_FALSE(r.ok);
}

TEST_CASE("T-HK-10 A–Z 全覆盖" * doctest::test_suite("Hotkey"))
{
    for (int c = 'A'; c <= 'Z'; ++c)
    {
        std::wstring text = L"Control|Shift|";
        text += (wchar_t)c;
        auto r = ParseHotkey(text);
        INFO("Testing key ", (char)c, " ok=", r.ok, " err=", r.error);
        CHECK(r.ok);
        CHECK(r.def.vk == c);
    }
}

TEST_CASE("T-HK-11 D0–D9 全覆盖" * doctest::test_suite("Hotkey"))
{
    const wchar_t* names[] = {
        L"D0", L"D1", L"D2", L"D3", L"D4", L"D5", L"D6", L"D7", L"D8", L"D9"
    };
    const int vks[] = {
        '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'
    };
    for (int i = 0; i < 10; ++i)
    {
        std::wstring text = L"Alt|";
        text += names[i];
        auto r = ParseHotkey(text);
        INFO("Testing ", (char*)names[i], " ok=", r.ok);
        CHECK(r.ok);
        CHECK(r.def.vk == vks[i]);
    }
}

TEST_CASE("T-HK-12 F1–F12 全覆盖" * doctest::test_suite("Hotkey"))
{
    for (int i = 1; i <= 12; ++i)
    {
        wchar_t buf[16];
        swprintf_s(buf, L"F%d", i);
        std::wstring text = L"Shift|";
        text += buf;
        auto r = ParseHotkey(text);
        INFO("Testing ", i, " ok=", r.ok, " err=", r.error);
        CHECK(r.ok);
        CHECK(r.def.vk == (VK_F1 + i - 1));
    }
}

// ======== 回归补充（编码 Agent 修复后新增） ========

TEST_CASE("T-HK-13 别名重复：Control|Ctrl|O 无效" * doctest::test_suite("Hotkey"))
{
    // Ctrl 是 Control 的别名，两者指向同一修饰键位，应判重复
    auto r = ParseHotkey(L"Control|Ctrl|O");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(r.error.empty());
    INFO("error=", r.error);
}

TEST_CASE("T-HK-14 大小写不敏感：ALT|f1 有效" * doctest::test_suite("Hotkey"))
{
    // 混合大小写：ALT 是大写修饰键名，f1 是小写按键
    auto r = ParseHotkey(L"ALT|f1");
    REQUIRE(r.ok);
    CHECK(r.def.mods == kModAlt);
    CHECK(r.def.vk == VK_F1);
    // Serialize() 应输出规范写法
    CHECK(r.def.Serialize() == L"Alt|F1");
}

TEST_CASE("T-HK-15 小写修饰键序列化为规范写法" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"control|shift|o");
    REQUIRE(r.ok);
    CHECK(r.def.mods == (kModControl | kModShift));
    CHECK(r.def.vk == 'O');
    // 关键断言：Serialize() 输出规范写法
    CHECK(r.def.Serialize() == L"Control|Shift|O");
}

TEST_CASE("T-HK-16 Win 别名与 Windows 判为重复" * doctest::test_suite("Hotkey"))
{
    auto r = ParseHotkey(L"Win|Windows|O");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(r.error.empty());
}
