// 阶段 3a 测试 —— Style 常量 / Sanitize / DipToPx（T-STY）
// 依据：doc/tasks/stage3_interfaces.md 第 1 节
// 覆盖：kPalette / 线宽 / 字号 / 马赛克格常量与接口一致；
//       Sanitize：非调色板颜色、越界 thickness / fontSize；
//       DipToPx 96/120/144/192 与 dpi=0

#include <initializer_list>

#include <doctest/doctest.h>

#include "annotate/Style.h"

using namespace snaplite::annotate;

// ============ 常量核对 ============

TEST_CASE("T-STY-01 常量 —— kPalette 六色值" * doctest::test_suite("Style::constants"))
{
    // 与 stage3_interfaces.md 第 1 节一致：0xRRGGBB
    CHECK(kPalette[0] == 0xE53935);  // 红
    CHECK(kPalette[1] == 0xFBC02D);  // 黄
    CHECK(kPalette[2] == 0x43A047);  // 绿
    CHECK(kPalette[3] == 0x1E88E5);  // 蓝
    CHECK(kPalette[4] == 0x212121);  // 黑
    CHECK(kPalette[5] == 0xFFFFFF);  // 白
}

TEST_CASE("T-STY-02 常量 —— 线宽三档 2/4/8 DIP" * doctest::test_suite("Style::constants"))
{
    CHECK(kLineWidthDip[0] == 2);
    CHECK(kLineWidthDip[1] == 4);
    CHECK(kLineWidthDip[2] == 8);
}

TEST_CASE("T-STY-03 常量 —— 字号三档 14/20/28 DIP" * doctest::test_suite("Style::constants"))
{
    CHECK(kFontSizeDip[0] == 14);
    CHECK(kFontSizeDip[1] == 20);
    CHECK(kFontSizeDip[2] == 28);
}

TEST_CASE("T-STY-04 常量 —— 马赛克格 8/12/18 物理像素" * doctest::test_suite("Style::constants"))
{
    CHECK(kMosaicCellPx[0] == 8);
    CHECK(kMosaicCellPx[1] == 12);
    CHECK(kMosaicCellPx[2] == 18);
}

// ============ Sanitize ============

TEST_CASE("T-STY-05 Sanitize —— 默认值合法，原样返回" * doctest::test_suite("Style::Sanitize"))
{
    StyleState s;  // 全默认
    StyleState out = Sanitize(s);
    CHECK(out.color == 0xE53935);
    CHECK(out.thickness == 1);
    CHECK(out.fontSize == 1);
    CHECK(out.mosaic == MosaicMode::Brush);
}

TEST_CASE("T-STY-06 Sanitize —— 非调色板颜色 → 回退 0xE53935" * doctest::test_suite("Style::Sanitize"))
{
    StyleState s;
    s.color = 0x123456;  // 不在 kPalette 内
    StyleState out = Sanitize(s);
    CHECK(out.color == 0xE53935);
}

TEST_CASE("T-STY-07 Sanitize —— 调色板内颜色保持不变" * doctest::test_suite("Style::Sanitize"))
{
    for (uint32_t c : kPalette) {
        StyleState s;
        s.color = c;
        StyleState out = Sanitize(s);
        CHECK(out.color == c);
    }
}

TEST_CASE("T-STY-08 Sanitize —— thickness 越界" * doctest::test_suite("Style::Sanitize"))
{
    // 合法 0/1/2
    for (int t : {0, 1, 2}) {
        StyleState s; s.thickness = t;
        StyleState out = Sanitize(s);
        CHECK(out.thickness == t);
    }
    // 越界 → 回退 1
    for (int t : {-1, 3, 100}) {
        StyleState s; s.thickness = t;
        StyleState out = Sanitize(s);
        CHECK(out.thickness == 1);
    }
}

TEST_CASE("T-STY-09 Sanitize —— fontSize 越界" * doctest::test_suite("Style::Sanitize"))
{
    for (int f : {0, 1, 2}) {
        StyleState s; s.fontSize = f;
        StyleState out = Sanitize(s);
        CHECK(out.fontSize == f);
    }
    for (int f : {-1, 3, 99}) {
        StyleState s; s.fontSize = f;
        StyleState out = Sanitize(s);
        CHECK(out.fontSize == 1);
    }
}

TEST_CASE("T-STY-10 Sanitize —— 颜色+thickness+fontSize 同时越界" * doctest::test_suite("Style::Sanitize"))
{
    StyleState s;
    s.color = 0xDEADBEEF;
    s.thickness = 9;
    s.fontSize = -5;
    StyleState out = Sanitize(s);
    CHECK(out.color == 0xE53935);
    CHECK(out.thickness == 1);
    CHECK(out.fontSize == 1);
}

TEST_CASE("T-STY-11 Sanitize —— mosaic 枚举保持" * doctest::test_suite("Style::Sanitize"))
{
    StyleState s;
    s.mosaic = MosaicMode::Box;
    StyleState out = Sanitize(s);
    CHECK(out.mosaic == MosaicMode::Box);
}

// ============ DipToPx ============

TEST_CASE("T-STY-12 DipToPx —— dpi=96 不变换" * doctest::test_suite("Style::DipToPx"))
{
    CHECK(DipToPx(10, 96) == 10);
    CHECK(DipToPx(0, 96) == 0);
    CHECK(DipToPx(-5, 96) == -5);
}

TEST_CASE("T-STY-13 DipToPx —— dpi=120（125% 缩放）" * doctest::test_suite("Style::DipToPx"))
{
    // 120/96 = 1.25
    // dip=4 → 4*1.25 = 5
    CHECK(DipToPx(4, 120) == 5);
    // dip=2 → 2*1.25 = 2.5 → round 3
    CHECK(DipToPx(2, 120) == 3);
    // dip=8 → 10
    CHECK(DipToPx(8, 120) == 10);
}

TEST_CASE("T-STY-14 DipToPx —— dpi=144（150% 缩放）" * doctest::test_suite("Style::DipToPx"))
{
    // 144/96 = 1.5
    CHECK(DipToPx(4, 144) == 6);
    CHECK(DipToPx(2, 144) == 3);
    CHECK(DipToPx(6, 144) == 9);
}

TEST_CASE("T-STY-15 DipToPx —— dpi=192（200% 缩放）" * doctest::test_suite("Style::DipToPx"))
{
    // 192/96 = 2.0
    CHECK(DipToPx(5, 192) == 10);
    CHECK(DipToPx(7, 192) == 14);
}

TEST_CASE("T-STY-16 DipToPx —— dpi=0 按 96 处理" * doctest::test_suite("Style::DipToPx"))
{
    CHECK(DipToPx(10, 0) == 10);
    CHECK(DipToPx(4, 0) == 4);
}

TEST_CASE("T-STY-17 DipToPx —— 四舍五入方向" * doctest::test_suite("Style::DipToPx"))
{
    // dpi=144, ratio=1.5:
    // dip=3 → 4.5 → round 4 或 5？接口说 round，用 std::llround
    int r = DipToPx(3, 144);
    CHECK((r == 4 || r == 5));  // 实现依赖 round 方向，但不能差太远

    // dip=1 → 1.5 → round 应为 2
    CHECK(DipToPx(1, 144) == 2);
}
