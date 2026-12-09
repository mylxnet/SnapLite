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

StyleState FromSettings(const settings::Settings& s)
{
    StyleState style;
    style.color = s.annotateColor;                  // 0xRRGGBB
    style.thickness = s.annotateThickness;          // 0..2
    style.fontSize = s.annotateFontSize;            // 0..2
    // 未知 / 空字符串按涂抹处理（Settings::Load 已校验，这里再兜底）
    style.mosaic = s.mosaicMode == L"box" ? MosaicMode::Box : MosaicMode::Brush;
    return Sanitize(style);
}

void ToSettings(const StyleState& style, settings::Settings& s)
{
    s.annotateColor = style.color;
    s.annotateThickness = style.thickness;
    s.annotateFontSize = style.fontSize;
    s.mosaicMode = style.mosaic == MosaicMode::Box ? L"box" : L"brush";   // 仅这两种取值
}

} // namespace snaplite::annotate
