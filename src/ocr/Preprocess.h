#pragma once

#include <cstdint>
#include <vector>

#include "capture/Image.h"

namespace snaplite::ocr {

// 8 位灰度图，stride = width（每行紧密排列）。
struct GrayImage {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;

    bool Empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
};

// 转 8 位灰度：Y = (299 R + 587 G + 114 B) / 1000，四舍五入。
// 输入 BGR(A) 取自 capture::Image（内存顺序 B,G,R,A）。纯函数。
GrayImage ToGray(const capture::Image& img);

// OCR 预处理：高度 < 40 物理像素时双线性放大 2 倍再转灰度；否则直接转灰度。
GrayImage PrepareForOcr(const capture::Image& img);

} // namespace snaplite::ocr
