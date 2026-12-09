// 阶段 3b 编码 Agent 自己的冒烟用例（B1 StyleBar、B2 样式记忆）
// 完整覆盖由测试 Agent（test_trae/）负责，这里只做最基本的回归保护。

#include <doctest/doctest.h>

#include <vector>

#include "annotate/Style.h"
#include "settings/Settings.h"
#include "ui/StyleBar.h"

using namespace snaplite;
using namespace snaplite::ui;

// ============ B1 StyleBar ============

TEST_CASE("StyleBar: 五种工具的项目顺序与数量")
{
    annotate::StyleState s;

    const auto rect = BuildStyleBar(annotate::Tool::Rect, s);
    CHECK(rect.size() == 10);
    CHECK(rect[0].kind == StyleItemKind::Color);
    CHECK(rect[5].kind == StyleItemKind::Color);
    CHECK(rect[6].kind == StyleItemKind::Separator);
    CHECK(rect[7].kind == StyleItemKind::Thickness);
    CHECK(rect[9].kind == StyleItemKind::Thickness);

    const auto text = BuildStyleBar(annotate::Tool::Text, s);
    CHECK(text.size() == 10);
    CHECK(text[7].kind == StyleItemKind::FontSize);
    CHECK(text[9].kind == StyleItemKind::FontSize);

    const auto mosaic = BuildStyleBar(annotate::Tool::Mosaic, s);
    CHECK(mosaic.size() == 6);
    CHECK(mosaic[0].kind == StyleItemKind::Thickness);
    CHECK(mosaic[2].kind == StyleItemKind::Thickness);
    CHECK(mosaic[3].kind == StyleItemKind::Separator);
    CHECK(mosaic[4].kind == StyleItemKind::MosaicMode);
    CHECK(mosaic[5].kind == StyleItemKind::MosaicMode);

    CHECK(BuildStyleBar(annotate::Tool::None, s).empty());
}

TEST_CASE("StyleBar: checked 与样式一致")
{
    annotate::StyleState s;
    s.color = 0x1E88E5;      // 蓝色，下标 3
    s.thickness = 2;
    s.fontSize = 0;
    s.mosaic = annotate::MosaicMode::Box;

    const auto rect = BuildStyleBar(annotate::Tool::Rect, s);
    for (int i = 0; i < 6; ++i)
        CHECK(rect[static_cast<size_t>(i)].checked == (i == 3));
    CHECK(rect[7].checked == false);
    CHECK(rect[9].checked == true);

    const auto text = BuildStyleBar(annotate::Tool::Text, s);
    CHECK(text[7].checked == true);
    CHECK(text[8].checked == false);

    const auto mosaic = BuildStyleBar(annotate::Tool::Mosaic, s);
    CHECK(mosaic[0].checked == false);
    CHECK(mosaic[2].checked == true);
    CHECK(mosaic[4].checked == false);
    CHECK(mosaic[5].checked == true);
}

TEST_CASE("StyleBar: ScaleStyleMetrics 各 DPI")
{
    const StyleBarMetrics m96 = ScaleStyleMetrics(96);
    CHECK(m96.swatch == 20);
    CHECK(m96.sizeBtn == 26);
    CHECK(m96.textBtnW == 40);
    CHECK(m96.sepWidth == 9);
    CHECK(m96.padding == 6);
    CHECK(m96.gap == 6);
    CHECK(m96.height == 34);

    const StyleBarMetrics m144 = ScaleStyleMetrics(144);
    CHECK(m144.swatch == 30);
    CHECK(m144.sizeBtn == 39);
    CHECK(m144.height == 51);

    const StyleBarMetrics m192 = ScaleStyleMetrics(192);
    CHECK(m192.swatch == 40);
    CHECK(m192.sizeBtn == 52);

    CHECK(ScaleStyleMetrics(0).swatch == 20);   // dpi 0 按 96
}

TEST_CASE("StyleBar: StyleBarSize 与空列表")
{
    const StyleBarMetrics m;
    annotate::StyleState s;
    const auto items = BuildStyleBar(annotate::Tool::Rect, s);
    // 宽 = 2*6 + 6*20 + 9 + 3*26 + 9*6 = 273（10 项，9 个间距）
    const capture::Size size = StyleBarSize(items, m);
    CHECK(size.w == 273);
    CHECK(size.h == 34);

    CHECK(StyleBarSize({}, m).w == 0);
    CHECK(StyleBarSize({}, m).h == 0);
}

TEST_CASE("StyleBar: PlaceStyleBar 下方 / 上方 / 翻面 / 钳制")
{
    const capture::Rect work{0, 0, 1000, 800};
    const capture::Size bar{273, 34};
    const capture::Rect toolbar{600, 500, 300, 40};

    // 工具栏在选区下方 → 属性栏贴其下
    capture::Rect r = PlaceStyleBar(toolbar, ToolbarPlace::BelowOutside, bar, work, 6);
    CHECK(r.y == 546);
    CHECK(r.x == 600);

    // 工具栏在上方 → 属性栏贴其上
    r = PlaceStyleBar(toolbar, ToolbarPlace::AboveOutside, bar, work, 6);
    CHECK(r.y == 460);

    // 下方放不下 → 翻到上方
    const capture::Rect low{600, 760, 300, 40};
    r = PlaceStyleBar(low, ToolbarPlace::BelowOutside, bar, work, 6);
    CHECK(r.y == 720);

    // 上方放不下 → 翻到下方
    const capture::Rect top{600, 10, 300, 40};
    r = PlaceStyleBar(top, ToolbarPlace::AboveOutside, bar, work, 6);
    CHECK(r.y == 56);

    // 水平钳制在 work 内
    const capture::Rect right{950, 300, 100, 40};
    r = PlaceStyleBar(right, ToolbarPlace::BelowOutside, bar, work, 6);
    CHECK(r.x == 727);
    CHECK(r.Right() == 1000);
}

TEST_CASE("StyleBar: StyleBarHitTest 每项中心 / 分隔 / 外部")
{
    const StyleBarMetrics m;
    annotate::StyleState s;
    const auto items = BuildStyleBar(annotate::Tool::Rect, s);
    const capture::Rect bar{100, 100, 273, 34};
    const auto rects = StyleItemRects(bar, items, m);
    REQUIRE(rects.size() == items.size());

    for (size_t i = 0; i < items.size(); ++i)
    {
        const capture::Point center{rects[i].x + rects[i].w / 2, rects[i].y + rects[i].h / 2};
        if (items[i].kind == StyleItemKind::Separator)
            CHECK(StyleBarHitTest(bar, items, m, center) == -1);
        else
            CHECK(StyleBarHitTest(bar, items, m, center) == static_cast<int>(i));
    }

    CHECK(StyleBarHitTest(bar, items, m, capture::Point{99, 110}) == -1);
    CHECK(StyleBarHitTest(bar, items, m, capture::Point{101, 101}) == -1);  // 左内边距
    CHECK(StyleBarHitTest(bar, items, m, capture::Point{107, 101}) == 0);   // 第一个色块内
}

TEST_CASE("StyleBar: ApplyStyleItem 四种项")
{
    annotate::StyleState s;
    s.color = 0xE53935;
    s.thickness = 1;
    s.fontSize = 1;
    s.mosaic = annotate::MosaicMode::Brush;

    StyleItem color;
    color.kind = StyleItemKind::Color;
    color.value = 4;
    CHECK(ApplyStyleItem(s, color).color == 0x212121u);

    StyleItem thickness;
    thickness.kind = StyleItemKind::Thickness;
    thickness.value = 2;
    CHECK(ApplyStyleItem(s, thickness).thickness == 2);

    StyleItem font;
    font.kind = StyleItemKind::FontSize;
    font.value = 0;
    CHECK(ApplyStyleItem(s, font).fontSize == 0);

    StyleItem mosaic;
    mosaic.kind = StyleItemKind::MosaicMode;
    mosaic.value = 1;
    CHECK(ApplyStyleItem(s, mosaic).mosaic == annotate::MosaicMode::Box);

    StyleItem sep;
    sep.kind = StyleItemKind::Separator;
    const annotate::StyleState unchanged = ApplyStyleItem(s, sep);
    CHECK(unchanged.color == s.color);
    CHECK(unchanged.thickness == s.thickness);
    CHECK(unchanged.fontSize == s.fontSize);
    CHECK(unchanged.mosaic == s.mosaic);
}

// ============ B2 样式记忆 ============

TEST_CASE("Style: FromSettings / ToSettings 往返")
{
    settings::Settings s;
    s.annotateColor = 0x1E88E5;
    s.annotateThickness = 2;
    s.annotateFontSize = 0;
    s.mosaicMode = L"box";

    const annotate::StyleState style = annotate::FromSettings(s);
    CHECK(style.color == 0x1E88E5u);
    CHECK(style.thickness == 2);
    CHECK(style.fontSize == 0);
    CHECK(style.mosaic == annotate::MosaicMode::Box);

    settings::Settings out;
    annotate::ToSettings(style, out);
    CHECK(out.annotateColor == 0x1E88E5u);
    CHECK(out.annotateThickness == 2);
    CHECK(out.annotateFontSize == 0);
    CHECK(out.mosaicMode == L"box");

    out.mosaicMode = L"";
    annotate::ToSettings(style, out);
    CHECK(out.mosaicMode == L"box");   // Brush/Box 只会写这两个值

    const annotate::StyleState brush = annotate::FromSettings(settings::Settings{});
    CHECK(brush.mosaic == annotate::MosaicMode::Brush);
    settings::Settings unknown;
    unknown.mosaicMode = L"unknown";
    CHECK(annotate::FromSettings(unknown).mosaic == annotate::MosaicMode::Brush);
}

TEST_CASE("Style: FromSettings 非法值经 Sanitize 回退")
{
    settings::Settings s;
    s.annotateColor = 0x123456;   // 不在调色板
    s.annotateThickness = 9;
    s.annotateFontSize = -3;
    const annotate::StyleState style = annotate::FromSettings(s);
    CHECK(style.color == 0xE53935u);
    CHECK(style.thickness == 1);
    CHECK(style.fontSize == 1);
}
