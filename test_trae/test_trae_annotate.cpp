// 阶段 2b 测试 —— ComposeSelection（T-EXP）
// 依据：doc/tasks/stage2_interfaces.md 第 9 节
// 覆盖：与 Crop 一致、Alpha 全 0xFF、越界选区

#include <doctest/doctest.h>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "annotate/Exporter.h"

using namespace snaplite::capture;
using namespace snaplite::annotate;

// 辅助：创建一个带渐变像素的 Image
static Image MakeGradient(int w, int h) {
    Image img = Image::Create(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            // BGRA: B=x%256, G=y%256, R=(x+y)%256, A=0x80
            uint8_t B = (uint8_t)(x & 0xFF);
            uint8_t G = (uint8_t)(y & 0xFF);
            uint8_t R = (uint8_t)((x + y) & 0xFF);
            uint8_t A = 0x80;
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = B; p[1] = G; p[2] = R; p[3] = A;
        }
    }
    return img;
}

TEST_CASE("T-EXP-01 ComposeSelection — 与 Crop 结果一致" * doctest::test_suite("Exporter::ComposeSelection"))
{
    Image src = MakeGradient(100, 80);
    Rect sel{10, 5, 30, 20};

    Image composed = ComposeSelection(src, sel);
    Image cropped  = Crop(src, sel);

    CHECK(composed.width  == cropped.width);
    CHECK(composed.height == cropped.height);
    REQUIRE(composed.pixels.size() == cropped.pixels.size());

    // 只比较 BGR 三通道（第 0、1、2 字节）；Alpha 通道 ComposeSelection 会覆盖为 0xFF
    for (size_t i = 0; i < composed.pixels.size(); i += 4) {
        CHECK(composed.pixels[i]     == cropped.pixels[i]);     // B
        CHECK(composed.pixels[i + 1] == cropped.pixels[i + 1]); // G
        CHECK(composed.pixels[i + 2] == cropped.pixels[i + 2]); // R
    }
}

TEST_CASE("T-EXP-02 ComposeSelection — Alpha 全为 0xFF" * doctest::test_suite("Exporter::ComposeSelection"))
{
    Image src = MakeGradient(100, 80);  // 源 Alpha 是 0x80
    Rect sel{10, 5, 30, 20};

    Image composed = ComposeSelection(src, sel);
    CHECK(composed.Empty() == false);

    // 检查每 4 字节的第 4 个（Alpha）都是 0xFF
    for (int y = 0; y < composed.height; ++y) {
        for (int x = 0; x < composed.width; ++x) {
            uint8_t* p = composed.pixels.data() + y * composed.stride + x * 4;
            CHECK(p[3] == 0xFF);  // Alpha
        }
    }
}

TEST_CASE("T-EXP-03 ComposeSelection — 越界选区（部分超出源图）" * doctest::test_suite("Exporter::ComposeSelection"))
{
    Image src = MakeGradient(50, 40);
    Rect sel{30, 20, 40, 30};  // 右超出 20px，下超出 20px

    Image composed = ComposeSelection(src, sel);

    // 应被裁剪到 src 范围内：实际尺寸应该是 (50-30)=20 宽, (40-20)=20 高
    CHECK(composed.width  == 20);
    CHECK(composed.height == 20);
    CHECK(composed.Empty() == false);
}

TEST_CASE("T-EXP-04 ComposeSelection — 完全在外 → 空 Image" * doctest::test_suite("Exporter::ComposeSelection"))
{
    Image src = MakeGradient(50, 40);
    Rect sel{100, 100, 10, 10};  // 完全在外

    Image composed = ComposeSelection(src, sel);
    CHECK(composed.Empty() == true);
}

TEST_CASE("T-EXP-05 ComposeSelection — 原点在负坐标（物理像素坐标场景）" * doctest::test_suite("Exporter::ComposeSelection"))
{
    // 模拟虚拟屏截图（src.bounds 从负坐标开始）
    // 但 Image 本身是从 {0,0} 存的，sel 坐标也是 Image 坐标系
    Image src = MakeGradient(200, 150);
    Rect sel{-10, -10, 30, 30};  // 起点负的 → 与 {0,0,w,h} 求交
    // 求交后变成 {0,0,20,20}

    Image composed = ComposeSelection(src, sel);
    CHECK(composed.width  == 20);
    CHECK(composed.height == 20);
}

TEST_CASE("T-EXP-06 ComposeSelection — 尺寸一致（非 Alpha 字段与 Crop 相同）" * doctest::test_suite("Exporter::ComposeSelection"))
{
    Image src = MakeGradient(100, 80);
    Rect sel{0, 0, 100, 80};  // 全图

    Image composed = ComposeSelection(src, sel);
    Image cropped  = Crop(src, sel);

    CHECK(composed.width  == cropped.width);
    CHECK(composed.height == cropped.height);
    CHECK(composed.stride == cropped.stride);

    // RGB 通道应该一致（只是 Alpha 被覆盖）
    for (int y = 0; y < composed.height; ++y) {
        for (int x = 0; x < composed.width; ++x) {
            uint8_t* c = composed.pixels.data() + y * composed.stride + x * 4;
            uint8_t* r = cropped.pixels.data()  + y * cropped.stride  + x * 4;
            CHECK(c[0] == r[0]);  // B
            CHECK(c[1] == r[1]);  // G
            CHECK(c[2] == r[2]);  // R
            CHECK(c[3] == 0xFF);  // Alpha 已被覆盖
        }
    }
}
