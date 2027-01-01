#pragma once

// v1.0.3 区域录制 · 左上角录制控制条定位（纯逻辑，无 Windows 头，便于单测）

#include "capture/Geometry.h"

namespace snaplite::record {

// 录制控制条锚定选区左上角：
// 1) 首选选区上方外侧（与选区左对齐，垂直相距 gap）；
// 2) 上方放不下 → 放到选区内侧左上角（y = sel.y + gap）；
// 3) 水平方向钳制在工作区 [work.x, work.Right() - bar.w] 内。
// 参数与返回值均为屏幕绝对物理像素坐标。
inline capture::Rect PlaceBarTopLeft(const capture::Rect& selection, const capture::Size& bar,
                                     const capture::Rect& work, int gap)
{
    int x = selection.x;
    const int right = work.x + work.w;
    if (x + bar.w > right)
        x = right - bar.w;
    if (x < work.x)
        x = work.x;

    int y = selection.y - bar.h - gap;
    if (y < work.y)
        y = selection.y + gap;
    if (y + bar.h > work.y + work.h)
        y = work.y;
    return capture::Rect{x, y, bar.w, bar.h};
}

// 录制设置浮层定位（屏幕绝对物理像素坐标）：
// 1) 优先放在锚点（待录制控制条）下方：y = anchor.Bottom() + gap；
// 2) 下方超出工作区底部则转到锚点上方：y = anchor.y - popoverSize.h - gap；
// 3) 横坐标在 [work.x, work.Right() - popoverSize.w] 内夹取（浮层比工作区宽时贴左边）。
inline capture::Rect PlacePopoverNear(const capture::Rect& anchorScreenRect, const capture::Size& popoverSize,
                                      const capture::Rect& workAreaScreenRect, int gap = 8)
{
    const int right = workAreaScreenRect.x + workAreaScreenRect.w;
    const int minX = workAreaScreenRect.x;
    const int maxX = right - popoverSize.w;
    int x = anchorScreenRect.x;
    if (x > maxX)
        x = (maxX < minX) ? minX : maxX;
    if (x < minX)
        x = minX;

    int y = anchorScreenRect.y + anchorScreenRect.h + gap;
    if (y + popoverSize.h > workAreaScreenRect.y + workAreaScreenRect.h)
        y = anchorScreenRect.y - popoverSize.h - gap;
    return capture::Rect{x, y, popoverSize.w, popoverSize.h};
}

} // namespace snaplite::record
