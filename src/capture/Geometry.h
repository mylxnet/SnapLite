#pragma once

namespace snaplite::capture {

// 截图坐标系：物理像素，原点为虚拟屏左上角（即截图位图的像素坐标）

struct Point { int x = 0, y = 0; };
struct Size  { int w = 0, h = 0; };
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    int Right() const  { return x + w; }   // 不含
    int Bottom() const { return y + h; }   // 不含
    bool Empty() const { return w <= 0 || h <= 0; }
    bool Contains(Point p) const { return p.x >= x && p.x < Right() && p.y >= y && p.y < Bottom(); }
};

Rect Normalize(Point a, Point b);          // 两点 → 正宽高矩形（b 端不含：w = |b.x-a.x|）
Rect Clamp(Rect r, Rect bounds);           // 裁剪到 bounds 内；完全在外返回 Empty
Rect Intersect(Rect a, Rect b);            // 无交集返回 w=h=0

} // namespace snaplite::capture
