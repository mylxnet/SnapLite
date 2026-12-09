// 阶段 2b 测试 —— SaveDialog / DefaultSaveName / IsValidFileName（T-SAVE）
// 依据：doc/tasks/stage2_interfaces.md 第 12 节
// 覆盖：DefaultSaveName 格式与补零；IsValidFileName 9 个非法字符、控制字符、
//       空串、空白、保留名、正常中文名

#include <doctest/doctest.h>

#include <windows.h>

#include "util/SaveDialog.h"

using namespace snaplite::util;

// ================= DefaultSaveName =================

TEST_CASE("T-SAVE-01 DefaultSaveName — 格式 SnapLite_yyyyMMdd_HHmmss.png" * doctest::test_suite("SaveDialog::DefaultSaveName"))
{
    SYSTEMTIME t{};
    t.wYear = 2026;
    t.wMonth = 12;
    t.wDay = 9;
    t.wHour = 14;
    t.wMinute = 30;
    t.wSecond = 45;

    std::wstring name = DefaultSaveName(t);
    CHECK(name == L"SnapLite_20261209_143045.png");
}

TEST_CASE("T-SAVE-02 DefaultSaveName — 补零：单位数" * doctest::test_suite("SaveDialog::DefaultSaveName"))
{
    SYSTEMTIME t{};
    t.wYear = 2025;
    t.wMonth = 1;    // 补零 → 01
    t.wDay = 5;      // 补零 → 05
    t.wHour = 2;     // 补零 → 02
    t.wMinute = 3;   // 补零 → 03
    t.wSecond = 7;   // 补零 → 07

    std::wstring name = DefaultSaveName(t);
    CHECK(name == L"SnapLite_20250105_020307.png");
}

TEST_CASE("T-SAVE-03 DefaultSaveName — 午夜 00:00:00" * doctest::test_suite("SaveDialog::DefaultSaveName"))
{
    SYSTEMTIME t{};
    t.wYear = 2026;
    t.wMonth = 1;
    t.wDay = 1;
    t.wHour = 0;
    t.wMinute = 0;
    t.wSecond = 0;

    std::wstring name = DefaultSaveName(t);
    CHECK(name == L"SnapLite_20260101_000000.png");
}

TEST_CASE("T-SAVE-04 DefaultSaveName — 年末" * doctest::test_suite("SaveDialog::DefaultSaveName"))
{
    SYSTEMTIME t{};
    t.wYear = 2099;
    t.wMonth = 12;
    t.wDay = 31;
    t.wHour = 23;
    t.wMinute = 59;
    t.wSecond = 59;

    std::wstring name = DefaultSaveName(t);
    CHECK(name == L"SnapLite_20991231_235959.png");
}

// ================= IsValidFileName =================

TEST_CASE("T-SAVE-05 IsValidFileName — 9 个非法字符都返回 false" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    // \ / : * ? " < > |
    CHECK(IsValidFileName(L"a\\b.png") == false);
    CHECK(IsValidFileName(L"a/b.png") == false);
    CHECK(IsValidFileName(L"a:b.png") == false);
    CHECK(IsValidFileName(L"a*b.png") == false);
    CHECK(IsValidFileName(L"a?b.png") == false);
    CHECK(IsValidFileName(L"a\"b.png") == false);
    CHECK(IsValidFileName(L"a<b.png") == false);
    CHECK(IsValidFileName(L"a>b.png") == false);
    CHECK(IsValidFileName(L"a|b.png") == false);
}

TEST_CASE("T-SAVE-06 IsValidFileName — 控制字符返回 false" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    // 控制字符 0x00-0x1F
    for (wchar_t c = 0x00; c <= 0x1F; ++c) {
        std::wstring name = L"a";
        name += c;
        name += L".png";
        bool valid = IsValidFileName(name);
        CHECK_MESSAGE(valid == false, "控制字符 0x%02X 应判为无效", (int)c);
    }
}

TEST_CASE("T-SAVE-07 IsValidFileName — 空串和纯空白返回 false" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    CHECK(IsValidFileName(L"") == false);
    CHECK(IsValidFileName(L"   ") == false);
    CHECK(IsValidFileName(L"  .png") == false);
}

TEST_CASE("T-SAVE-08 IsValidFileName — 只有扩展名返回 false" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    CHECK(IsValidFileName(L".png") == false);
    CHECK(IsValidFileName(L".jpg") == false);
    CHECK(IsValidFileName(L"...") == false);
}

TEST_CASE("T-SAVE-09 IsValidFileName — 保留名（CON/PRN/AUX/NUL）返回 false" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    // 保留名不区分大小写
    CHECK(IsValidFileName(L"CON")   == false);
    CHECK(IsValidFileName(L"con")   == false);
    CHECK(IsValidFileName(L"Con")   == false);
    CHECK(IsValidFileName(L"PRN")   == false);
    CHECK(IsValidFileName(L"AUX")   == false);
    CHECK(IsValidFileName(L"NUL")   == false);
    CHECK(IsValidFileName(L"nul")   == false);

    // 保留名带扩展名也算
    CHECK(IsValidFileName(L"CON.png")   == false);
    CHECK(IsValidFileName(L"con.jpg")   == false);
    CHECK(IsValidFileName(L"AUX.bmp")  == false);
}

TEST_CASE("T-SAVE-10 IsValidFileName — COM1-9、LPT1-9 保留名" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    // COM1–9 不区分大小写
    for (int i = 1; i <= 9; ++i) {
        wchar_t name[16];
        swprintf(name, L"COM%d", i);
        CHECK(IsValidFileName(name) == false);

        swprintf(name, L"com%d.png", i);  // 带扩展名
        CHECK(IsValidFileName(name) == false);
    }
    // LPT1–9
    for (int i = 1; i <= 9; ++i) {
        wchar_t name[16];
        swprintf(name, L"LPT%d", i);
        CHECK(IsValidFileName(name) == false);

        swprintf(name, L"lpt%d.jpg", i);
        CHECK(IsValidFileName(name) == false);
    }
}

TEST_CASE("T-SAVE-11 IsValidFileName — 正常英文名返回 true" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    CHECK(IsValidFileName(L"test.png") == true);
    CHECK(IsValidFileName(L"my_screenshot_2026.png") == true);
    CHECK(IsValidFileName(L"simple") == true);  // 无扩展名也可以
}

TEST_CASE("T-SAVE-12 IsValidFileName — 正常中文名返回 true" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    CHECK(IsValidFileName(L"我的截图.png") == true);
    CHECK(IsValidFileName(L"截图_测试_2026.jpg") == true);
    CHECK(IsValidFileName(L"快照-备份.png") == true);
}

TEST_CASE("T-SAVE-13 IsValidFileName — 接近保留名但不是" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    // 这些应该是有效的
    CHECK(IsValidFileName(L"CON_backup.png") == true);
    CHECK(IsValidFileName(L"myCON.png") == true);
    CHECK(IsValidFileName(L"COM1_backup.png") == true);
    CHECK(IsValidFileName(L"LPT1_data.png") == true);
}

TEST_CASE("T-SAVE-14 IsValidFileName — 末尾空格或点（Windows 会自动去掉，这里可能判无效）" * doctest::test_suite("SaveDialog::IsValidFileName"))
{
    // 视实现而定，但标准做法是末尾空格/点判无效
    // 测试只确认：不崩溃
    CHECK_NOTHROW(IsValidFileName(L"test.png "));
    CHECK_NOTHROW(IsValidFileName(L"test."));
}
