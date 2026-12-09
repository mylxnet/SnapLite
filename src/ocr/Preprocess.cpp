#include "ocr/Preprocess.h"

#include <algorithm>
#include <cmath>

namespace snaplite::ocr {
namespace {

struct Rgb {
    float r = 0.0f, g = 0.0f, b = 0.0f;
};

uint32_t PixelAt(const capture::Image& img, int x, int y)
{
    if (x < 0 || y < 0 || x >= img.width || y >= img.height)
        return 0;
    const uint8_t* p = img.pixels.data() + static_cast<size_t>(y) * static_cast<size_t>(img.stride) +
                       static_cast<size_t>(x) * 4;
    // 内存顺序 B, G, R, A
    return (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[1]) << 8) |
           static_cast<uint32_t>(p[0]);
}

Rgb ToRgb(uint32_t argb)
{
    Rgb c;
    c.r = static_cast<float>((argb >> 16) & 0xFFu);
    c.g = static_cast<float>((argb >> 8) & 0xFFu);
    c.b = static_cast<float>(argb & 0xFFu);
    return c;
}

uint8_t Luma(const Rgb& c)
{
    // 四舍五入：加 500 后整除 1000
    const int y = static_cast<int>(std::lround((299.0f * c.r + 587.0f * c.g + 114.0f * c.b) / 1000.0f));
    return static_cast<uint8_t>(std::clamp(y, 0, 255));
}

Rgb SampleBilinear(const capture::Image& img, float sx, float sy)
{
    const int x0 = static_cast<int>(std::floor(sx));
    const int y0 = static_cast<int>(std::floor(sy));
    const int x1 = std::min(x0 + 1, img.width - 1);
    const int y1 = std::min(y0 + 1, img.height - 1);
    const float fx = sx - static_cast<float>(x0);
    const float fy = sy - static_cast<float>(y0);

    const Rgb c00 = ToRgb(PixelAt(img, x0, y0));
    const Rgb c10 = ToRgb(PixelAt(img, x1, y0));
    const Rgb c01 = ToRgb(PixelAt(img, x0, y1));
    const Rgb c11 = ToRgb(PixelAt(img, x1, y1));

    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    Rgb out;
    out.r = lerp(lerp(c00.r, c10.r, fx), lerp(c01.r, c11.r, fx), fy);
    out.g = lerp(lerp(c00.g, c10.g, fx), lerp(c01.g, c11.g, fx), fy);
    out.b = lerp(lerp(c00.b, c10.b, fx), lerp(c01.b, c11.b, fx), fy);
    return out;
}

} // namespace

GrayImage ToGray(const capture::Image& img)
{
    GrayImage gray;
    if (img.Empty())
        return gray;

    gray.width = img.width;
    gray.height = img.height;
    gray.pixels.resize(static_cast<size_t>(gray.width) * static_cast<size_t>(gray.height));

    for (int y = 0; y < img.height; ++y)
    {
        for (int x = 0; x < img.width; ++x)
        {
            gray.pixels[static_cast<size_t>(y) * static_cast<size_t>(gray.width) + static_cast<size_t>(x)] =
                Luma(ToRgb(PixelAt(img, x, y)));
        }
    }
    return gray;
}

GrayImage PrepareForOcr(const capture::Image& img)
{
    if (img.Empty())
        return {};

    // 高度不足 40 物理像素时，双线性放大 2 倍再转灰度
    if (img.height >= 40)
        return ToGray(img);

    const int dstW = img.width * 2;
    const int dstH = img.height * 2;
    GrayImage gray;
    gray.width = dstW;
    gray.height = dstH;
    gray.pixels.resize(static_cast<size_t>(dstW) * static_cast<size_t>(dstH));

    // 像素中心对齐的坐标映射：src = (dst + 0.5) / 2 - 0.5
    for (int y = 0; y < dstH; ++y)
    {
        float sy = (static_cast<float>(y) + 0.5f) * 0.5f - 0.5f;
        sy = std::clamp(sy, 0.0f, static_cast<float>(img.height - 1));
        for (int x = 0; x < dstW; ++x)
        {
            float sx = (static_cast<float>(x) + 0.5f) * 0.5f - 0.5f;
            sx = std::clamp(sx, 0.0f, static_cast<float>(img.width - 1));
            const uint8_t v = Luma(SampleBilinear(img, sx, sy));
            gray.pixels[static_cast<size_t>(y) * static_cast<size_t>(dstW) + static_cast<size_t>(x)] = v;
        }
    }
    return gray;
}

} // namespace snaplite::ocr
