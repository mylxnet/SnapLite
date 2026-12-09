// 阶段 2b 测试 —— ImageCodec（T-CODEC）
// 依据：doc/tasks/stage2_interfaces.md 第 10 节
// 覆盖：PNG 编码 + 解码回同尺寸同像素；JPEG 编码成功尺寸一致；
//       SaveImageFile 写临时目录、无 .tmp 残留、覆盖已有文件；
//       不存在的目录返回 false + error；FormatFromPath 大小写 + 非法扩展名

#include <doctest/doctest.h>

#include <windows.h>
#include <wincodec.h>
#include <shlobj.h>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "util/ImageCodec.h"

using namespace snaplite::capture;
using namespace snaplite::util;

// ================= 辅助：创建测试图 + 用 WIC 解码回 =================

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

static Image MakeSolid(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    Image img = Image::Create(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = b; p[1] = g; p[2] = r; p[3] = 0xFF;
        }
    }
    return img;
}

static Image MakeGradient(int w, int h) {
    Image img = Image::Create(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = (uint8_t)(x & 0xFF);
            p[1] = (uint8_t)(y & 0xFF);
            p[2] = (uint8_t)((x + y) & 0xFF);
            p[3] = 0xFF;
        }
    }
    return img;
}

// 用 WIC 解码内存字节回 Image（32bpp BGRA）
static Image DecodeFromMemory(const std::vector<uint8_t>& data) {
    Image result;
    CoInitialize(nullptr);

    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_IWICImagingFactory, (void**)&factory);
    if (FAILED(hr)) { CoUninitialize(); return result; }

    // 用 CreateStreamOnHGlobal 替代 SHCreateMemStream（后者需额外链接 shlwapi）
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, data.size());
    if (!hg) { factory->Release(); CoUninitialize(); return result; }
    void* hgdata = GlobalLock(hg);
    memcpy(hgdata, data.data(), data.size());
    GlobalUnlock(hg);

    IStream* stream = nullptr;
    hr = CreateStreamOnHGlobal(hg, TRUE, &stream);  // TRUE: 关闭时自动释放 hg
    if (FAILED(hr)) { GlobalFree(hg); factory->Release(); CoUninitialize(); return result; }

    IWICBitmapDecoder* decoder = nullptr;
    hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(hr)) {
        IWICBitmapFrameDecode* frame = nullptr;
        hr = decoder->GetFrame(0, &frame);
        if (SUCCEEDED(hr)) {
            UINT w = 0, h = 0;
            frame->GetSize(&w, &h);

            IWICFormatConverter* converter = nullptr;
            factory->CreateFormatConverter(&converter);
            hr = converter->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                       nullptr, 0.0, WICBitmapPaletteTypeCustom);
            if (SUCCEEDED(hr)) {
                result.width = (int)w;
                result.height = (int)h;
                result.stride = (int)(w * 4);
                result.pixels.resize((size_t)result.stride * h);
                converter->CopyPixels(nullptr, (UINT)result.stride, (UINT)result.pixels.size(), result.pixels.data());
                converter->Release();
            }
            frame->Release();
        }
        decoder->Release();
    }
    stream->Release();
    factory->Release();
    CoUninitialize();
    return result;
}

// 创建一个唯一临时目录
static std::wstring MakeTempDir() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    wchar_t dir[MAX_PATH];
    // 生成唯一临时目录名
    unsigned int r = (unsigned int)GetTickCount();
    swprintf(dir, L"%ssnaplite_codec_test_%u", tmp, r);
    CreateDirectoryW(dir, nullptr);
    return dir;
}

// ================= PNG 编码 =================

TEST_CASE("T-CODEC-01 PNG 编码 + 解码 — 同尺寸同像素（纯色）" * doctest::test_suite("ImageCodec::PNG"))
{
    Image src = MakeSolid(20, 30, 0xFF, 0x80, 0x00);  // 纯橙色
    std::vector<uint8_t> encoded;
    std::wstring err;
    bool ok = EncodeImage(src, ImageFormat::Png, encoded, &err);
    CHECK(ok == true);
    CHECK(encoded.size() > 0);

    Image decoded = DecodeFromMemory(encoded);
    CHECK(decoded.width  == src.width);
    CHECK(decoded.height == src.height);
    CHECK(decoded.Empty() == false);

    // PNG 无损 → 像素完全一致
    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            uint32_t expected = src.At(x, y);
            uint32_t actual   = decoded.At(x, y);
            CHECK(expected == actual);
        }
    }
}

TEST_CASE("T-CODEC-02 PNG 编码 — 渐变图无损" * doctest::test_suite("ImageCodec::PNG"))
{
    Image src = MakeGradient(50, 40);
    std::vector<uint8_t> encoded;
    std::wstring err;
    bool ok = EncodeImage(src, ImageFormat::Png, encoded, &err);
    CHECK(ok);

    Image decoded = DecodeFromMemory(encoded);
    REQUIRE(decoded.width == src.width);
    REQUIRE(decoded.height == src.height);

    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            CHECK(src.At(x, y) == decoded.At(x, y));
        }
    }
}

TEST_CASE("T-CODEC-03 PNG 编码 — 小图 1×1" * doctest::test_suite("ImageCodec::PNG"))
{
    Image src = MakeSolid(1, 1, 0x12, 0x34, 0x56);
    std::vector<uint8_t> encoded;
    std::wstring err;
    bool ok = EncodeImage(src, ImageFormat::Png, encoded, &err);
    CHECK(ok);

    Image decoded = DecodeFromMemory(encoded);
    CHECK(decoded.width == 1);
    CHECK(decoded.height == 1);
    CHECK(src.At(0, 0) == decoded.At(0, 0));
}

// ================= JPEG 编码 =================

TEST_CASE("T-CODEC-04 JPEG 编码成功 — 尺寸一致" * doctest::test_suite("ImageCodec::JPEG"))
{
    Image src = MakeSolid(60, 45, 0xFF, 0x00, 0x00);
    std::vector<uint8_t> encoded;
    std::wstring err;
    bool ok = EncodeImage(src, ImageFormat::Jpeg, encoded, &err);
    CHECK(ok);
    CHECK(encoded.size() > 0);

    Image decoded = DecodeFromMemory(encoded);
    CHECK(decoded.width  == src.width);
    CHECK(decoded.height == src.height);
}

TEST_CASE("T-CODEC-05 JPEG 编码 — JPEG 能成功输出非空数据（压缩率因图像而异，不做尺寸假设）" * doctest::test_suite("ImageCodec::JPEG"))
{
    Image src = MakeGradient(100, 80);
    std::vector<uint8_t> png_data, jpg_data;
    std::wstring err;

    CHECK(EncodeImage(src, ImageFormat::Png,  png_data, &err));
    CHECK(EncodeImage(src, ImageFormat::Jpeg, jpg_data, &err));

    // 两种编码都应产生 >0 字节
    CHECK(png_data.size() > 0);
    CHECK(jpg_data.size() > 0);
    // JPEG 输出至少应该是非零的（不要求一定比 PNG 小：对某些高频细节图 PNG deflate 可能反而更紧凑）
}

// ================= SaveImageFile =================

TEST_CASE("T-CODEC-06 SaveImageFile — 正常写临时目录、PNG" * doctest::test_suite("ImageCodec::SaveImageFile"))
{
    Image src = MakeSolid(20, 20, 0xAA, 0xBB, 0xCC);
    std::wstring dir = MakeTempDir();
    std::wstring path = dir + L"\\test.png";
    std::wstring err;

    bool ok = SaveImageFile(src, ImageFormat::Png, path, &err);
    CHECK(ok);
    CHECK(err.empty());

    // 文件应该存在且大小 > 0
    WIN32_FILE_ATTRIBUTE_DATA fad;
    CHECK(GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad));
    CHECK(fad.nFileSizeLow > 0);

    // 不应有 .tmp 残留
    std::wstring tmp = path + L".tmp";
    CHECK(GetFileAttributesW(tmp.c_str()) == INVALID_FILE_ATTRIBUTES);

    // 清理
    DeleteFileW(path.c_str());
    RemoveDirectoryW(dir.c_str());
}

TEST_CASE("T-CODEC-07 SaveImageFile — 覆盖已有文件" * doctest::test_suite("ImageCodec::SaveImageFile"))
{
    Image src1 = MakeSolid(20, 20, 0xFF, 0x00, 0x00);
    Image src2 = MakeSolid(20, 20, 0x00, 0x00, 0xFF);  // 不同颜色
    std::wstring dir = MakeTempDir();
    std::wstring path = dir + L"\\override.png";
    std::wstring err;

    // 第一次写
    CHECK(SaveImageFile(src1, ImageFormat::Png, path, &err));

    // 第二次覆盖
    CHECK(SaveImageFile(src2, ImageFormat::Png, path, &err));

    // 读回应该是 src2 的内容
    std::vector<uint8_t> file_data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    DWORD sz = GetFileSize(h, nullptr);
    file_data.resize(sz);
    DWORD read = 0;
    ReadFile(h, file_data.data(), sz, &read, nullptr);
    CloseHandle(h);

    Image decoded = DecodeFromMemory(file_data);
    CHECK(decoded.At(0, 0) == src2.At(0, 0));  // 应该是蓝色（B通道=0xFF）

    // 清理
    DeleteFileW(path.c_str());
    RemoveDirectoryW(dir.c_str());
}

TEST_CASE("T-CODEC-08 SaveImageFile — 不存在的目录返回 false + error 非空" * doctest::test_suite("ImageCodec::SaveImageFile"))
{
    Image src = MakeSolid(10, 10, 0x11, 0x22, 0x33);
    std::wstring path = L"C:\\This\\Definitely\\DoesNotExist\\snaplite_test_xxyy.png";
    std::wstring err;

    bool ok = SaveImageFile(src, ImageFormat::Png, path, &err);
    CHECK(ok == false);
    CHECK(err.empty() == false);  // error 必须有内容
}

TEST_CASE("T-CODEC-09 SaveImageFile — JPEG 也能正常写" * doctest::test_suite("ImageCodec::SaveImageFile"))
{
    Image src = MakeSolid(30, 25, 0xCC, 0xDD, 0xEE);
    std::wstring dir = MakeTempDir();
    std::wstring path = dir + L"\\test.jpg";
    std::wstring err;

    bool ok = SaveImageFile(src, ImageFormat::Jpeg, path, &err);
    CHECK(ok);

    WIN32_FILE_ATTRIBUTE_DATA fad;
    CHECK(GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad));
    CHECK(fad.nFileSizeLow > 0);

    // 读回尺寸应一致
    std::vector<uint8_t> file_data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD sz = GetFileSize(h, nullptr);
    file_data.resize(sz);
    DWORD read = 0;
    ReadFile(h, file_data.data(), sz, &read, nullptr);
    CloseHandle(h);

    Image decoded = DecodeFromMemory(file_data);
    CHECK(decoded.width  == src.width);
    CHECK(decoded.height == src.height);

    DeleteFileW(path.c_str());
    RemoveDirectoryW(dir.c_str());
}

// ================= FormatFromPath =================

TEST_CASE("T-CODEC-10 FormatFromPath — .png 大小写不敏感" * doctest::test_suite("ImageCodec::FormatFromPath"))
{
    ImageFormat fmt;
    CHECK(FormatFromPath(L"file.png", fmt));   CHECK(fmt == ImageFormat::Png);
    CHECK(FormatFromPath(L"file.PNG", fmt));   CHECK(fmt == ImageFormat::Png);
    CHECK(FormatFromPath(L"file.Png", fmt));   CHECK(fmt == ImageFormat::Png);
    CHECK(FormatFromPath(L"file.pNg", fmt));   CHECK(fmt == ImageFormat::Png);
}

TEST_CASE("T-CODEC-11 FormatFromPath — .jpg / .jpeg 大小写不敏感" * doctest::test_suite("ImageCodec::FormatFromPath"))
{
    ImageFormat fmt;
    CHECK(FormatFromPath(L"file.jpg", fmt));    CHECK(fmt == ImageFormat::Jpeg);
    CHECK(FormatFromPath(L"file.JPG", fmt));    CHECK(fmt == ImageFormat::Jpeg);
    CHECK(FormatFromPath(L"file.jpeg", fmt));   CHECK(fmt == ImageFormat::Jpeg);
    CHECK(FormatFromPath(L"file.JPEG", fmt));   CHECK(fmt == ImageFormat::Jpeg);
    CHECK(FormatFromPath(L"file.Jpeg", fmt));   CHECK(fmt == ImageFormat::Jpeg);
}

TEST_CASE("T-CODEC-12 FormatFromPath — 非法扩展名返回 false" * doctest::test_suite("ImageCodec::FormatFromPath"))
{
    ImageFormat fmt;
    CHECK(FormatFromPath(L"file.bmp", fmt) == false);
    CHECK(FormatFromPath(L"file.gif", fmt) == false);
    CHECK(FormatFromPath(L"file.webp", fmt) == false);
    CHECK(FormatFromPath(L"file.tga", fmt) == false);
    CHECK(FormatFromPath(L"file", fmt) == false);
    CHECK(FormatFromPath(L"", fmt) == false);
    CHECK(FormatFromPath(L"file.jpg.bak", fmt) == false);
}
