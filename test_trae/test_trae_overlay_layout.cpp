// 阶段 2a 测试 —— OverlayLayout（T-LAY）
// 依据：doc/tasks/stage2_interfaces.md 第 5 节
// 覆盖：上方放得下/放不下；贴左右边钳制；多显示器负坐标；SizeLabelText 格式

#include <doctest/doctest.h>

#include "capture/Geometry.h"
#include "ui/OverlayLayout.h"

using namespace snaplite::capture;
using namespace snaplite::ui;

// ============ SizeLabelPos ============

TEST_CASE("T-LAY-01 上方放得下 — 贴选区左上角上方 gap=4" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    Rect sel{200, 200, 100, 80};
    Size label{80, 20};
    Rect monitor{0, 0, 1920, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // 期望：x = sel.x = 200
    //        y = sel.y - label.h - gap = 200 - 20 - 4 = 176
    CHECK(pos.x == 200);
    CHECK(pos.y == 176);
}

TEST_CASE("T-LAY-02 上方放不下 — 贴选区内左上角 (x+4, y+4)" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    Rect sel{10, 10, 100, 80};  // sel.y 很小
    Size label{80, 20};
    Rect monitor{0, 0, 1920, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // sel.y - label.h - gap = 10 - 20 - 4 = -14 < monitor.y = 0 → 放不下
    // 应放在 (sel.x+4, sel.y+4)
    CHECK(pos.x == 14);   // 10 + 4
    CHECK(pos.y == 14);   // 10 + 4
}

TEST_CASE("T-LAY-03 上方恰好能放下 — 边界条件" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    // sel.y - label.h - gap == monitor.y
    Rect sel{0, 24, 100, 80};  // sel.y = 24
    Size label{80, 20};
    Rect monitor{0, 0, 1920, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // 24 - 20 - 4 = 0 == monitor.y → 放上方
    CHECK(pos.y == 0);
}

TEST_CASE("T-LAY-04 水平超出 monitor 右边 → 钳制" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    Rect sel{1880, 200, 50, 50};
    Size label{80, 20};
    Rect monitor{0, 0, 1920, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // 若 x=1880，label 右边 = 1880+80 = 1960 > 1920
    // 应钳制使 label.Right() <= monitor.Right()
    CHECK(pos.x + label.w <= 1920);
    // 应该是 1920 - 80 = 1840
    CHECK(pos.x == 1840);
}

TEST_CASE("T-LAY-05 水平超出 monitor 左边（负 x）→ 钳制到 monitor.x" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    // 负坐标：完整虚拟屏 monitor 从 (-1920, 0) 到 (1920, 1080)
    Rect sel{-1900, 200, 50, 50};
    Size label{80, 20};
    Rect monitor{-1920, 0, 3840, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // sel.x = -1900, 上方放得下
    // label.x = -1900, 应 >= monitor.x -1920 ✓
    CHECK(pos.x >= -1920);
}

TEST_CASE("T-LAY-06 多显示器负坐标 — 上方放不下" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    // 完整虚拟屏从 (-1920, 0) 到 (1920, 1080)
    Rect sel{-1910, 5, 100, 100};  // sel.y 接近 monitor 顶部
    Size label{80, 20};
    Rect monitor{-1920, 0, 3840, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // sel.y - label.h - gap = 5 - 20 - 4 = -19 < 0 (monitor.y) → 放不下
    // 应放在选区内 (sel.x+4, sel.y+4)
    CHECK(pos.x == -1906);  // -1910 + 4
    CHECK(pos.y == 9);      // 5 + 4
}

TEST_CASE("T-LAY-07 选区内也需水平钳制" * doctest::test_suite("OverlayLayout::SizeLabelPos"))
{
    Rect sel{1915, 5, 50, 50};  // sel.y 很小 → 选区内放
    Size label{80, 20};
    Rect monitor{0, 0, 1920, 1080};

    Point pos = SizeLabelPos(sel, label, monitor, 4);
    // 选区内：x+4 = 1919, label.Right() = 1919+80 = 1999 > 1920
    // 钳制到 monitor.Right() - label.w = 1920 - 80 = 1840
    CHECK(pos.x + label.w <= 1920);
}

// ============ SizeLabelText ============

TEST_CASE("T-LAY-08 SizeLabelText 正常格式 — 含 U+00D7" * doctest::test_suite("OverlayLayout::SizeLabelText"))
{
    Rect sel{0, 0, 1920, 1080};
    std::wstring text = SizeLabelText(sel);
    // 格式：L"W × H"，其中 × 是 U+00D7
    CHECK(text == L"1920 \u00D7 1080");
}

TEST_CASE("T-LAY-09 SizeLabelText 小尺寸" * doctest::test_suite("OverlayLayout::SizeLabelText"))
{
    Rect sel{100, 200, 1, 1};
    std::wstring text = SizeLabelText(sel);
    CHECK(text == L"1 \u00D7 1");
}

TEST_CASE("T-LAY-10 SizeLabelText 两位数字" * doctest::test_suite("OverlayLayout::SizeLabelText"))
{
    Rect sel{0, 0, 99, 100};
    std::wstring text = SizeLabelText(sel);
    CHECK(text == L"99 \u00D7 100");
}

TEST_CASE("T-LAY-11 SizeLabelText 中间有空格" * doctest::test_suite("OverlayLayout::SizeLabelText"))
{
    // 验证 "W × H" 中间各一个空格
    Rect sel{0, 0, 123, 456};
    std::wstring text = SizeLabelText(sel);
    // 长度："123" + " " + "×" + " " + "456" = 3 + 1 + 1 + 1 + 3 = 9
    // U+00D7 是宽字符中的一个 wchar_t（Windows 上 wchar_t=16bit）
    CHECK(text.size() == 9);
    CHECK(text[3] == L' ');
    CHECK(text[4] == 0x00D7);  // ×
    CHECK(text[5] == L' ');
}
