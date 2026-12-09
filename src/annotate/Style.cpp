#include "annotate/Style.h"

#include <cmath>

namespace snaplite::annotate {

StyleState Sanitize(StyleState s)
{
    bool paletteColor = false;
    for (uint32_t color : kPalette)
    {
        if (s.color == color)
        {
            paletteColor = true;
            break;
        }
    }
    if (!paletteColor)
        s.color = 0xE53935;

    if (s.thickness < 0 || s.thickness > 2)
        s.thickness = 1;
    if (s.fontSize < 0 || s.fontSize > 2)
        s.fontSize = 1;

    return s;
}

int DipToPx(int dip, unsigned dpi)
{
    if (dpi == 0)
        dpi = 96;
    return static_cast<int>(std::lround(static_cast<double>(dip) * dpi / 96.0));
}

} // namespace snaplite::annotate
