#include "ui/StyleBar.h"

#include <algorithm>

namespace snaplite::ui {
namespace {

int ItemWidth(const StyleItem& item, const StyleBarMetrics& m)
{
    switch (item.kind)
    {
    case StyleItemKind::Color:      return m.swatch;
    case StyleItemKind::Thickness:  return m.sizeBtn;
    case StyleItemKind::FontSize:   return m.textBtnW;
    case StyleItemKind::MosaicMode: return m.textBtnW;
    case StyleItemKind::Separator:  return m.sepWidth;
    }
    return 0;
}

StyleItem MakeColor(uint32_t color, const annotate::StyleState& s)
{
    StyleItem item;
    item.kind = StyleItemKind::Color;
    item.value = 0;
    for (int i = 0; i < 6; ++i)
    {
        if (annotate::kPalette[i] == color)
        {
            item.value = i;
            break;
        }
    }
    item.checked = annotate::kPalette[item.value] == s.color;
    return item;
}

StyleItem MakeSeparator()
{
    StyleItem item;
    item.kind = StyleItemKind::Separator;
    return item;
}

StyleItem MakeThickness(int value, bool checked)
{
    StyleItem item;
    item.kind = StyleItemKind::Thickness;
    item.value = value;
    item.checked = checked;
    return item;
}

StyleItem MakeFontSize(int value, bool checked)
{
    StyleItem item;
    item.kind = StyleItemKind::FontSize;
    item.value = value;
    item.checked = checked;
    return item;
}

StyleItem MakeMosaicMode(int value, bool checked)
{
    StyleItem item;
    item.kind = StyleItemKind::MosaicMode;
    item.value = value;
    item.checked = checked;
    return item;
}

} // namespace

std::vector<StyleItem> BuildStyleBar(annotate::Tool tool, const annotate::StyleState& s)
{
    std::vector<StyleItem> items;
    if (tool == annotate::Tool::None)
        return items;

    // 马赛克没有颜色项
    if (tool != annotate::Tool::Mosaic)
    {
        for (uint32_t color : annotate::kPalette)
            items.push_back(MakeColor(color, s));
        items.push_back(MakeSeparator());
    }

    if (tool == annotate::Tool::Text)
    {
        for (int i = 0; i < 3; ++i)
            items.push_back(MakeFontSize(i, i == s.fontSize));
    }
    else
    {
        // 文字以外的工具（含马赛克）都用粗细档；马赛克的粗细即格大小
        for (int i = 0; i < 3; ++i)
            items.push_back(MakeThickness(i, i == s.thickness));
    }

    if (tool == annotate::Tool::Mosaic)
    {
        items.push_back(MakeSeparator());
        items.push_back(MakeMosaicMode(0, s.mosaic == annotate::MosaicMode::Brush));   // 涂抹
        items.push_back(MakeMosaicMode(1, s.mosaic == annotate::MosaicMode::Box));     // 框选
    }

    return items;
}

StyleBarMetrics ScaleStyleMetrics(unsigned dpi)
{
    StyleBarMetrics m;
    m.swatch = annotate::DipToPx(m.swatch, dpi);
    m.sizeBtn = annotate::DipToPx(m.sizeBtn, dpi);
    m.textBtnW = annotate::DipToPx(m.textBtnW, dpi);
    m.sepWidth = annotate::DipToPx(m.sepWidth, dpi);
    m.padding = annotate::DipToPx(m.padding, dpi);
    m.gap = annotate::DipToPx(m.gap, dpi);
    m.height = annotate::DipToPx(m.height, dpi);
    return m;
}

capture::Size StyleBarSize(const std::vector<StyleItem>& items, const StyleBarMetrics& m)
{
    if (items.empty())
        return capture::Size{0, 0};

    int width = m.padding * 2;
    for (size_t i = 0; i < items.size(); ++i)
    {
        width += ItemWidth(items[i], m);
        if (i + 1 < items.size())
            width += m.gap;
    }
    return capture::Size{width, m.height};
}

std::vector<capture::Rect> StyleItemRects(capture::Rect barRect, const std::vector<StyleItem>& items,
                                          const StyleBarMetrics& m)
{
    std::vector<capture::Rect> rects;
    rects.reserve(items.size());

    int x = barRect.x + m.padding;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int w = ItemWidth(items[i], m);
        rects.push_back(capture::Rect{x, barRect.y, w, barRect.h});
        x += w;
        if (i + 1 < items.size())
            x += m.gap;
    }
    return rects;
}

capture::Rect PlaceStyleBar(capture::Rect toolbar, ToolbarPlace place, capture::Size bar,
                            capture::Rect work, int gap)
{
    if (bar.w <= 0 || bar.h <= 0)
        return capture::Rect{toolbar.x, toolbar.y, 0, 0};

    // 水平与工具栏左对齐，并钳制在 work 内
    int x = toolbar.x;
    const int maxX = work.Right() - bar.w;
    if (x > maxX)
        x = maxX;
    if (x < work.x)
        x = work.x;

    // 首选位置：工具栏在下方 → 属性栏贴其下；在上方 / 内侧 → 贴其上
    int y = place == ToolbarPlace::BelowOutside ? toolbar.Bottom() + gap
                                                : toolbar.y - bar.h - gap;

    // 放不下就翻到另一侧
    if (y + bar.h > work.Bottom())
        y = toolbar.y - bar.h - gap;
    if (y < work.y)
        y = toolbar.Bottom() + gap;

    // 两侧都放不下时钳制在工作区内，至少保证完整可见
    const int maxY = work.Bottom() - bar.h;
    if (y > maxY)
        y = maxY;
    if (y < work.y)
        y = work.y;

    return capture::Rect{x, y, bar.w, bar.h};
}

int StyleBarHitTest(capture::Rect barRect, const std::vector<StyleItem>& items,
                    const StyleBarMetrics& m, capture::Point p)
{
    if (!barRect.Contains(p))
        return -1;

    const std::vector<capture::Rect> rects = StyleItemRects(barRect, items, m);
    for (size_t i = 0; i < rects.size(); ++i)
    {
        if (!rects[i].Contains(p))
            continue;
        if (items[i].kind == StyleItemKind::Separator)
            return -1;
        return static_cast<int>(i);
    }
    return -1;
}

annotate::StyleState ApplyStyleItem(annotate::StyleState s, const StyleItem& item)
{
    switch (item.kind)
    {
    case StyleItemKind::Color:
        if (item.value >= 0 && item.value < 6)
            s.color = annotate::kPalette[item.value];
        break;

    case StyleItemKind::Thickness:
        if (item.value >= 0 && item.value <= 2)
            s.thickness = item.value;
        break;

    case StyleItemKind::FontSize:
        if (item.value >= 0 && item.value <= 2)
            s.fontSize = item.value;
        break;

    case StyleItemKind::MosaicMode:
        if (item.value == 0)
            s.mosaic = annotate::MosaicMode::Brush;
        else if (item.value == 1)
            s.mosaic = annotate::MosaicMode::Box;
        break;

    case StyleItemKind::Separator:
    default:
        break;
    }
    return s;
}

} // namespace snaplite::ui
