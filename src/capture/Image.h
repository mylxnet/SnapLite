#pragma once

#include <cstdint>
#include <vector>

#include "capture/Geometry.h"

namespace snaplite::capture {

// 32 位 BGRA，自上而下，stride = width*4
struct Image {
    int width = 0, height = 0, stride = 0;
    std::vector<uint8_t> pixels;

    bool Empty() const { return width <= 0 || height <= 0 || pixels.empty(); }

    static Image Create(int w, int h);                 // 全 0
    uint32_t At(int x, int y) const;                   // 0xAARRGGBB；越界返回 0
};

// r 先与 {0,0,w,h} 求交；结果为 Empty 时返回空 Image
Image Crop(const Image& src, Rect r);

} // namespace snaplite::capture
