// 阶段 2a 测试 —— Image（T-IMG）
// 依据：doc/tasks/stage2_interfaces.md 第 1 节
// 覆盖：Create 尺寸与 stride；At 越界返回 0；Crop 正常/部分越界/完全越界/像素值逐点一致

#include <doctest/doctest.h>

#include "capture/Image.h"

#include <cstdint>
#include <cstring>
#include <iomanip>

using namespace snaplite::capture;

// ============ Image::Create ============

TEST_CASE("T-IMG-01 Create 基本尺寸和 stride" * doctest::test_suite("Image::Create"))
{
    Image img = Image::Create(100, 50);
    CHECK(img.width == 100);
    CHECK(img.height == 50);
    CHECK(img.stride == 400);  // 100 * 4
    CHECK(img.pixels.size() == 100u * 50u * 4u);
    CHECK_FALSE(img.Empty());
    // 全 0
    for (std::size_t i = 0; i < img.pixels.size(); ++i)
        CHECK(img.pixels[i] == 0);
}

TEST_CASE("T-IMG-02 Create 单像素" * doctest::test_suite("Image::Create"))
{
    Image img = Image::Create(1, 1);
    CHECK(img.width == 1);
    CHECK(img.height == 1);
    CHECK(img.stride == 4);
    CHECK(img.pixels.size() == 4u);
}

TEST_CASE("T-IMG-03 Create 宽高为 0 → Empty" * doctest::test_suite("Image::Create"))
{
    Image img = Image::Create(0, 10);
    CHECK(img.Empty());
    CHECK(img.pixels.empty());
}

// ============ Image::At ============

TEST_CASE("T-IMG-04 At 正常位置返回像素" * doctest::test_suite("Image::At"))
{
    Image img = Image::Create(4, 4);
    // 手动设置一个像素：BGRA = 0x11, 0x22, 0x33, 0xFF
    // At 返回 0xAARRGGBB = 0xFF332211
    int idx = 2 * img.stride + 1 * 4;  // y=2, x=1
    img.pixels[idx + 0] = 0x11;  // B
    img.pixels[idx + 1] = 0x22;  // G
    img.pixels[idx + 2] = 0x33;  // R
    img.pixels[idx + 3] = 0xFF;  // A

    uint32_t pixel = img.At(1, 2);
    CHECK(pixel == 0xFF332211u);
}

TEST_CASE("T-IMG-05 At 越界 x 返回 0" * doctest::test_suite("Image::At"))
{
    Image img = Image::Create(10, 10);
    // 先填一个像素在 (9,0)（边界点，但有效）
    img.pixels[0 + 9 * 4 + 0] = 0x11;
    img.pixels[0 + 9 * 4 + 3] = 0xFF;

    CHECK(img.At(-1, 0) == 0u);    // 越界左
    CHECK(img.At(10, 0) == 0u);    // 不含边界
    CHECK(img.At(9, 0) == 0xFF000011u);  // 边界点有效
}

TEST_CASE("T-IMG-06 At 越界 y 返回 0" * doctest::test_suite("Image::At"))
{
    Image img = Image::Create(10, 10);
    CHECK(img.At(0, -1) == 0u);
    CHECK(img.At(0, 10) == 0u);
}

TEST_CASE("T-IMG-07 At 边界值 x=w-1, y=h-1 有效" * doctest::test_suite("Image::At"))
{
    Image img = Image::Create(10, 10);
    // 右下角像素
    int idx = 9 * img.stride + 9 * 4;
    img.pixels[idx + 0] = 0xAA;  // B
    img.pixels[idx + 1] = 0xBB;  // G
    img.pixels[idx + 2] = 0xCC;  // R
    img.pixels[idx + 3] = 0xDD;  // A
    CHECK(img.At(9, 9) == 0xDDCCBBAAu);
}

// ============ Crop ============

TEST_CASE("T-IMG-08 Crop 正常子矩形" * doctest::test_suite("Image::Crop"))
{
    Image img = Image::Create(100, 100);
    // 填充模式：每个像素值 = 0xFFBBGGRR，其中 RR = x, GG = y, BB = (x+y)%256
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 100; ++x)
        {
            int idx = y * img.stride + x * 4;
            img.pixels[idx + 0] = (x + y) & 0xFF;   // B
            img.pixels[idx + 1] = y & 0xFF;          // G
            img.pixels[idx + 2] = x & 0xFF;          // R
            img.pixels[idx + 3] = 0xFF;               // A
        }

    Rect crop_rect{20, 30, 40, 50};
    Image cropped = Crop(img, crop_rect);
    CHECK(cropped.width == 40);
    CHECK(cropped.height == 50);
    CHECK(cropped.stride == 160);  // 40 * 4
    CHECK_FALSE(cropped.Empty());

    // 逐点核对：cropped(0,0) 应等于 src(20,30)
    for (int y = 0; y < 50; ++y)
        for (int x = 0; x < 40; ++x)
        {
            uint32_t exp = img.At(20 + x, 30 + y);
            uint32_t act = cropped.At(x, y);
            if (exp != act)
            {
                INFO("Mismatch at cropped(" << x << "," << y
                     << ") = src(" << (20 + x) << "," << (30 + y) << ")"
                     << " expected 0x" << std::hex << exp
                     << " got 0x" << act);
                REQUIRE(false);
            }
        }
}

TEST_CASE("T-IMG-09 Crop 部分越界 — 右边超出" * doctest::test_suite("Image::Crop"))
{
    Image img = Image::Create(50, 50);
    // 填像素
    for (int y = 0; y < 50; ++y)
        for (int x = 0; x < 50; ++x)
        {
            int idx = y * img.stride + x * 4;
            img.pixels[idx + 0] = 0x11;
            img.pixels[idx + 3] = 0xFF;
        }

    Rect out_of_bounds{30, 10, 50, 30};  // 右到 x=80，但图像只到 x=50
    Image cropped = Crop(img, out_of_bounds);
    // 交集 = {30,10,20,30}
    CHECK(cropped.width == 20);
    CHECK(cropped.height == 30);
}

TEST_CASE("T-IMG-10 Crop 部分越界 — 左边超出（负 x）" * doctest::test_suite("Image::Crop"))
{
    Image img = Image::Create(50, 50);
    for (int y = 0; y < 50; ++y)
        for (int x = 0; x < 50; ++x)
        {
            int idx = y * img.stride + x * 4;
            img.pixels[idx + 3] = 0xFF;
        }

    Rect neg{-10, 5, 30, 20};  // 负 x 从 0 开始截
    Image cropped = Crop(img, neg);
    // 交集 = {0,5,20,20}
    CHECK(cropped.width == 20);
    CHECK(cropped.height == 20);
}

TEST_CASE("T-IMG-11 Crop 完全越界（在图像外）→ Empty" * doctest::test_suite("Image::Crop"))
{
    Image img = Image::Create(50, 50);
    Rect outside{200, 200, 50, 50};
    Image cropped = Crop(img, outside);
    CHECK(cropped.Empty());

    Rect outside_neg{-200, -200, 50, 50};
    Image cropped2 = Crop(img, outside_neg);
    CHECK(cropped2.Empty());
}

TEST_CASE("T-IMG-12 Crop 与原图同尺寸 → 等于原图" * doctest::test_suite("Image::Crop"))
{
    Image img = Image::Create(10, 10);
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 10; ++x)
        {
            int idx = y * img.stride + x * 4;
            img.pixels[idx + 2] = (uint8_t)(x * 10);
            img.pixels[idx + 3] = 0xFF;
        }

    Rect full{0, 0, 10, 10};
    Image cropped = Crop(img, full);
    CHECK(cropped.width == 10);
    CHECK(cropped.height == 10);
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 10; ++x)
            CHECK(cropped.At(x, y) == img.At(x, y));
}

TEST_CASE("T-IMG-13 Empty Image 上 Crop → 空" * doctest::test_suite("Image::Crop"))
{
    Image empty;  // 默认构造，Empty() 为 true
    Rect r{0, 0, 10, 10};
    Image cropped = Crop(empty, r);
    CHECK(cropped.Empty());
}
