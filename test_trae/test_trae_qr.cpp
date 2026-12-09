// T-QR：二维码解码 + 排序去重（接口第 8 节）
// DecodeQr 实际识别依赖 ZXing；用纯色图返回空；SortAndDedupe 是纯函数直接测
#include <doctest/doctest.h>
#include <vector>

#include "capture/Image.h"
#include "qr/QrDecoder.h"

using namespace snaplite::capture;
using namespace snaplite::qr;

static Image MakeSolid(int w, int h, uint8_t gray) {
    auto img = Image::Create(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = gray; p[1] = gray; p[2] = gray; p[3] = 255;
        }
    return img;
}

TEST_SUITE("QrDecoder") {

    // —— DecodeQr：纯色图返回空 ——
    TEST_CASE("T-QR-1 DecodeQr solid image returns empty") {
        Image solid = MakeSolid(200, 200, 200);
        auto items = DecodeQr(solid);
        CHECK(items.empty());
    }

    // —— SortAndDedupe：按 y 升序、同行按 x 升序、text 相同去重 ——
    TEST_CASE("T-QR-2 SortAndDedupe basic sort") {
        std::vector<QrItem> items = {
            {L"C",  {10, 50, 30, 30}},   // y=50
            {L"A",  {10, 10, 30, 30}},   // y=10
            {L"B",  {50, 50, 30, 30}},   // y=50，x=50
            {L"D",  {10, 30, 30, 30}},   // y=30
        };
        auto result = SortAndDedupe(items);
        REQUIRE(result.size() == 4);
        // 顺序：A(y=10) → D(y=30) → C(y=50) → B(y=50,x=50)
        CHECK(result[0].text == L"A");
        CHECK(result[1].text == L"D");
        CHECK(result[2].text == L"C");
        CHECK(result[3].text == L"B");
    }

    TEST_CASE("T-QR-3 SortAndDedupe same row tolerance") {
        // y 差 < 最小高度/2 视为同行
        std::vector<QrItem> items = {
            {L"Y", {10, 10, 20, 20}},   // h=20, 半高=10
            {L"X", {50, 15, 20, 20}},   // Δy=5 < 10，视为同行 → 按 x 排
        };
        auto result = SortAndDedupe(items);
        REQUIRE(result.size() == 2);
        // 同行：X(x=50,y=15) 排在 Y(x=10,y=10) 后面 —— 不对，x 升序 X(50) 在 Y(10) 之后
        // 等一下：接口说「同行（|Δy| < 最小高度/2）按 x 升序」
        // Δy=|10-15|=5 < 20/2=10 → 同行；x=10 先，x=50 后
        CHECK(result[0].text == L"Y");
        CHECK(result[1].text == L"X");
    }

    TEST_CASE("T-QR-4 SortAndDedupe dedupe same text") {
        std::vector<QrItem> items = {
            {L"same", {10, 10, 30, 30}},
            {L"diff", {50, 50, 30, 30}},
            {L"same", {90, 90, 30, 30}},   // text 重复
        };
        auto result = SortAndDedupe(items);
        REQUIRE(result.size() == 2);
        CHECK(result[0].text == L"same");   // 第一次出现保留
        CHECK(result[1].text == L"diff");
    }

    TEST_CASE("T-QR-5 SortAndDedupe empty") {
        std::vector<QrItem> items;
        auto result = SortAndDedupe(items);
        CHECK(result.empty());
    }

    TEST_CASE("T-QR-6 SortAndDedupe single item") {
        std::vector<QrItem> items = {{L"only", {0, 0, 10, 10}}};
        auto result = SortAndDedupe(items);
        REQUIRE(result.size() == 1);
        CHECK(result[0].text == L"only");
    }

} // TEST_SUITE
