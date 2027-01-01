#include "ui/OverlayLayout.h"

#include <algorithm>

namespace snaplite::ui {
namespace {

int ClampInt(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

long long OverlapArea(capture::Rect a, capture::Rect b)
{
    const int l = (std::max)(a.x, b.x);
    const int t = (std::max)(a.y, b.y);
    const int r = (std::min)(a.Right(), b.Right());
    const int bo = (std::min)(a.Bottom(), b.Bottom());
    if (r <= l || bo <= t)
        return 0;
    return static_cast<long long>(r - l) * static_cast<long long>(bo - t);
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

capture::Point DialogAvoidSelection(capture::Rect sel, capture::Size dialog, capture::Rect work, int gap)
{
    const int dw = dialog.w;
    const int dh = dialog.h;
    const int minX = work.x;
    const int minY = work.y;
    const int maxX = work.Right() - dw;
    const int maxY = work.Bottom() - dh;
    const auto clampX = [&](int x) { return maxX < minX ? minX : ClampInt(x, minX, maxX); };
    const auto clampY = [&](int y) { return maxY < minY ? minY : ClampInt(y, minY, maxY); };
    const auto fits = [&](capture::Rect r) {
        return r.x >= work.x && r.y >= work.y && r.x + r.w <= work.Right() && r.y + r.h <= work.Bottom();
    };

    // 1) 优先贴着选区右侧 / 左侧 / 下方 / 上方，且与选区零重叠
    const capture::Rect side[4] = {
        capture::Rect{sel.Right() + gap, clampY(sel.y), dw, dh},
        capture::Rect{sel.x - gap - dw, clampY(sel.y), dw, dh},
        capture::Rect{clampX(sel.x), sel.Bottom() + gap, dw, dh},
        capture::Rect{clampX(sel.x), sel.y - gap - dh, dw, dh},
    };
    for (const capture::Rect& r : side)
    {
        if (fits(r) && OverlapArea(r, sel) == 0)
            return capture::Point{r.x, r.y};
    }

    // 2) 四边都放不下：取工作区四角中与选区重叠面积最小的一角（右下 → 左下 → 右上 → 左上）
    const capture::Point corners[4] = {
        capture::Point{clampX(maxX), clampY(maxY)},
        capture::Point{minX, clampY(maxY)},
        capture::Point{clampX(maxX), minY},
        capture::Point{minX, minY},
    };
    capture::Point best = corners[0];
    long long bestArea = -1;
    for (const capture::Point& p : corners)
    {
        const long long area = OverlapArea(capture::Rect{p.x, p.y, dw, dh}, sel);
        if (bestArea < 0 || area < bestArea)
        {
            bestArea = area;
            best = p;
        }
    }
    return best;
}

} // namespace snaplite::ui
