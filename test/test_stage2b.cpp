// 阶段 2b 编码 Agent 自己的冒烟用例（Toolbar / Exporter / ImageCodec / Clipboard / SaveDialog）
// 完整覆盖由测试 Agent（test_trae/）负责，这里只做最基本的回归保护。

#include <doctest/doctest.h>

#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

#include "test_util.h"

// ============ Toolbar（N1） ============

#include "ui/Toolbar.h"

using snaplite::capture::Point;
using snaplite::capture::Rect;
using snaplite::capture::Size;
using snaplite::ui::ToolId;

TEST_CASE("Toolbar：默认工具栏 15 项，顺序与置灰项")
{
    const auto items = snaplite::ui::DefaultToolbar();
    REQUIRE(items.size() == snaplite::ui::kDefaultToolbarCount);
    CHECK(snaplite::ui::kDefaultToolbarCount == 15u);

    static const ToolId order[] = {
        ToolId::Rect, ToolId::Ellipse, ToolId::Arrow, ToolId::Pen, ToolId::Text, ToolId::Mosaic,
        ToolId::Sep1, ToolId::Undo, ToolId::Sep2, ToolId::Ocr, ToolId::Qr, ToolId::Sep3,
        ToolId::Save, ToolId::Cancel, ToolId::Copy,
    };
    for (size_t i = 0; i < snaplite::ui::kDefaultToolbarCount; ++i)
        CHECK(items[i].id == order[i]);
    // v1.0.7：默认工具栏不再包含录制入口
    for (const auto& item : items)
        CHECK(item.id != ToolId::Record);

    CHECK(items[6].separator);
    CHECK(items[8].separator);
    CHECK(items[11].separator);

    // 撤销置灰；识别 / 二维码在阶段 4b 起改为可用（stage4b P3）
    for (size_t i = 0; i < items.size(); ++i)
    {
        const bool greyed = items[i].id == ToolId::Undo;
        CHECK(items[i].enabled == !greyed);
    }
    CHECK(std::wstring(items[12].tooltip) == L"保存 (Ctrl+S)");
    CHECK(std::wstring(items[snaplite::ui::kDefaultToolbarCount - 1].tooltip) ==
          L"复制到剪贴板 (Enter / Ctrl+C / 双击选区)");
}

TEST_CASE("Toolbar：尺寸公式与 DPI 缩放")
{
    const auto items = snaplite::ui::DefaultToolbar();
    using namespace snaplite::ui;

    // 2*4 + 12*32 + 3*9 + 2*14 = 447；高 = 2*4 + 32 = 40
    CHECK(ToolbarSize(items, ToolbarMetrics{}).w == 447);
    CHECK(ToolbarSize(items, ToolbarMetrics{}).h == 40);

    const ToolbarMetrics at96 = ScaleMetrics(96);
    CHECK(at96.button == 32);
    CHECK(at96.sepWidth == 9);
    CHECK(at96.padding == 4);
    CHECK(at96.gap == 2);

    const ToolbarMetrics at144 = ScaleMetrics(144);
    CHECK(at144.button == 48);
    CHECK(at144.sepWidth == 14);   // 13.5 → 14
    CHECK(at144.padding == 6);
    CHECK(at144.gap == 3);

    const ToolbarMetrics at120 = ScaleMetrics(120);
    CHECK(at120.sepWidth == 11);   // 11.25 → 11
    CHECK(at120.gap == 3);         // 2.5 → 3
}

TEST_CASE("Toolbar：三种位置与左右钳制")
{
    using namespace snaplite::ui;
    const Rect work{0, 0, 1920, 1040};
    const Size bar{447, 40};

    // 下方放得下：右对齐选区右下
    ToolbarLayout l = PlaceToolbar(Rect{400, 200, 500, 200}, bar, work);
    CHECK(l.rect.x == 900 - 447);
    CHECK(l.rect.y == 408);
    CHECK(l.rect.w == 447);
    CHECK(l.rect.h == 40);
    CHECK(l.place == ToolbarPlace::BelowOutside);

    // 刚好贴到工作区底部：仍算放得下
    l = PlaceToolbar(Rect{100, 592, 300, 400}, bar, work);   // 992 + 40 = 1032 ≤ 1040
    CHECK(l.place == ToolbarPlace::BelowOutside);

    // 底部超出 → 上方外侧（左边越界同时被钳到 0）
    l = PlaceToolbar(Rect{100, 600, 300, 400}, bar, work);
    CHECK(l.rect.x == 0);
    CHECK(l.rect.y == 552);
    CHECK(l.place == ToolbarPlace::AboveOutside);

    // 选区右边缘没到工作区右边：不钳制
    l = PlaceToolbar(Rect{1800, 200, 100, 100}, bar, work);
    CHECK(l.rect.x == 1900 - 447);
    // 贴右边缘：钳制在工作区内
    l = PlaceToolbar(Rect{1800, 200, 120, 100}, bar, work);
    CHECK(l.rect.x == 1920 - 447);

    // 上方也放不下 → 选区内侧右下
    l = PlaceToolbar(Rect{100, 10, 300, 1000}, bar, work);
    CHECK(l.rect.x == 0);
    CHECK(l.rect.y == 1010 - 40 - 8);
    CHECK(l.place == ToolbarPlace::InsideBottom);

    // 负坐标副屏
    const Rect leftWork{-1920, 0, 1920, 1040};
    l = PlaceToolbar(Rect{-1000, 500, 300, 300}, bar, leftWork);
    CHECK(l.rect.x == -1000 + 300 - 447);
    l = PlaceToolbar(Rect{-1910, 500, 300, 300}, bar, leftWork);
    CHECK(l.rect.x == -1920);
}

TEST_CASE("Toolbar：命中按钮、分隔线、空白与外部")
{
    using namespace snaplite::ui;
    const auto items = DefaultToolbar();
    const ToolbarMetrics m{};
    const ToolbarLayout layout{Rect{100, 500, 447, 40}, ToolbarPlace::BelowOutside};

    int offset = m.padding;
    int buttons = 0;
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (!items[i].separator)
        {
            const Point center{layout.rect.x + offset + m.button / 2, layout.rect.y + m.padding + m.button / 2};
            CHECK(ToolbarHitTest(layout, items, m, center) == static_cast<int>(i));
            ++buttons;
        }
        else
        {
            // 分隔线中心点
            const Point mid{layout.rect.x + offset + m.sepWidth / 2, layout.rect.y + 20};
            CHECK(ToolbarHitTest(layout, items, m, mid) == -1);
        }
        offset += (items[i].separator ? m.sepWidth : m.button) + m.gap;
    }
    CHECK(buttons == 12);

    // 内边距、工具栏外
    CHECK(ToolbarHitTest(layout, items, m, Point{100, 500}) == -1);
    CHECK(ToolbarHitTest(layout, items, m, Point{99, 520}) == -1);
    CHECK(ToolbarHitTest(layout, items, m, Point{100, 541}) == -1);
    CHECK(ToolbarHitTest(layout, items, m, Point{600, 520}) == -1);
}

// ============ Exporter（N2） ============

#include "annotate/Exporter.h"

TEST_CASE("Exporter：ComposeSelection 等于 Crop，Alpha 一律 0xFF")
{
    using snaplite::capture::Image;
    Image img = Image::Create(6, 5);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 6; ++x)
        {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = static_cast<uint8_t>(x);
            p[1] = static_cast<uint8_t>(y);
            p[2] = 0x40;
            p[3] = static_cast<uint8_t>(x * 40);   // Alpha 各不相同，还有 0
        }

    Image out = snaplite::annotate::ComposeSelection(img, Rect{2, 1, 3, 3});
    REQUIRE(out.width == 3);
    REQUIRE(out.height == 3);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x)
            CHECK(out.At(x, y) == (img.At(2 + x, 1 + y) | 0xFF000000u));

    // 选区越界部分被裁掉；完全越界返回空图
    const Image part = snaplite::annotate::ComposeSelection(img, Rect{4, 4, 10, 10});
    CHECK(part.width == 2);
    CHECK(part.height == 1);
    CHECK(part.At(1, 0) == (img.At(5, 4) | 0xFF000000u));
    CHECK(snaplite::annotate::ComposeSelection(img, Rect{50, 50, 4, 4}).Empty());
}

// ============ ImageCodec（N3） ============

#include <wincodec.h>

#include "util/ImageCodec.h"

namespace {

constexpr GUID kTestClsidWicFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
constexpr IID kTestIidWicFactory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
constexpr GUID kTestFormatBgra = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f}};

// 用 WIC 独立解码一遍，核对尺寸和像素（调用方需已初始化 COM）
bool Decode(const std::vector<uint8_t>& data, snaplite::capture::Image& out)
{
    IWICImagingFactory* factory = nullptr;
    IStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    bool ok = false;
    HRESULT hr = CoCreateInstance(kTestClsidWicFactory, nullptr, CLSCTX_INPROC_SERVER, kTestIidWicFactory,
                                  reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(hr))
        hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    if (SUCCEEDED(hr))
        hr = stream->Write(data.data(), static_cast<ULONG>(data.size()), nullptr);
    if (SUCCEEDED(hr))
    {
        LARGE_INTEGER zero{};
        hr = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    }
    if (SUCCEEDED(hr))
        hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(hr))
        hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr))
        hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr))
        hr = converter->Initialize(frame, kTestFormatBgra, WICBitmapDitherTypeNone, nullptr, 0.0,
                                  WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr))
    {
        UINT w = 0, h = 0;
        hr = converter->GetSize(&w, &h);
        if (SUCCEEDED(hr) && w > 0 && h > 0)
        {
            out = snaplite::capture::Image::Create(static_cast<int>(w), static_cast<int>(h));
            hr = converter->CopyPixels(nullptr, static_cast<UINT>(out.stride),
                                      static_cast<UINT>(out.pixels.size()), out.pixels.data());
            ok = SUCCEEDED(hr);
        }
    }
    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return ok;
}

snaplite::capture::Image MakePattern(int w, int h)
{
    snaplite::capture::Image img = snaplite::capture::Image::Create(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = static_cast<uint8_t>(x * 7 + 1);
            p[1] = static_cast<uint8_t>(y * 5 + 2);
            p[2] = static_cast<uint8_t>(x * y + 200);
            p[3] = 0xFF;
        }
    return img;
}

struct ComInit
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~ComInit() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

} // namespace

TEST_CASE("ImageCodec：PNG 编码后能解码回同尺寸同像素")
{
    ComInit com;
    REQUIRE(SUCCEEDED(com.hr));
    using namespace snaplite::util;

    auto img = MakePattern(17, 9);
    std::vector<uint8_t> png;
    std::wstring error = L"未清空";
    REQUIRE(EncodeImage(img, ImageFormat::Png, png, &error));
    CHECK(error.empty());
    REQUIRE(png.size() > 8);
    CHECK(png[0] == 0x89);
    CHECK(png[1] == 'P');
    CHECK(png[2] == 'N');
    CHECK(png[3] == 'G');

    snaplite::capture::Image decoded;
    REQUIRE(Decode(png, decoded));
    CHECK(decoded.width == 17);
    CHECK(decoded.height == 9);
    bool same = decoded.width == 17 && decoded.height == 9;
    for (int y = 0; same && y < 9; ++y)
        for (int x = 0; same && x < 17; ++x)
            same = decoded.At(x, y) == img.At(x, y);
    CHECK(same);
}

TEST_CASE("ImageCodec：JPEG 编码成功、尺寸一致；空图失败并写 error")
{
    ComInit com;
    REQUIRE(SUCCEEDED(com.hr));
    using namespace snaplite::util;

    auto img = MakePattern(20, 12);
    std::vector<uint8_t> jpg;
    std::wstring error;
    const bool jpegOk = EncodeImage(img, ImageFormat::Jpeg, jpg, &error);
    INFO(std::string(error.begin(), error.end()));
    REQUIRE(jpegOk);
    CHECK(error.empty());
    REQUIRE(jpg.size() > 4);
    CHECK(jpg[0] == 0xFF);
    CHECK(jpg[1] == 0xD8);   // SOI

    snaplite::capture::Image decoded;
    REQUIRE(Decode(jpg, decoded));
    CHECK(decoded.width == 20);
    CHECK(decoded.height == 12);

    error.clear();
    CHECK_FALSE(EncodeImage(snaplite::capture::Image{}, ImageFormat::Png, jpg, &error));
    CHECK_FALSE(error.empty());
    CHECK(jpg.empty());
}

TEST_CASE("ImageCodec：SaveImageFile 写临时目录、无 .tmp 残留、覆盖已有文件")
{
    ComInit com;
    REQUIRE(SUCCEEDED(com.hr));
    using namespace snaplite::util;

    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring dir = std::wstring(temp) + L"SnapLite_UT_stage2b_codec_" + std::to_wstring(GetCurrentProcessId());
    testutil::DeleteTree(dir);
    REQUIRE(CreateDirectoryW(dir.c_str(), nullptr) != 0);

    const std::wstring path = dir + L"\\shot.png";
    const std::wstring tmp = path + L".tmp";
    std::wstring error;
    bool ok = SaveImageFile(MakePattern(8, 6), ImageFormat::Png, path, &error);
    CHECK(ok);
    CHECK(error.empty());
    CHECK(GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW(tmp.c_str()) == INVALID_FILE_ATTRIBUTES);

    // 覆盖已有文件（先放一个别的文件，连 .tmp 也预先占位）
    testutil::WriteText(path, "old");
    testutil::WriteText(tmp, "stale");
    error.clear();
    CHECK(SaveImageFile(MakePattern(4, 4), ImageFormat::Jpeg, dir + L"\\shot.jpg", &error));
    CHECK(SaveImageFile(MakePattern(4, 3), ImageFormat::Png, path, &error));
    CHECK(GetFileAttributesW(tmp.c_str()) == INVALID_FILE_ATTRIBUTES);
    LARGE_INTEGER size{};
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    GetFileSizeEx(h, &size);
    CloseHandle(h);
    CHECK(size.QuadPart > 100);   // 不再是 3 字节的旧文件

    // 目录不存在：返回 false，error 非空
    error.clear();
    CHECK_FALSE(SaveImageFile(MakePattern(4, 4), ImageFormat::Png,
                              dir + L"\\no_such_dir\\a.png", &error));
    CHECK_FALSE(error.empty());

    testutil::DeleteTree(dir);
    CHECK(GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES);
}

TEST_CASE("ImageCodec：FormatFromPath 大小写与非法扩展名")
{
    using namespace snaplite::util;
    ImageFormat fmt = ImageFormat::Jpeg;
    CHECK(FormatFromPath(L"C:\\a\\b.PNG", fmt));
    CHECK(fmt == ImageFormat::Png);
    CHECK(FormatFromPath(L"b.jpeg", fmt));
    CHECK(fmt == ImageFormat::Jpeg);
    CHECK(FormatFromPath(L"b.JPG", fmt));
    CHECK(fmt == ImageFormat::Jpeg);
    CHECK_FALSE(FormatFromPath(L"b.bmp", fmt));
    CHECK_FALSE(FormatFromPath(L"png", fmt));
    CHECK_FALSE(FormatFromPath(L"dir.png\\name", fmt));
}

// ============ Clipboard（N4） ============

#include "util/Clipboard.h"

namespace {

constexpr UINT kFakePngFormat = 0xC001;

// 假剪贴板：记录调用次数和数据；可以设定前 N 次 Open 失败，或指定某种格式 SetData 失败
struct FakeClipboard : snaplite::util::IClipboard
{
    int openFailures = 0;
    int opens = 0;
    int closes = 0;
    bool isOpen = false;
    UINT failFormat = 0;
    std::vector<UINT> formats;
    std::vector<std::vector<uint8_t>> blobs;

    bool Open(HWND) override
    {
        ++opens;
        if (openFailures > 0)
        {
            --openFailures;
            return false;
        }
        isOpen = true;
        return true;
    }
    void Close() override { ++closes; isOpen = false; }
    bool Empty() override { return true; }
    bool SetData(UINT format, HGLOBAL data) override
    {
        if (format == failFormat)
            return false;   // 失败：不接管所有权
        // 模拟剪贴板接管：拷出数据后释放
        const SIZE_T size = GlobalSize(data);
        const void* p = GlobalLock(data);
        blobs.emplace_back();
        if (p)
        {
            blobs.back().assign(static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + size);
            GlobalUnlock(data);
        }
        GlobalFree(data);
        formats.push_back(format);
        return true;
    }
    UINT RegisterFormat(const wchar_t*) override { return kFakePngFormat; }
};

} // namespace

TEST_CASE("Clipboard：MakeDibV5 头字段与像素顺序")
{
    using namespace snaplite::util;
    auto img = MakePattern(3, 2);
    const std::vector<uint8_t> dib = MakeDibV5(img);
    REQUIRE(dib.size() == sizeof(BITMAPV5HEADER) + 3 * 2 * 4);

    BITMAPV5HEADER h{};
    std::memcpy(&h, dib.data(), sizeof(h));
    CHECK(h.bV5Size == sizeof(BITMAPV5HEADER));
    CHECK(h.bV5Width == 3);
    CHECK(h.bV5Height == 2);
    CHECK(h.bV5Planes == 1);
    CHECK(h.bV5BitCount == 32);
    CHECK(h.bV5Compression == BI_BITFIELDS);
    CHECK(h.bV5RedMask == 0x00FF0000);
    CHECK(h.bV5GreenMask == 0x0000FF00);
    CHECK(h.bV5BlueMask == 0x000000FF);
    CHECK(h.bV5AlphaMask == 0xFF000000);

    // 自下而上：数据区第 1 行是图像的最后一行；每像素按 B,G,R,A 存放
    const uint8_t* bits = dib.data() + sizeof(BITMAPV5HEADER);
    for (int row = 0; row < 2; ++row)
        for (int x = 0; x < 3; ++x)
        {
            const uint8_t* p = bits + row * 12 + x * 4;
            CHECK(p[0] == static_cast<uint8_t>(x * 7 + 1));
            CHECK(p[1] == static_cast<uint8_t>((1 - row) * 5 + 2));
            CHECK(p[3] == 0xFF);
        }

    CHECK(MakeDibV5(snaplite::capture::Image{}).empty());
}

TEST_CASE("Clipboard：Open 失败 2 次后成功，写入 CF_DIBV5 和 PNG 各一次")
{
    using namespace snaplite::util;
    FakeClipboard cb;
    cb.openFailures = 2;
    std::wstring error = L"x";
    CHECK(SetImage(cb, nullptr, MakePattern(4, 3), ClipboardOptions{3, 0}, &error));
    CHECK(error.empty());
    CHECK(cb.opens == 3);
    CHECK(cb.formats.size() == 2);
    REQUIRE(cb.formats.size() == 2);
    CHECK(cb.formats[0] == CF_DIBV5);
    CHECK(cb.formats[1] == kFakePngFormat);
    // DIB 内容与 MakeDibV5 一致；PNG 以文件头开始
    CHECK(cb.blobs[0] == MakeDibV5(MakePattern(4, 3)));
    CHECK(cb.blobs[1].size() > 8);
    CHECK(cb.blobs[1][1] == 'P');
    CHECK_FALSE(cb.isOpen);
}

TEST_CASE("Clipboard：Open 一直失败 → false、不写数据；重试次数可调")
{
    using namespace snaplite::util;
    FakeClipboard cb;
    cb.openFailures = 100;
    std::wstring error;
    CHECK_FALSE(SetImage(cb, nullptr, MakePattern(4, 3), ClipboardOptions{3, 0}, &error));
    CHECK(cb.opens == 3);
    CHECK(cb.formats.empty());
    CHECK_FALSE(error.empty());
    CHECK_FALSE(cb.isOpen);

    cb.openFailures = 100;
    cb.opens = 0;
    CHECK_FALSE(SetImage(cb, nullptr, MakePattern(4, 3), ClipboardOptions{5, 0}, &error));
    CHECK(cb.opens == 5);

    // SetData 失败：返回 false，不留下半份图片
    FakeClipboard failing;
    failing.failFormat = kFakePngFormat;
    CHECK_FALSE(SetImage(failing, nullptr, MakePattern(4, 3), ClipboardOptions{3, 0}, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(failing.isOpen);

    // 空图：不打开剪贴板
    CHECK_FALSE(SetImage(cb, nullptr, snaplite::capture::Image{}, ClipboardOptions{3, 0}, &error));
    CHECK(cb.opens == 5);
}

TEST_CASE("Clipboard：SetText 写 CF_UNICODETEXT（含结尾零）")
{
    using namespace snaplite::util;
    FakeClipboard cb;
    CHECK(SetText(cb, nullptr, L"abc", ClipboardOptions{3, 0}));
    REQUIRE(cb.formats.size() == 1);
    CHECK(cb.formats[0] == CF_UNICODETEXT);
    REQUIRE(cb.blobs[0].size() == 8);
    CHECK(std::memcmp(cb.blobs[0].data(), L"abc", 8) == 0);
    CHECK(cb.closes == 1);
}

// ============ SaveDialog（N5） ============

#include "util/Paths.h"
#include "util/SaveDialog.h"

TEST_CASE("SaveDialog：默认保存目录为 图片\\截图，自动创建，失败退回图片根")
{
    using namespace snaplite::util;
    using namespace snaplite::paths;
    wchar_t tmp[MAX_PATH]{};
    REQUIRE(GetTempPathW(MAX_PATH, tmp) > 0);
    const std::wstring base = std::wstring(tmp) + L"SnapLiteSaveDialogTest_" + std::to_wstring(GetCurrentProcessId());
    std::error_code ec;
    std::filesystem::remove_all(base, ec);

    struct ResetPicturesDir
    {
        ~ResetPicturesDir() { SetPicturesDirForTest(L""); }
    } reset;

    // 1. 图片根目录不存在时自动创建「截图」子目录
    const std::wstring root = base + L"\\pics";
    const std::wstring shots = root + L"\\截图";
    SetPicturesDirForTest(root);
    CHECK(DefaultSaveFolder() == shots);
    CHECK(FileExists(shots));

    // 2. 「截图」被同名文件占用导致创建失败：退回图片根目录
    const std::wstring root2 = base + L"\\pics2";
    REQUIRE(EnsureDir(root2));
    const std::wstring blocked = root2 + L"\\截图";
    HANDLE h = CreateFileW(blocked.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    CloseHandle(h);
    SetPicturesDirForTest(root2);
    CHECK(DefaultSaveFolder() == root2);

    // 3. 根目录末尾带分隔符也能正确拼接
    SetPicturesDirForTest(root + L"\\");
    CHECK(DefaultSaveFolder() == shots);

    std::filesystem::remove_all(base, ec);
}

TEST_CASE("SaveDialog：默认文件名与文件名合法性")
{
    using namespace snaplite::util;
    SYSTEMTIME t{};
    t.wYear = 2026; t.wMonth = 12; t.wDay = 9; t.wHour = 8; t.wMinute = 5; t.wSecond = 3;
    CHECK(DefaultSaveName(t) == L"SnapLite_20261209_080503.png");
    t.wMonth = 1; t.wDay = 2; t.wHour = 0; t.wMinute = 0; t.wSecond = 0;
    CHECK(DefaultSaveName(t) == L"SnapLite_20260102_000000.png");

    // 9 个非法字符
    for (const wchar_t* bad : {L"a\\b", L"a/b", L"a:b", L"a*b", L"a?b", L"a\"b", L"a<b", L"a>b", L"a|b"})
        CHECK_FALSE(IsValidFileName(bad));
    // 控制字符、空串、空白、只有扩展名
    CHECK_FALSE(IsValidFileName(std::wstring(L"a") + wchar_t(0x01) + L"b"));
    CHECK_FALSE(IsValidFileName(std::wstring(L"a\tb")));
    CHECK_FALSE(IsValidFileName(L""));
    CHECK_FALSE(IsValidFileName(L"   "));
    CHECK_FALSE(IsValidFileName(L"\u3000"));
    CHECK_FALSE(IsValidFileName(L"\u3000.png"));
    CHECK_FALSE(IsValidFileName(L".png"));
    CHECK_FALSE(IsValidFileName(L"."));
    // 保留名
    CHECK_FALSE(IsValidFileName(L"CON"));
    CHECK_FALSE(IsValidFileName(L"con.png"));
    CHECK_FALSE(IsValidFileName(L"COM1.jpg"));
    CHECK_FALSE(IsValidFileName(L"LPT9"));
    CHECK_FALSE(IsValidFileName(L"nul.tar.gz"));
    CHECK_FALSE(IsValidFileName(L"PRN"));
    CHECK_FALSE(IsValidFileName(L"AUX.a"));
    CHECK_FALSE(IsValidFileName(L"NUL"));
    // 正常名字
    CHECK(IsValidFileName(L"SnapLite_20261209_080503.png"));
    CHECK(IsValidFileName(L"截图 2026.png"));
    CHECK(IsValidFileName(L"console.png"));     // 只是包含保留名，不是保留名
    CHECK(IsValidFileName(L"COM10.txt"));
    CHECK(IsValidFileName(L"COM1a.txt"));
}

// ============ ToolbarView（N6） ============

#include <d2d1.h>

#include "ui/D2D.h"
#include "ui/ToolbarView.h"

namespace {

// 离屏画布：把工具栏画进内存位图后读像素（不创建窗口，不遮挡桌面）
struct OffscreenCanvas
{
    static constexpr int kW = 760;
    static constexpr int kH = 110;

    HDC hdc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ old = nullptr;
    uint32_t* bits = nullptr;   // BGRA，自上而下，行宽 kW

    OffscreenCanvas()
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = kW;
        info.bmiHeader.biHeight = -kH;   // 负数 = 自上而下
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* data = nullptr;
        bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        bits = static_cast<uint32_t*>(data);
        hdc = CreateCompatibleDC(nullptr);
        old = SelectObject(hdc, bitmap);
    }
    ~OffscreenCanvas()
    {
        if (hdc && old)
            SelectObject(hdc, old);
        if (bitmap)
            DeleteObject(bitmap);
        if (hdc)
            DeleteDC(hdc);
    }
};

// 在 (x,y) 处按 DPI 缩放画一条工具栏，返回 D2D 渲染是否成功
bool PaintToolbar(snaplite::ui::ToolbarView& view, snaplite::ui::D2DContext& d2d, OffscreenCanvas& canvas,
                  unsigned dpi, int hoverIndex, Rect& barOut)
{
    D2D1_RENDER_TARGET_PROPERTIES props{};
    props.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    props.dpiX = 96.0f;
    props.dpiY = 96.0f;

    ID2D1DCRenderTarget* target = nullptr;
    if (FAILED(d2d.Factory()->CreateDCRenderTarget(&props, &target)) || !target)
        return false;
    const RECT rc{0, 0, OffscreenCanvas::kW, OffscreenCanvas::kH};
    bool ok = SUCCEEDED(target->BindDC(canvas.hdc, &rc));
    if (ok)
    {
        const auto items = snaplite::ui::DefaultToolbar();
        const auto metrics = snaplite::ui::ScaleMetrics(dpi);
        const Rect bar{16, 16, snaplite::ui::ToolbarSize(items, metrics).w, snaplite::ui::ToolbarSize(items, metrics).h};
        barOut = bar;
        target->BeginDraw();
        target->Clear(D2D1_COLOR_F{1.0f, 1.0f, 1.0f, 1.0f});
        view.Draw(d2d, target, items, metrics, bar, dpi / 96.0, hoverIndex);
        ok = SUCCEEDED(target->EndDraw());
    }
    target->Release();
    return ok;
}

// 取 (x,y) 的颜色，按 0xRRGGBB 返回
uint32_t Pixel(const OffscreenCanvas& c, int x, int y)
{
    // 小端机器上读出的 32 位值本身就是 0xAARRGGBB，去掉 Alpha 即可
    return c.bits[y * OffscreenCanvas::kW + x] & 0x00FFFFFF;
}

// 矩形内红色通道低于 250 的像素数（即「画了东西」的像素）
int CountInk(const OffscreenCanvas& c, int x0, int y0, int w, int h)
{
    int n = 0;
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x)
            if (((Pixel(c, x, y) >> 16) & 0xFF) < 250)
                ++n;
    return n;
}

} // namespace

TEST_CASE("ToolbarView：离屏绘制，12 个图标、分隔线、悬停底色、阴影都有像素")
{
    ComInit com;
    REQUIRE(SUCCEEDED(com.hr));
    using namespace snaplite::ui;

    snaplite::ui::D2DContext d2d;
    REQUIRE(d2d.Initialize());
    OffscreenCanvas canvas;
    REQUIRE(canvas.bits != nullptr);

    ToolbarView view;
    Rect bar{};
    REQUIRE(PaintToolbar(view, d2d, canvas, 96, -1, bar));
    CHECK(bar.w == 447);
    CHECK(bar.h == 40);

    const auto items = DefaultToolbar();
    const auto metrics = ScaleMetrics(96);
    const ToolbarLayout layout = PlaceToolbar(Rect{0, 0, 10, 10}, ToolbarSize(items, metrics), Rect{0, 0, 10000, 10000});
    (void)layout;
    int offset = 4;
    int buttons = 0;
    int inkAt96 = 0;
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (items[i].separator)
        {
            // 分隔线：线所在的那一列不是纯白；线高 20，工具栏上下各留白
            const int x = bar.x + offset + 4;
            CHECK((Pixel(canvas, x, bar.y + bar.h / 2) & 0xFF) < 250);
            CHECK(Pixel(canvas, x, bar.y + 2) == 0xFFFFFF);
        }
        else
        {
            // 每个按钮里都有图标像素：可用的为深色，置灰的为浅灰，但都不是纯白
            const int drawn = CountInk(canvas, bar.x + offset, bar.y + 4, 32, 32);
            CHECK(drawn > 8);
            CHECK(drawn < 32 * 32 / 2);
            if (i == 0)
                inkAt96 = drawn;
            ++buttons;
        }
        offset += (items[i].separator ? 9 : 32) + 2;
    }
    CHECK(buttons == 12);
    CHECK(inkAt96 > 8);
}

TEST_CASE("ToolbarView：悬停底色只出现在可用按钮上；阴影在工具栏下方；图标按 DPI 放大")
{
    ComInit com;
    REQUIRE(SUCCEEDED(com.hr));
    using namespace snaplite::ui;

    snaplite::ui::D2DContext d2d;
    REQUIRE(d2d.Initialize());
    ToolbarView view;
    const auto items = DefaultToolbar();

    int inkAt96 = 0;
    // 96 DPI：悬停在「矩形」（第 0 项，可用）
    {
        OffscreenCanvas canvas;
        REQUIRE(canvas.bits != nullptr);
        Rect bar{};
        REQUIRE(PaintToolbar(view, d2d, canvas, 96, 0, bar));
        // 悬停底色本身不是纯白，统计图标像素时把悬停换到「取消」按钮上
        Rect hoverElsewhere{};
        OffscreenCanvas plain;
        REQUIRE(PaintToolbar(view, d2d, plain, 96, 13, hoverElsewhere));
        inkAt96 = CountInk(plain, bar.x + 4, bar.y + 4, 32, 32);

        // 按钮左上角离图标较远，只可能是悬停底色 #F0F1F4
        const uint32_t corner = Pixel(canvas, bar.x + 4 + 8, bar.y + 4 + 3);
        CHECK(((corner >> 16) & 0xFF) == 240);
        CHECK(((corner >> 8) & 0xFF) == 241);
        // 没有悬停的按钮：左上角是纯白
        CHECK(Pixel(canvas, bar.x + 4 + 34 + 2, bar.y + 4 + 2) == 0xFFFFFF);

        // 阴影：工具栏下缘外是浅灰，再往下回到纯白
        const uint32_t below = Pixel(canvas, bar.x + bar.w / 2, bar.y + bar.h + 2);
        CHECK(((below >> 16) & 0xFF) < 250);
        CHECK(Pixel(canvas, bar.x + bar.w / 2, bar.y + bar.h + 19) == 0xFFFFFF);

        // 「复制」图标是 #4B3FE3：按钮里能找到蓝色明显多于红色的像素
        int copyOffset = 4;
        for (size_t i = 0; i < items.size() && items[i].id != ToolId::Copy; ++i)
            copyOffset += (items[i].separator ? 9 : 32) + 2;
        int blue = 0;
        for (int y = bar.y + 4; y < bar.y + 36; ++y)
            for (int x = bar.x + copyOffset; x < bar.x + copyOffset + 32; ++x)
            {
                const uint32_t rgb = Pixel(canvas, x, y);
                if ((rgb & 0xFF) > ((rgb >> 16) & 0xFF) + 100)
                    ++blue;
            }
        CHECK(blue > 8);
    }

    // 144 DPI：工具栏高 60（48 的按钮 + 上下各 6），图标跟着放大
    {
        OffscreenCanvas canvas;
        REQUIRE(canvas.bits != nullptr);
        Rect bar{};
        REQUIRE(PaintToolbar(view, d2d, canvas, 144, -1, bar));
        CHECK(bar.h == 60);
        const int inkAt144 = CountInk(canvas, bar.x + 6, bar.y + 6, 48, 48);
        CHECK(inkAt144 > inkAt96);
    }

    // 置灰按钮（撤销）悬停时不显示底色
    {
        OffscreenCanvas canvas;
        REQUIRE(canvas.bits != nullptr);
        Rect bar{};
        REQUIRE(PaintToolbar(view, d2d, canvas, 96, 7, bar));
        int undoOffset = 4;
        for (size_t i = 0; i < 7; ++i)
            undoOffset += (items[i].separator ? 9 : 32) + 2;
        CHECK(Pixel(canvas, bar.x + undoOffset + 2, bar.y + 4 + 2) == 0xFFFFFF);
    }
}

// ============ CaptureSession（N7） ============

#include "capture/CaptureSession.h"

TEST_CASE("CaptureSession：Outcome 新增字段默认为空")
{
    snaplite::capture::CaptureSession::Outcome outcome{};
    CHECK(outcome.savedPath.empty());
    CHECK(outcome.error.empty());
    CHECK(outcome.selection.Empty());
    CHECK_FALSE(snaplite::capture::CaptureSession::IsRunning());
}
