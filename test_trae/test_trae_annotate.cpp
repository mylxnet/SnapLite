// 阶段 2b + 3a 测试 —— ComposeSelection（T-EXP）
// 依据：doc/tasks/stage2_interfaces.md 第 9 节 + stage3_interfaces.md 第 7 节
// 覆盖：与 Crop 一致、Alpha 全 0xFF、越界选区（2b）；
//       items 为空与 2b 逐像素相同、红色矩形边框像素 0xFFE53935、内部原图、
//       马赛克均色、非原点平移、Alpha 全 0xFF（3a）

#include <doctest/doctest.h>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "annotate/Annotation.h"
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

// ============ 阶段 3a：带 items 的 ComposeSelection ============

// 辅助：纯色图
static Image MakeSolidBg(int w, int h) {
    Image img = Image::Create(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            // BGRA: 蓝底 B=0x33, G=0x44, R=0x55, A=0x80
            p[0] = 0x33; p[1] = 0x44; p[2] = 0x55; p[3] = 0x80;
        }
    }
    return img;
}

TEST_CASE("T-EXP-07 ComposeSelection(items 为空) — 与 2b 版逐像素相同" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeGradient(100, 80);
    Rect sel{10, 5, 30, 20};

    Image v2 = ComposeSelection(src, sel);
    std::vector<Annotation> empty;
    Image v3 = ComposeSelection(src, sel, empty);

    REQUIRE(v3.Empty() == false);
    CHECK(v2.width  == v3.width);
    CHECK(v2.height == v3.height);
    CHECK(v2.stride == v3.stride);
    REQUIRE(v2.pixels.size() == v3.pixels.size());

    for (size_t i = 0; i < v2.pixels.size(); ++i) {
        CHECK(v2.pixels[i] == v3.pixels[i]);
    }
}

TEST_CASE("T-EXP-08 ComposeSelection — Alpha 全 0xFF（带 items 版）" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeSolidBg(100, 80);
    Rect sel{10, 5, 30, 20};

    std::vector<Annotation> empty;
    Image composed = ComposeSelection(src, sel, empty);
    REQUIRE_FALSE(composed.Empty());

    for (int y = 0; y < composed.height; ++y) {
        for (int x = 0; x < composed.width; ++x) {
            uint8_t* p = composed.pixels.data() + y * composed.stride + x * 4;
            CHECK(p[3] == 0xFF);
        }
    }
}

TEST_CASE("T-EXP-09 ComposeSelection — 红色矩形边框（线宽 4）边框中线像素为 0xFFE53935" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeSolidBg(50, 50);
    Rect sel{0, 0, 50, 50};

    Annotation rect;
    rect.type = Tool::Rect;
    rect.color = 0xE53935;  // 红色 R=0xE5, G=0x39, B=0x35
    rect.lineWidth = 4.f;
    rect.p1 = {10.f, 10.f};
    rect.p2 = {40.f, 40.f};
    std::vector<Annotation> items{rect};

    Image composed = ComposeSelection(src, sel, items);
    REQUIRE_FALSE(composed.Empty());

    bool foundRed = false;
    for (int y = 8; y <= 42 && !foundRed; ++y) {
        for (int x = 8; x <= 42 && !foundRed; ++x) {
            uint8_t* p = composed.pixels.data() + y * composed.stride + x * 4;
            if (p[0] == 0x35 && p[1] == 0x39 && p[2] == 0xE5 && p[3] == 0xFF) {
                foundRed = true;
            }
        }
    }
    CHECK(foundRed);

    // 内部 (20,20) 处仍应为原图底色 0x554433
    uint8_t* inner = composed.pixels.data() + 20 * composed.stride + 20 * 4;
    CHECK(inner[0] == 0x33);  // B
    CHECK(inner[1] == 0x44);  // G
    CHECK(inner[2] == 0x55);  // R
}

TEST_CASE("T-EXP-10 ComposeSelection — 马赛克 Annotation 导出后对应格为均色" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeSolidBg(50, 50);
    Rect sel{0, 0, 50, 50};

    Annotation mos;
    mos.type = Tool::Mosaic;
    mos.cell = 8;
    mos.cells.push_back({16, 16, 0xFF112233});
    std::vector<Annotation> items{mos};

    Image composed = ComposeSelection(src, sel, items);
    REQUIRE_FALSE(composed.Empty());

    for (int y = 16; y < 24; ++y) {
        for (int x = 16; x < 24; ++x) {
            uint8_t* p = composed.pixels.data() + y * composed.stride + x * 4;
            CHECK(p[0] == 0x33);
            CHECK(p[1] == 0x22);
            CHECK(p[2] == 0x11);
            CHECK(p[3] == 0xFF);
        }
    }
}

TEST_CASE("T-EXP-11 ComposeSelection — 选区非原点时平移正确" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeSolidBg(100, 100);
    Rect sel{20, 10, 30, 25};

    Annotation rect;
    rect.type = Tool::Rect;
    rect.color = 0x43A047;
    rect.lineWidth = 2.f;
    rect.p1 = {25.f, 15.f};
    rect.p2 = {40.f, 25.f};
    std::vector<Annotation> items{rect};

    Image composed = ComposeSelection(src, sel, items);
    REQUIRE(composed.width == 30);
    REQUIRE(composed.height == 25);

    bool foundGreen = false;
    for (int y = 3; y <= 17 && !foundGreen; ++y) {
        for (int x = 3; x <= 22 && !foundGreen; ++x) {
            uint8_t* p = composed.pixels.data() + y * composed.stride + x * 4;
            if (p[0] == 0x47 && p[1] == 0xA0 && p[2] == 0x43 && p[3] == 0xFF) {
                foundGreen = true;
            }
        }
    }
    CHECK(foundGreen);
}

TEST_CASE("T-EXP-12 ComposeSelection — 完全在外选区返回空" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeSolidBg(10, 10);
    Rect sel{100, 100, 200, 200};
    std::vector<Annotation> items;

    std::wstring error;
    Image composed = ComposeSelection(src, sel, items, &error);
    CHECK(composed.Empty());
}

TEST_CASE("T-EXP-13 ComposeSelection — error 传 nullptr 不崩溃" * doctest::test_suite("Exporter::ComposeSelection(3a)"))
{
    Image src = MakeSolidBg(50, 50);
    Rect sel{0, 0, 50, 50};
    std::vector<Annotation> items;

    Image composed = ComposeSelection(src, sel, items, nullptr);
    CHECK_FALSE(composed.Empty());
}
