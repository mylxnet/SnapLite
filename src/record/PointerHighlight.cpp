// v1.0.7 指针高亮：在录制帧的 BGRA32 缓冲区上叠加半透明圆环
#include "record/PointerHighlight.h"

#include <algorithm>

namespace snaplite::record {

void DrawPointerRing(uint8_t* bgra, int w, int h, int stride, int cx, int cy, int radius, float alpha)
{
    if (!bgra || w <= 0 || h <= 0 || stride <= 0 || radius <= 0 || alpha <= 0.0f)
        return;
    // 只遍历裁剪后的 [x0,x1]×[y0,y1] 范围，确保不访问缓冲区之外的像素
    const int x0 = std::max(0, cx - radius);
    const int x1 = std::min(w - 1, cx + radius);
    const int y0 = std::max(0, cy - radius);
    const int y1 = std::min(h - 1, cy + radius);
    if (x0 > x1 || y0 > y1)
        return;
    const int rOuter2 = radius * radius;
    const int rInner2 = (radius > 3) ? (radius - 3) * (radius - 3) : 0;   // 环宽约 3px
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    for (int y = y0; y <= y1; ++y)
    {
        for (int x = x0; x <= x1; ++x)
        {
            const int dx = x - cx, dy = y - cy;
            const int d2 = dx * dx + dy * dy;
            if (d2 > rOuter2 || d2 < rInner2)
                continue;
            uint8_t* px = bgra + static_cast<size_t>(y) * static_cast<size_t>(stride) +
                          static_cast<size_t>(x) * 4;
            px[0] = static_cast<uint8_t>(px[0] * (1 - a) + 0xE3 * a);
            px[1] = static_cast<uint8_t>(px[1] * (1 - a) + 0x3F * a);
            px[2] = static_cast<uint8_t>(px[2] * (1 - a) + 0x4B * a);
        }
    }
}

} // namespace snaplite::record
