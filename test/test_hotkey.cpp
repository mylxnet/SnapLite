// U14 / U15 / H1：快捷键解析、校验与序列化往返
#include <windows.h>

#include <doctest/doctest.h>

#include "app/HotkeyDef.h"

using namespace snaplite::app;

TEST_CASE("U14 解析 Control|Shift|O 与 Alt|F1")
{
    const ParseResult first = ParseHotkey(L"Control|Shift|O");
    REQUIRE(first.ok);
    CHECK(first.def.mods == (kModControl | kModShift));
    CHECK(first.def.vk == 'O');
    CHECK(first.def.keyName == L"O");
    CHECK(first.def.Valid());

    const ParseResult second = ParseHotkey(L"Alt|F1");
    REQUIRE(second.ok);
    CHECK(second.def.mods == kModAlt);
    CHECK(second.def.vk == VK_F1);
    CHECK(second.def.keyName == L"F1");
    CHECK(second.def.Valid());
}

// F1：ParseHotkey 的 ok 必须与 def.Valid() 一致，无修饰键直接解析失败
TEST_CASE("U15 没有修饰键时解析失败")
{
    const ParseResult result = ParseHotkey(L"O");
    CHECK_FALSE(result.ok);
    CHECK(result.error == L"快捷键必须包含至少一个修饰键（Ctrl / Shift / Alt / Win）");
    CHECK_FALSE(result.def.Valid());
    CHECK(result.def.mods == 0);

    CHECK_FALSE(ParseHotkey(L"").ok);
    CHECK_FALSE(ParseHotkey(L"Control|").ok);
    CHECK_FALSE(ParseHotkey(L"Control|NotAKey").ok);
}

// F2 / F3：大小写不敏感（Serialize 仍输出规范写法）；重复修饰键（含别名）报错
TEST_CASE("F2/F3 大小写不敏感与重复修饰键")
{
    const ParseResult lower = ParseHotkey(L"control|shift|o");
    REQUIRE(lower.ok);
    CHECK(lower.def.Valid());
    CHECK(lower.def.Serialize() == L"Control|Shift|O");

    const ParseResult upper = ParseHotkey(L"ALT|f1");
    REQUIRE(upper.ok);
    CHECK(upper.def.Valid());
    CHECK(upper.def.mods == kModAlt);
    CHECK(upper.def.vk == VK_F1);
    CHECK(upper.def.Serialize() == L"Alt|F1");

    const ParseResult dupSame = ParseHotkey(L"Control|Control|O");
    CHECK_FALSE(dupSame.ok);
    CHECK(dupSame.error == L"修饰键重复：Control");

    const ParseResult dupAlias = ParseHotkey(L"Control|Ctrl|O");
    CHECK_FALSE(dupAlias.ok);
    CHECK(dupAlias.error == L"修饰键重复：Ctrl");

    const ParseResult dupLower = ParseHotkey(L"control|CONTROL|O");
    CHECK_FALSE(dupLower.ok);
    CHECK(dupLower.error == L"修饰键重复：CONTROL");
}

TEST_CASE("H1 HotkeyDef 序列化往返")
{
    const wchar_t* samples[] = {
        L"Control|Shift|O",
        L"Alt|F1",
        L"Control|Windows|D5",
    };

    for (const wchar_t* sample : samples)
    {
        const ParseResult parsed = ParseHotkey(sample);
        REQUIRE(parsed.ok);
        CHECK(parsed.def.Valid());
        CHECK(parsed.def.Serialize() == std::wstring(sample));
    }
}
