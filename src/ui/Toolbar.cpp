#include "ui/Toolbar.h"

#include <cmath>

namespace snaplite::ui {
namespace {

// 按 DPI 缩放并四舍五入；96 时乘数为 1，结果即原值
int Scale(int value, unsigned dpi)
{
    return static_cast<int>(std::lround(static_cast<double>(value) * dpi / 96.0));
}

// 第 index 项的宽度（按钮或分隔线）
int ItemWidth(const ToolItem& item, const ToolbarMetrics& m)
{
    return item.separator ? m.sepWidth : m.button;
}

} // namespace

std::vector<ToolItem> DefaultToolbar()
{
    // 提示文字取自 demo 各按钮的 title；没有快捷键的按钮不写快捷键
    return {
        {ToolId::Rect,    false, true,  false, L"矩形"},
        {ToolId::Ellipse, false, true,  false, L"椭圆"},
        {ToolId::Arrow,   false, true,  false, L"箭头"},
        {ToolId::Pen,     false, true,  false, L"画笔"},
        {ToolId::Text,    false, true,  false, L"文字"},
        {ToolId::Mosaic,  false, true,  false, L"马赛克"},
        {ToolId::Sep1,    true,  true,  false, L""},
        {ToolId::Undo,    false, false, false, L"撤销 (Ctrl+Z)"},
        {ToolId::Sep2,    true,  true,  false, L""},
        {ToolId::Ocr,     false, true,  false, L"识别文字"},
        {ToolId::Qr,      false, true,  false, L"二维码识别"},
        {ToolId::Sep3,    true,  true,  false, L""},
        {ToolId::Save,    false, true,  false, L"保存 (Ctrl+S)"},
        {ToolId::Cancel,  false, true,  false, L"取消 (ESC)"},
        {ToolId::Copy,    false, true,  false, L"复制到剪贴板 (Enter / Ctrl+C / 双击选区)"},
    };
}

std::vector<ToolItem> RecordToolbar()
{
    return {
        {ToolId::Record, false, true, false, L"开始录制 (Enter / 双击选区)"},
        {ToolId::Cancel, false, true, false, L"取消 (ESC)"},
    };
}

ToolbarMetrics ScaleMetrics(unsigned dpi)
{
    ToolbarMetrics m;
    m.button = Scale(m.button, dpi);
    m.sepWidth = Scale(m.sepWidth, dpi);
    m.padding = Scale(m.padding, dpi);
    m.gap = Scale(m.gap, dpi);
    return m;
}

capture::Size ToolbarSize(const std::vector<ToolItem>& items, const ToolbarMetrics& m)
{
    // 像素坐标下每项占 ItemWidth + gap；共 n 项时最后一项右侧的 gap 不计入
    int width = 2 * m.padding;
    for (const ToolItem& item : items)
        width += ItemWidth(item, m) + m.gap;
    if (!items.empty())
        width -= m.gap;
    return capture::Size{width, 2 * m.padding + m.button};
}

ToolbarLayout PlaceToolbar(capture::Rect sel, capture::Size bar, capture::Rect work, int gap)
{
    const int w = bar.w;
    const int h = bar.h;

    // 1) 首选选区下方外侧，右对齐
    int x = sel.Right() - w;
    int y = sel.Bottom() + gap;
    ToolbarPlace place = ToolbarPlace::BelowOutside;

    // 2) 底部超出工作区 → 上方外侧
    if (y + h > work.Bottom())
    {
        y = sel.y - h - gap;
        place = ToolbarPlace::AboveOutside;
    }
    // 3) 上方也超出 → 选区内侧右下
    if (y < work.y)
    {
        y = sel.Bottom() - h - gap;
        place = ToolbarPlace::InsideBottom;
    }

    // 水平方向钳制在工作区内；工具栏比工作区还宽时贴工作区左边
    const int maxX = work.Right() - w;
    if (x > maxX)
        x = maxX;
    if (x < work.x)
        x = work.x;

    return ToolbarLayout{capture::Rect{x, y, w, h}, place};
}

int ToolbarHitTest(const ToolbarLayout& layout, const std::vector<ToolItem>& items,
                   const ToolbarMetrics& m, capture::Point p)
{
    // 第 index 个按钮的矩形（相对 layout.rect 的横向偏移）
    int offset = m.padding;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int width = ItemWidth(items[i], m);
        if (!items[i].separator)
        {
            const capture::Rect box{layout.rect.x + offset, layout.rect.y + m.padding, m.button, m.button};
            if (box.Contains(p))
                return static_cast<int>(i);
        }
        offset += width + m.gap;
    }
    return -1;   // 分隔线、内边距、工具栏外
}

} // namespace snaplite::ui
