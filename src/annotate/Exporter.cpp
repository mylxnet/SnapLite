#include "annotate/Exporter.h"

namespace snaplite::annotate {

capture::Image ComposeSelection(const capture::Image& shot, capture::Rect sel)
{
    capture::Image out = capture::Crop(shot, sel);
    // 屏幕内容不透明：统一补成 0xFF，保证剪贴板和文件里的 Alpha 一致
    for (int y = 0; y < out.height; ++y)
    {
        uint8_t* row = out.pixels.data() + static_cast<size_t>(y) * out.stride;
        for (int x = 0; x < out.width; ++x)
            row[static_cast<size_t>(x) * 4 + 3] = 0xFF;
    }
    return out;
}

} // namespace snaplite::annotate
