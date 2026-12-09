#include "capture/Geometry.h"

namespace snaplite::capture {

Rect Normalize(Point a, Point b)
{
    Rect r;
    r.x = a.x < b.x ? a.x : b.x;
    r.y = a.y < b.y ? a.y : b.y;
    r.w = a.x < b.x ? b.x - a.x : a.x - b.x;
    r.h = a.y < b.y ? b.y - a.y : a.y - b.y;
    return r;
}

Rect Intersect(Rect a, Rect b)
{
    Rect r;
    if (a.Empty() || b.Empty())
        return r;

    const int left = a.x > b.x ? a.x : b.x;
    const int top = a.y > b.y ? a.y : b.y;
    const int right = a.Right() < b.Right() ? a.Right() : b.Right();
    const int bottom = a.Bottom() < b.Bottom() ? a.Bottom() : b.Bottom();
    if (right <= left || bottom <= top)
        return r;

    r.x = left;
    r.y = top;
    r.w = right - left;
    r.h = bottom - top;
    return r;
}

Rect Clamp(Rect r, Rect bounds)
{
    return Intersect(r, bounds);
}

} // namespace snaplite::capture
