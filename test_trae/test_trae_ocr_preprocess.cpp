// T-PRE：预处理（接口第 4 节，PROJECT 6.5）
#include <doctest/doctest.h>
#include <cmath>

#include "capture/Image.h"
#include "ocr/Preprocess.h"

using namespace snaplite::capture;
using namespace snaplite::ocr;

// 创建纯色 Image 方便测试
static Image MakeSolid(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    auto img = Image::Create(w, h);
    // BGRA：pixels 每像素 4 字节，顺序 B G R A
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = b; p[1] = g; p[2] = r; p[3] = 255;
        }
    return img;
}

TEST_SUITE("OcrPreprocess") {

    // ToGray: Y = (299 R + 587 G + 114 B) / 1000，四舍五入
    TEST_CASE("T-PRE-1 ToGray pure red => ~76") {
        Image red = MakeSolid(2, 2, 255, 0, 0);
        GrayImage g = ToGray(red);
        CHECK(g.width == 2);
        CHECK(g.height == 2);
        // (299*255 + 587*0 + 114*0) / 1000 = 76245 / 1000 = 76.245 → 76
        CHECK(g.pixels[0] == 76);
    }

    TEST_CASE("T-PRE-2 ToGray pure green => ~150") {
        Image green = MakeSolid(1, 1, 0, 255, 0);
        GrayImage g = ToGray(green);
        // (0 + 587*255 + 0) / 1000 = 149685 / 1000 = 149.685 → 150
        CHECK(g.pixels[0] == 150);
    }

    TEST_CASE("T-PRE-3 ToGray pure blue => ~29") {
        Image blue = MakeSolid(1, 1, 0, 0, 255);
        GrayImage g = ToGray(blue);
        // (0 + 0 + 114*255) / 1000 = 29070 / 1000 = 29.07 → 29
        CHECK(g.pixels[0] == 29);
    }

    TEST_CASE("T-PRE-4 ToGray white => 255") {
        Image white = MakeSolid(1, 1, 255, 255, 255);
        GrayImage g = ToGray(white);
        // (299+587+114)*255/1000 = 255000/1000 = 255
        CHECK(g.pixels[0] == 255);
    }

    TEST_CASE("T-PRE-5 ToGray stride == width") {
        Image img = MakeSolid(10, 5, 128, 128, 128);
        GrayImage g = ToGray(img);
        CHECK((int)g.pixels.size() == g.width * g.height);
        CHECK(g.width == 10);
        CHECK(g.height == 5);
    }

    // PrepareForOcr：高度 < 40 放大 2 倍；否则直接转灰度
    TEST_CASE("T-PRE-6 height 39 => upscaled to 78") {
        Image small = MakeSolid(20, 39, 100, 150, 200);
        GrayImage g = PrepareForOcr(small);
        CHECK(g.width  == 40);   // 宽也翻倍
        CHECK(g.height == 78);
    }

    TEST_CASE("T-PRE-7 height 40 => no upscale") {
        Image mid = MakeSolid(20, 40, 100, 150, 200);
        GrayImage g = PrepareForOcr(mid);
        CHECK(g.width  == 20);
        CHECK(g.height == 40);
    }

    TEST_CASE("T-PRE-8 height 41 => no upscale") {
        Image mid = MakeSolid(10, 41, 100, 150, 200);
        GrayImage g = PrepareForOcr(mid);
        CHECK(g.width  == 10);
        CHECK(g.height == 41);
    }

    TEST_CASE("T-PRE-9 height 1 => upscale") {
        Image tiny = MakeSolid(1, 1, 255, 255, 255);
        GrayImage g = PrepareForOcr(tiny);
        CHECK(g.width  == 2);
        CHECK(g.height == 2);
        // 白色保持白
        CHECK(g.pixels[0] == 255);
    }

} // TEST_SUITE
