// 阶段 2b 测试 —— Clipboard（T-CLIP）
// 依据：doc/tasks/stage2_interfaces.md 第 11 节
// 覆盖：MakeDibV5 头字段与像素顺序；假剪贴板重试；
//       Open 失败 2 次后成功 → 重试 3 次成功；一直失败 → false 无泄漏；
//       成功时 SetData 恰好 2 次（CF_DIBV5 + "PNG"）；SetText 写 CF_UNICODETEXT

#include <doctest/doctest.h>

#include <windows.h>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "util/Clipboard.h"

using namespace snaplite::capture;
using namespace snaplite::util;

// ================= 假剪贴板实现 =================

// 记录调用次数和行为的假实现
class FakeClipboard : public IClipboard {
public:
    int openCalls = 0;
    int openFailCount = 0;   // 前 N 次 Open 失败，后面成功；-1 表示全部失败
    int closeCalls = 0;
    int emptyCalls = 0;
    int setDataCalls = 0;
    std::vector<std::pair<UINT, HGLOBAL>> setDataArgs;
    int registerFormatCalls = 0;
    UINT registeredFormatId = 0;

    // Open 行为配置
    void SetOpenFailCount(int n) { openFailCount = n; }

    bool Open(HWND owner) override {
        openCalls++;
        if (openFailCount > 0) {
            openFailCount--;
            return false;
        }
        return true;
    }
    void Close() override { closeCalls++; }
    bool Empty() override { emptyCalls++; return true; }
    bool SetData(UINT format, HGLOBAL data) override {
        setDataCalls++;
        setDataArgs.push_back({format, data});
        // 接管所有权 —— 假实现不真的释放
        if (data) GlobalFree(data);
        return true;
    }
    UINT RegisterFormat(const wchar_t* name) override {
        registerFormatCalls++;
        if (wcscmp(name, L"PNG") == 0) registeredFormatId = 0x00FF;  // 假值
        return registeredFormatId;
    }
};

// ================= MakeDibV5 测试 =================
// 直接用 Windows SDK 的 BITMAPV5HEADER，不自造结构避免 offset 错误

TEST_CASE("T-CLIP-01 MakeDibV5 — bV5Size 等于 sizeof(BITMAPV5HEADER)" * doctest::test_suite("Clipboard::MakeDibV5"))
{
    Image img = Image::Create(8, 6);
    auto dib = MakeDibV5(img);
    REQUIRE(dib.size() >= sizeof(BITMAPV5HEADER));

    auto* hdr = (const BITMAPV5HEADER*)dib.data();
    CHECK(hdr->bV5Size == sizeof(BITMAPV5HEADER));
}

TEST_CASE("T-CLIP-02 MakeDibV5 — 宽高正确、自下而上（正高）" * doctest::test_suite("Clipboard::MakeDibV5"))
{
    Image img = Image::Create(123, 45);
    auto dib = MakeDibV5(img);
    auto* hdr = (const BITMAPV5HEADER*)dib.data();
    CHECK(hdr->bV5Width == 123);
    // 正高 = 自下而上（两种 DIB 风格都可，接口约定"负高或自下而上"其一即可）
    CHECK(hdr->bV5Height == 45);
}

TEST_CASE("T-CLIP-03 MakeDibV5 — 32bpp BI_BITFIELDS" * doctest::test_suite("Clipboard::MakeDibV5"))
{
    Image img = Image::Create(8, 6);
    auto dib = MakeDibV5(img);
    auto* hdr = (const BITMAPV5HEADER*)dib.data();

    CHECK(hdr->bV5BitCount == 32);
    // bV5Compression = BI_BITFIELDS = 3（因为有掩码）
    CHECK(hdr->bV5Compression == BI_BITFIELDS);
}

TEST_CASE("T-CLIP-04 MakeDibV5 — 掩码" * doctest::test_suite("Clipboard::MakeDibV5"))
{
    Image img = Image::Create(8, 6);
    auto dib = MakeDibV5(img);
    auto* hdr = (const BITMAPV5HEADER*)dib.data();

    CHECK(hdr->bV5RedMask   == 0x00FF0000u);
    CHECK(hdr->bV5GreenMask == 0x0000FF00u);
    CHECK(hdr->bV5BlueMask  == 0x000000FFu);
    CHECK(hdr->bV5AlphaMask == 0xFF000000u);
}

TEST_CASE("T-CLIP-05 MakeDibV5 — bV5SizeImage 和 dib 总大小正确" * doctest::test_suite("Clipboard::MakeDibV5"))
{
    Image img = Image::Create(10, 7);
    auto dib = MakeDibV5(img);
    auto* hdr = (const BITMAPV5HEADER*)dib.data();

    uint32_t expected_pixel_bytes = img.stride * img.height;
    CHECK(hdr->bV5SizeImage == expected_pixel_bytes);
    CHECK(dib.size() == sizeof(BITMAPV5HEADER) + expected_pixel_bytes);
}

TEST_CASE("T-CLIP-06 MakeDibV5 — 像素顺序（BGRA 原样、自下而上）" * doctest::test_suite("Clipboard::MakeDibV5"))
{
    Image img = Image::Create(2, 2);
    // 手动填像素
    uint8_t* p = img.pixels.data();
    // pixel (0,0): B=1, G=2, R=3, A=4
    p[0] = 1; p[1] = 2; p[2] = 3; p[3] = 4;
    // pixel (1,0): B=5, G=6, R=7, A=8
    p[4] = 5; p[5] = 6; p[6] = 7; p[7] = 8;
    // pixel (0,1): B=9, G=10, R=11, A=12
    p[8] = 9; p[9] = 10; p[10] = 11; p[11] = 12;
    // pixel (1,1): B=13, G=14, R=15, A=16
    p[12] = 13; p[13] = 14; p[14] = 15; p[15] = 16;

    auto dib = MakeDibV5(img);
    const uint8_t* px_data = dib.data() + sizeof(BITMAPV5HEADER);
    int dib_stride = 2 * 4;

    // 正高（自下而上）：DIB 先存原图最后一行 (y=1)，再存原图第一行 (y=0)
    // dib row 0 = img row 1 = 9,10,11,12,13,14,15,16
    CHECK(px_data[0]  == 9);  CHECK(px_data[1]  == 10); CHECK(px_data[2]  == 11); CHECK(px_data[3]  == 12);
    CHECK(px_data[4]  == 13); CHECK(px_data[5]  == 14); CHECK(px_data[6]  == 15); CHECK(px_data[7]  == 16);
    // dib row 1 = img row 0 = 1,2,3,4,5,6,7,8
    CHECK(px_data[dib_stride + 0]  == 1);  CHECK(px_data[dib_stride + 1]  == 2); CHECK(px_data[dib_stride + 2]  == 3);  CHECK(px_data[dib_stride + 3]  == 4);
    CHECK(px_data[dib_stride + 4]  == 5);  CHECK(px_data[dib_stride + 5]  == 6); CHECK(px_data[dib_stride + 6]  == 7);  CHECK(px_data[dib_stride + 7]  == 8);
}

// ================= SetImage —— 重试与成功 =================

TEST_CASE("T-CLIP-07 SetImage — Open 前 2 次失败第 3 次成功 → 返回 true" * doctest::test_suite("Clipboard::SetImage"))
{
    FakeClipboard cb;
    cb.SetOpenFailCount(2);  // 前 2 次失败

    Image img = Image::Create(10, 10);
    ClipboardOptions opt;
    opt.retries = 3;
    opt.intervalMs = 1;  // 快点

    std::wstring err;
    bool ok = SetImage(cb, nullptr, img, opt, &err);

    CHECK(ok == true);
    CHECK(cb.openCalls == 3);      // 重试了 3 次（2 次失败 + 1 次成功）
    CHECK(cb.closeCalls == 1);     // 成功后 Close
    CHECK(cb.emptyCalls == 1);
    CHECK(cb.setDataCalls == 2);   // CF_DIBV5 + "PNG"
}

TEST_CASE("T-CLIP-08 SetImage — Open 全部失败 → 返回 false 且 SetData 不调用" * doctest::test_suite("Clipboard::SetImage"))
{
    FakeClipboard cb;
    cb.SetOpenFailCount(99999);  // 永远失败

    Image img = Image::Create(10, 10);
    ClipboardOptions opt;
    opt.retries = 3;
    opt.intervalMs = 1;

    std::wstring err;
    bool ok = SetImage(cb, nullptr, img, opt, &err);

    CHECK(ok == false);
    CHECK(cb.openCalls == 3);       // 3 次重试
    CHECK(cb.setDataCalls == 0);    // 完全没 SetData → 不泄漏
    CHECK(cb.emptyCalls == 0);
    CHECK(err.empty() == false);    // 错误信息应有
}

TEST_CASE("T-CLIP-09 SetImage — 成功时 SetData 恰好 2 次（CF_DIBV5 + 自注册 PNG）" * doctest::test_suite("Clipboard::SetImage"))
{
    FakeClipboard cb;

    Image img = Image::Create(10, 10);
    ClipboardOptions opt;
    opt.retries = 1;

    std::wstring err;
    bool ok = SetImage(cb, nullptr, img, opt, &err);
    CHECK(ok);

    CHECK(cb.setDataCalls == 2);
    CHECK(cb.registerFormatCalls >= 1);  // 注册了 "PNG" 格式

    // 检查第一次 SetData 是 CF_DIBV5（值 = 17）
    CHECK(cb.setDataArgs[0].first == 17);
    // 第二次 SetData 是自注册的 "PNG" 格式
    CHECK(cb.setDataArgs[1].first != 17);
}

TEST_CASE("T-CLIP-10 SetImage — Open 立即成功（首次就好）" * doctest::test_suite("Clipboard::SetImage"))
{
    FakeClipboard cb;
    // openFailCount = 0 → 立即成功

    Image img = Image::Create(10, 10);
    ClipboardOptions opt;
    opt.retries = 3;
    opt.intervalMs = 1;

    std::wstring err;
    bool ok = SetImage(cb, nullptr, img, opt, &err);

    CHECK(ok);
    CHECK(cb.openCalls == 1);  // 只调用 1 次 Open
    CHECK(cb.setDataCalls == 2);
}

// ================= SetText =================

TEST_CASE("T-CLIP-11 SetText — 写 CF_UNICODETEXT (13)" * doctest::test_suite("Clipboard::SetText"))
{
    FakeClipboard cb;
    ClipboardOptions opt;
    opt.retries = 1;

    bool ok = SetText(cb, nullptr, L"Hello 世界", opt);
    CHECK(ok);

    CHECK(cb.openCalls == 1);
    CHECK(cb.emptyCalls == 1);
    CHECK(cb.setDataCalls == 1);
    // CF_UNICODETEXT = 13
    CHECK(cb.setDataArgs[0].first == 13);
}

TEST_CASE("T-CLIP-12 SetText — 空字符串也能写入" * doctest::test_suite("Clipboard::SetText"))
{
    FakeClipboard cb;
    ClipboardOptions opt;
    opt.retries = 1;

    bool ok = SetText(cb, nullptr, L"", opt);
    CHECK(ok);
    CHECK(cb.setDataCalls == 1);
}

TEST_CASE("T-CLIP-13 SetText — Open 失败重试" * doctest::test_suite("Clipboard::SetText"))
{
    FakeClipboard cb;
    cb.SetOpenFailCount(2);
    ClipboardOptions opt;
    opt.retries = 3;
    opt.intervalMs = 1;

    bool ok = SetText(cb, nullptr, L"test", opt);
    CHECK(ok);
    CHECK(cb.openCalls == 3);
}
