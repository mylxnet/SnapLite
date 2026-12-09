// 阶段 3b 测试 —— 属性栏模型（T-SB）
// 依据：doc/tasks/stage3b_interfaces.md 第 11 节
// 覆盖：BuildStyleBar 五种工具的项目顺序、数量、分隔位置、checked 与样式一致；
//       Mosaic 无颜色项；None 为空；
//       ScaleStyleMetrics 96/144/192；StyleBarSize；
//       PlaceStyleBar：工具栏在下方/上方/内侧、翻转、钳制；
//       StyleBarHitTest 每项中心、分隔、外部；
//       ApplyStyleItem 四种项

#include <doctest/doctest.h>

#include "ui/StyleBar.h"
#include "ui/Toolbar.h"
#include "capture/Geometry.h"
#include "annotate/Style.h"

using namespace snaplite::ui;
using namespace snaplite::annotate;
using namespace snaplite::capture;

// ============ BuildStyleBar ============

TEST_CASE("T-SB-01 BuildStyleBar —— Rect 顺序：6 色 | 分隔 | 3 档粗细" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;  // 默认：color=0xE53935, thickness=1
    auto items = BuildStyleBar(Tool::Rect, s);

    // 数量：6 色 + 1 分隔 + 3 粗细 = 10
    CHECK(items.size() == 10);

    // 前 6 个是 Color
    for (int i = 0; i < 6; i++) {
        CHECK(items[i].kind == StyleItemKind::Color);
        CHECK(items[i].value == i);  // 调色板下标
    }
    // 第 7 个是分隔
    CHECK(items[6].kind == StyleItemKind::Separator);
    // 后 3 个是 Thickness
    for (int i = 7; i < 10; i++) {
        CHECK(items[i].kind == StyleItemKind::Thickness);
        CHECK(items[i].value == (i - 7));
    }
}

TEST_CASE("T-SB-02 BuildStyleBar —— Ellipse 同 Rect" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;
    auto rect_items = BuildStyleBar(Tool::Rect, s);
    auto ellipse_items = BuildStyleBar(Tool::Ellipse, s);
    CHECK(ellipse_items.size() == rect_items.size());
    for (size_t i = 0; i < rect_items.size(); i++) {
        CHECK(ellipse_items[i].kind == rect_items[i].kind);
        CHECK(ellipse_items[i].value == rect_items[i].value);
    }
}

TEST_CASE("T-SB-03 BuildStyleBar —— Arrow 同 Rect" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;
    auto rect_items = BuildStyleBar(Tool::Rect, s);
    auto arrow_items = BuildStyleBar(Tool::Arrow, s);
    CHECK(arrow_items.size() == rect_items.size());
    for (size_t i = 0; i < rect_items.size(); i++) {
        CHECK(arrow_items[i].kind == rect_items[i].kind);
        CHECK(arrow_items[i].value == rect_items[i].value);
    }
}

TEST_CASE("T-SB-04 BuildStyleBar —— Pen 同 Rect" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;
    auto rect_items = BuildStyleBar(Tool::Rect, s);
    auto pen_items = BuildStyleBar(Tool::Pen, s);
    CHECK(pen_items.size() == rect_items.size());
}

TEST_CASE("T-SB-05 BuildStyleBar —— Text：6 色 | 分隔 | 3 档字号" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;
    auto items = BuildStyleBar(Tool::Text, s);

    CHECK(items.size() == 10);

    // 前 6 个 Color
    for (int i = 0; i < 6; i++) {
        CHECK(items[i].kind == StyleItemKind::Color);
    }
    // 第 7 个 Separator
    CHECK(items[6].kind == StyleItemKind::Separator);
    // 后 3 个 FontSize
    for (int i = 7; i < 10; i++) {
        CHECK(items[i].kind == StyleItemKind::FontSize);
        CHECK(items[i].value == (i - 7));
    }
}

TEST_CASE("T-SB-06 BuildStyleBar —— Mosaic：3 档粗细 | 分隔 | 涂抹/框选，无颜色" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;
    auto items = BuildStyleBar(Tool::Mosaic, s);

    // 3 粗细 + 1 分隔 + 2 mosaicMode = 6
    CHECK(items.size() == 6);

    // 前 3 个 Thickness
    for (int i = 0; i < 3; i++) {
        CHECK(items[i].kind == StyleItemKind::Thickness);
        CHECK(items[i].value == i);
    }
    // 第 4 个 Separator
    CHECK(items[3].kind == StyleItemKind::Separator);
    // 后 2 个 MosaicMode
    CHECK(items[4].kind == StyleItemKind::MosaicMode);
    CHECK(items[4].value == 0);  // Brush
    CHECK(items[5].kind == StyleItemKind::MosaicMode);
    CHECK(items[5].value == 1);  // Box

    // 确认没有 Color 项
    for (const auto& item : items) {
        CHECK(item.kind != StyleItemKind::Color);
    }
}

TEST_CASE("T-SB-07 BuildStyleBar —— None 返回空" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    StyleState s;
    auto items = BuildStyleBar(Tool::None, s);
    CHECK(items.empty());
}

TEST_CASE("T-SB-08 BuildStyleBar —— Color 项 checked 标记当前颜色" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    for (int colorIdx = 0; colorIdx < 6; colorIdx++) {
        StyleState s;
        s.color = kPalette[colorIdx];
        auto items = BuildStyleBar(Tool::Rect, s);

        for (int i = 0; i < 6; i++) {
            if (i == colorIdx) {
                CHECK(items[i].checked == true);
            } else {
                CHECK(items[i].checked == false);
            }
        }
    }
}

TEST_CASE("T-SB-09 BuildStyleBar —— Thickness 项 checked 标记当前档位" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    for (int thick = 0; thick < 3; thick++) {
        StyleState s;
        s.thickness = thick;
        auto items = BuildStyleBar(Tool::Rect, s);

        // Thickness 从下标 7 开始
        for (int i = 0; i < 3; i++) {
            if (i == thick) {
                CHECK(items[7 + i].checked == true);
            } else {
                CHECK(items[7 + i].checked == false);
            }
        }
    }
}

TEST_CASE("T-SB-10 BuildStyleBar —— FontSize 项 checked 标记当前档位" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    for (int fs = 0; fs < 3; fs++) {
        StyleState s;
        s.fontSize = fs;
        auto items = BuildStyleBar(Tool::Text, s);

        for (int i = 0; i < 3; i++) {
            if (i == fs) {
                CHECK(items[7 + i].checked == true);
            } else {
                CHECK(items[7 + i].checked == false);
            }
        }
    }
}

TEST_CASE("T-SB-11 BuildStyleBar —— MosaicMode 项 checked" * doctest::test_suite("StyleBar::BuildStyleBar"))
{
    {
        StyleState s;
        s.mosaic = MosaicMode::Brush;
        auto items = BuildStyleBar(Tool::Mosaic, s);
        CHECK(items[4].checked == true);   // Brush
        CHECK(items[5].checked == false);  // Box
    }
    {
        StyleState s;
        s.mosaic = MosaicMode::Box;
        auto items = BuildStyleBar(Tool::Mosaic, s);
        CHECK(items[4].checked == false);
        CHECK(items[5].checked == true);
    }
}

// ============ ScaleStyleMetrics ============

TEST_CASE("T-SB-12 ScaleStyleMetrics —— dpi=96 原值不变" * doctest::test_suite("StyleBar::Metrics"))
{
    auto m = ScaleStyleMetrics(96);
    StyleBarMetrics def;  // 默认是 DIP 值
    CHECK(m.swatch == def.swatch);
    CHECK(m.sizeBtn == def.sizeBtn);
    CHECK(m.textBtnW == def.textBtnW);
    CHECK(m.sepWidth == def.sepWidth);
    CHECK(m.padding == def.padding);
    CHECK(m.gap == def.gap);
    CHECK(m.height == def.height);
}

TEST_CASE("T-SB-13 ScaleStyleMetrics —— dpi=144（150%）" * doctest::test_suite("StyleBar::Metrics"))
{
    auto m = ScaleStyleMetrics(144);
    // 144/96 = 1.5，四舍五入
    CHECK(m.swatch == 30);     // 20 * 1.5 = 30
    CHECK(m.sizeBtn == 39);    // 26 * 1.5 = 39
    CHECK(m.textBtnW == 60);   // 40 * 1.5 = 60
    CHECK(m.sepWidth == 14);   // 9 * 1.5 = 13.5 → 14
    CHECK(m.padding == 9);     // 6 * 1.5 = 9
    CHECK(m.gap == 9);         // 6 * 1.5 = 9
    CHECK(m.height == 51);     // 34 * 1.5 = 51
}

TEST_CASE("T-SB-14 ScaleStyleMetrics —— dpi=192（200%）" * doctest::test_suite("StyleBar::Metrics"))
{
    auto m = ScaleStyleMetrics(192);
    // 192/96 = 2.0
    CHECK(m.swatch == 40);
    CHECK(m.sizeBtn == 52);
    CHECK(m.textBtnW == 80);
    CHECK(m.sepWidth == 18);
    CHECK(m.padding == 12);
    CHECK(m.gap == 12);
    CHECK(m.height == 68);
}

// ============ StyleBarSize ============

TEST_CASE("T-SB-15 StyleBarSize —— None 空列表返回 0×0" * doctest::test_suite("StyleBar::Size"))
{
    // 接口文档：空列表返回 {0, 0}
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::None, StyleState{});
    Size sz = StyleBarSize(items, m);
    CHECK(sz.w == 0);
    CHECK(sz.h == 0);
}

TEST_CASE("T-SB-16 StyleBarSize —— Rect（6 色 + 分隔 + 3 粗细）" * doctest::test_suite("StyleBar::Size"))
{
    StyleBarMetrics m;  // 96 DPI 原值
    auto items = BuildStyleBar(Tool::Rect, StyleState{});
    Size sz = StyleBarSize(items, m);

    // 宽 = 2*padding + 6*swatch + 1*sepWidth + 3*sizeBtn + gap*(10-1)
    //    = 2*6 + 6*20 + 9 + 3*26 + 9*6
    //    = 12 + 120 + 9 + 78 + 54 = 273
    int expected_w = 2 * m.padding + 6 * m.swatch + m.sepWidth + 3 * m.sizeBtn + m.gap * 9;
    CHECK(sz.w == expected_w);
    CHECK(sz.h == m.height);
}

TEST_CASE("T-SB-17 StyleBarSize —— Text（6 色 + 分隔 + 3 字号）" * doctest::test_suite("StyleBar::Size"))
{
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::Text, StyleState{});
    Size sz = StyleBarSize(items, m);

    // Color 用 swatch, FontSize 用 textBtnW
    int expected_w = 2 * m.padding + 6 * m.swatch + m.sepWidth + 3 * m.textBtnW + m.gap * 9;
    CHECK(sz.w == expected_w);
    CHECK(sz.h == m.height);
}

TEST_CASE("T-SB-18 StyleBarSize —— Mosaic（3 粗细 + 分隔 + 2 mosaicMode）" * doctest::test_suite("StyleBar::Size"))
{
    // Thickness 用 sizeBtn, MosaicMode 用 textBtnW（ItemWidth 实现）
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::Mosaic, StyleState{});
    Size sz = StyleBarSize(items, m);

    int expected_w = 2 * m.padding + 3 * m.sizeBtn + m.sepWidth + 2 * m.textBtnW + m.gap * 5;
    CHECK(sz.w == expected_w);
    CHECK(sz.h == m.height);
}

// ============ PlaceStyleBar ============

TEST_CASE("T-SB-19 PlaceStyleBar —— 工具栏在下方外侧 → 属性栏贴工具栏下方" * doctest::test_suite("StyleBar::Place"))
{
    Rect toolbar{100, 300, 200, 40};  // 在 work 下方区域
    Size bar{273, 34};
    Rect work{0, 0, 800, 600};

    Rect placed = PlaceStyleBar(toolbar, ToolbarPlace::BelowOutside, bar, work, 6);
    CHECK(placed.y == toolbar.Bottom() + 6);       // 工具栏下方 gap
    CHECK(placed.w == bar.w);
    CHECK(placed.h == bar.h);
    CHECK(placed.x >= work.x);
    CHECK(placed.Right() <= work.Right());
}

TEST_CASE("T-SB-20 PlaceStyleBar —— 工具栏在上方外侧 → 属性栏贴工具栏上方" * doctest::test_suite("StyleBar::Place"))
{
    Rect toolbar{100, 50, 200, 40};  // 靠近 work 顶部
    Size bar{273, 34};
    Rect work{0, 0, 800, 600};

    Rect placed = PlaceStyleBar(toolbar, ToolbarPlace::AboveOutside, bar, work, 6);
    CHECK(placed.Bottom() == toolbar.y - 6);  // 工具栏上方 gap
}

TEST_CASE("T-SB-21 PlaceStyleBar —— 工具栏在内部 → 属性栏贴工具栏上方" * doctest::test_suite("StyleBar::Place"))
{
    Rect toolbar{100, 400, 200, 40};
    Size bar{273, 34};
    Rect work{0, 0, 800, 600};

    Rect placed = PlaceStyleBar(toolbar, ToolbarPlace::InsideBottom, bar, work, 6);
    CHECK(placed.Bottom() == toolbar.y - 6);
}

TEST_CASE("T-SB-22 PlaceStyleBar —— 放不下时翻转到另一侧" * doctest::test_suite("StyleBar::Place"))
{
    // 工具栏在 work 底部附近，下方放不下 → 翻到上方
    Rect toolbar{300, 560, 200, 40};
    Size bar{273, 34};
    Rect work{0, 0, 800, 600};

    Rect placed = PlaceStyleBar(toolbar, ToolbarPlace::BelowOutside, bar, work, 6);
    // 应该翻到工具栏上方
    CHECK(placed.Bottom() == toolbar.y - 6);
}

TEST_CASE("T-SB-23 PlaceStyleBar —— 水平钳制在 work 内（bar 能放入）" * doctest::test_suite("StyleBar::Place"))
{
    // 工具栏 x 靠左，但 bar 宽度适中 → 不应超出 work 右边
    Rect toolbar{0, 560, 200, 40};
    Size bar{200, 34};  // 能放入
    Rect work{0, 0, 500, 600};

    Rect placed = PlaceStyleBar(toolbar, ToolbarPlace::BelowOutside, bar, work, 6);
    CHECK(placed.x >= work.x);
    CHECK(placed.Right() <= work.Right());
}

TEST_CASE("T-SB-24 PlaceStyleBar —— bar 宽度超过 work 宽度时 Right() 越界" * doctest::test_suite("StyleBar::Place"))
{
    // 极限情况：bar.w > work.w，水平钳制无法完全生效
    // 期望：至少 x 被钳制到 work.x（bar 左边与 work 左边对齐）
    Rect toolbar{0, 560, 200, 40};
    Size bar{700, 34};
    Rect work{0, 0, 500, 600};

    Rect placed = PlaceStyleBar(toolbar, ToolbarPlace::BelowOutside, bar, work, 6);
    CHECK(placed.x >= work.x);
    // 注意：bar 太宽时 Right() 必然超出 work.Right()，这是已知边界限制（D-1）
    INFO("bar.w > work.w 时无法完全钳制 Right()，这是设计限制");
}

// ============ StyleBarHitTest ============

TEST_CASE("T-SB-25 StyleBarHitTest —— 点击 Color 项中心命中" * doctest::test_suite("StyleBar::HitTest"))
{
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::Rect, StyleState{});
    Size barSize = StyleBarSize(items, m);
    Rect barRect{100, 100, barSize.w, barSize.h};

    // 第 0 个 Color 的中心
    int cx = barRect.x + m.padding + m.swatch / 2;
    int cy = barRect.y + m.height / 2;
    int hit = StyleBarHitTest(barRect, items, m, Point{cx, cy});
    CHECK(hit == 0);

    // 第 2 个 Color
    cx = barRect.x + m.padding + 2 * (m.swatch + m.gap) + m.swatch / 2;
    hit = StyleBarHitTest(barRect, items, m, Point{cx, cy});
    CHECK(hit == 2);
}

TEST_CASE("T-SB-26 StyleBarHitTest —— 点击 Separator 返回 -1" * doctest::test_suite("StyleBar::HitTest"))
{
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::Rect, StyleState{});
    Size barSize = StyleBarSize(items, m);
    Rect barRect{100, 100, barSize.w, barSize.h};

    // Separator 在第 6 项
    int sep_x = barRect.x + m.padding + 6 * (m.swatch + m.gap);
    int sep_center_x = sep_x + m.sepWidth / 2;
    int cy = barRect.y + m.height / 2;
    int hit = StyleBarHitTest(barRect, items, m, Point{sep_center_x, cy});
    CHECK(hit == -1);
}

TEST_CASE("T-SB-27 StyleBarHitTest —— 点击 bar 外部返回 -1" * doctest::test_suite("StyleBar::HitTest"))
{
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::Rect, StyleState{});
    Size barSize = StyleBarSize(items, m);
    Rect barRect{100, 100, barSize.w, barSize.h};

    int hit = StyleBarHitTest(barRect, items, m, Point{0, 0});
    CHECK(hit == -1);

    hit = StyleBarHitTest(barRect, items, m, Point{barRect.Right() + 10, barRect.y});
    CHECK(hit == -1);
}

TEST_CASE("T-SB-28 StyleBarHitTest —— Thickness 项命中" * doctest::test_suite("StyleBar::HitTest"))
{
    StyleBarMetrics m;
    auto items = BuildStyleBar(Tool::Rect, StyleState{});
    Size barSize = StyleBarSize(items, m);
    Rect barRect{100, 100, barSize.w, barSize.h};

    // Thickness 从下标 7 开始
    // 前面：padding + 6*swatch + 6*gap + sepWidth + gap
    int thick_start_x = barRect.x + m.padding + 6 * (m.swatch + m.gap) + m.sepWidth + m.gap;
    int cx = thick_start_x + m.sizeBtn / 2;
    int cy = barRect.y + m.height / 2;
    int hit = StyleBarHitTest(barRect, items, m, Point{cx, cy});
    CHECK(hit == 7);
}

// ============ ApplyStyleItem ============

TEST_CASE("T-SB-29 ApplyStyleItem —— Color 项更新颜色" * doctest::test_suite("StyleBar::Apply"))
{
    StyleState s;
    s.color = kPalette[0];  // 红

    StyleItem color_item;
    color_item.kind = StyleItemKind::Color;
    color_item.value = 3;  // 蓝

    StyleState result = ApplyStyleItem(s, color_item);
    CHECK(result.color == kPalette[3]);  // 蓝
    CHECK(result.thickness == s.thickness);
    CHECK(result.fontSize == s.fontSize);
    CHECK(result.mosaic == s.mosaic);
}

TEST_CASE("T-SB-30 ApplyStyleItem —— Thickness 项更新粗细" * doctest::test_suite("StyleBar::Apply"))
{
    StyleState s;
    s.thickness = 0;

    StyleItem item;
    item.kind = StyleItemKind::Thickness;
    item.value = 2;

    StyleState result = ApplyStyleItem(s, item);
    CHECK(result.thickness == 2);
    CHECK(result.color == s.color);
}

TEST_CASE("T-SB-31 ApplyStyleItem —— FontSize 项更新字号" * doctest::test_suite("StyleBar::Apply"))
{
    StyleState s;
    s.fontSize = 0;

    StyleItem item;
    item.kind = StyleItemKind::FontSize;
    item.value = 2;

    StyleState result = ApplyStyleItem(s, item);
    CHECK(result.fontSize == 2);
    CHECK(result.color == s.color);
}

TEST_CASE("T-SB-32 ApplyStyleItem —— MosaicMode 项更新模式" * doctest::test_suite("StyleBar::Apply"))
{
    StyleState s;
    s.mosaic = MosaicMode::Brush;

    StyleItem item;
    item.kind = StyleItemKind::MosaicMode;
    item.value = 1;  // Box

    StyleState result = ApplyStyleItem(s, item);
    CHECK(result.mosaic == MosaicMode::Box);
    CHECK(result.color == s.color);
}

TEST_CASE("T-SB-33 ApplyStyleItem —— Separator 不改变" * doctest::test_suite("StyleBar::Apply"))
{
    StyleState s;
    StyleItem item;
    item.kind = StyleItemKind::Separator;
    item.value = 0;

    StyleState result = ApplyStyleItem(s, item);
    CHECK(result.color == s.color);
    CHECK(result.thickness == s.thickness);
    CHECK(result.fontSize == s.fontSize);
    CHECK(result.mosaic == s.mosaic);
}

TEST_CASE("T-SB-34 ApplyStyleItem —— 连续应用多个项" * doctest::test_suite("StyleBar::Apply"))
{
    StyleState s;  // 默认

    StyleItem color_item;
    color_item.kind = StyleItemKind::Color;
    color_item.value = 2;  // 绿

    StyleItem thick_item;
    thick_item.kind = StyleItemKind::Thickness;
    thick_item.value = 0;  // 细

    StyleState r1 = ApplyStyleItem(s, color_item);
    CHECK(r1.color == kPalette[2]);
    StyleState r2 = ApplyStyleItem(r1, thick_item);
    CHECK(r2.color == kPalette[2]);
    CHECK(r2.thickness == 0);
}
