#include "ui/OverlayLayout.h"

namespace snaplite::ui {
namespace {

int ClampInt(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

} // namespace

capture::Point SizeLabelPos(capture::Rect sel, capture::Size label, capture::Rect monitor, int gap)
{
    capture::Point pos{sel.x, sel.y - label.h - gap};
    if (pos.y < monitor.y)
    {
        // 上方放不下：放到选区内左上角
        pos.x = sel.x + 4;
        pos.y = sel.y + 4;
    }

    // 水平方向钳制在 monitor 内（标签比显示器还宽时贴左边）
    const int maxX = monitor.Right() - label.w;
    pos.x = ClampInt(pos.x, monitor.x, maxX > monitor.x ? maxX : monitor.x);
    return pos;
}

std::wstring SizeLabelText(capture::Rect sel)
{
    return std::to_wstring(sel.w) + L" \u00D7 " +std::to_wstring(sel.h);
}

} // namespace snaplite::ui
