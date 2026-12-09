#include "capture/Image.h"

#include <cstring>

namespace snaplite::capture {

Image Image::Create(int w, int h)
{
    Image img;
    if (w <= 0 || h <= 0)
        return img;

    img.width = w;
    img.height = h;
    img.stride = w * 4;
    img.pixels.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0);
    return img;
}

uint32_t Image::At(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width || y >= height)
        return 0;

    const uint8_t* p = pixels.data() + static_cast<size_t>(y) * static_cast<size_t>(stride)
                     + static_cast<size_t>(x) * 4;
    // 内存顺序 B, G, R, A → 0xAARRGGBB
    return (static_cast<uint32_t>(p[3]) << 24) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[1]) << 8) | static_cast<uint32_t>(p[0]);
}

Image Crop(const Image& src, Rect r)
{
    const Rect area = Intersect(r, Rect{0, 0, src.width, src.height});
    if (src.Empty() || area.Empty())
        return Image{};

    Image out = Image::Create(area.w, area.h);
    for (int y = 0; y < area.h; ++y)
    {
        const uint8_t* from = src.pixels.data() + static_cast<size_t>(area.y + y) * static_cast<size_t>(src.stride)
                            + static_cast<size_t>(area.x) * 4;
        std::memcpy(out.pixels.data() + static_cast<size_t>(y) * static_cast<size_t>(out.stride),
                    from, static_cast<size_t>(area.w) * 4);
    }
    return out;
}

} // namespace snaplite::capture
