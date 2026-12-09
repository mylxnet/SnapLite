#include "annotate/Annotation.h"

#include <cmath>
#include <cwctype>

namespace snaplite::annotate {
namespace {

// Rect / Ellipse / Arrow 的两点距离与包围盒尺寸（物理像素）
float AbsF(float v)
{
    return v < 0.0f ? -v : v;
}

} // namespace

bool IsMeaningful(const Annotation& a)
{
    switch (a.type)
    {
    case Tool::Rect:
    case Tool::Ellipse:
        return AbsF(a.p2.x - a.p1.x) > 3.0f || AbsF(a.p2.y - a.p1.y) > 3.0f;

    case Tool::Arrow:
    {
        const float dx = a.p2.x - a.p1.x;
        const float dy = a.p2.y - a.p1.y;
        return std::sqrt(dx * dx + dy * dy) > 3.0f;
    }

    case Tool::Pen:
        return a.points.size() > 2;

    case Tool::Text:
        for (wchar_t c : a.text)
        {
            if (!std::iswspace(static_cast<wint_t>(c)))
                return true;
        }
        return false;

    case Tool::Mosaic:
        return !a.cells.empty();

    case Tool::None:
    default:
        return false;
    }
}

} // namespace snaplite::annotate
