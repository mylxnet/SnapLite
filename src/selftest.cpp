// 自测专用：Tesseract 文字识别 + ZXing-cpp 二维码生成/解码。
// 这里出现的 QuickOcr 字符串只是固定的测试样本数据，不代表产品名称。

#include "selftest.h"

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <tesseract/baseapi.h>

#include <ZXing/BitMatrix.h>
#include <ZXing/ImageView.h>
#include <ZXing/MultiFormatWriter.h>
#include <ZXing/ReadBarcode.h>

#include <cwchar>
#include <cstring>
#include <string>
#include <vector>

#include "util/Paths.h"
#include "util/Strings.h"

using Microsoft::WRL::ComPtr;

namespace snaplite::selftest {
namespace {

// 写 UTF-8 结果文件（Win32 API，避开旧版 libstdc++ 对宽路径 ofstream 的限制）
bool WriteUtf8File(const std::wstring& path, const std::string& content)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    DWORD written = 0;
    const BOOL ok = WriteFile(h, content.data(),
                              static_cast<DWORD>(content.size()), &written, nullptr);
    CloseHandle(h);
    return ok && written == content.size();
}

// 把识别结果中的换行折叠为空格，便于写进单行结果文件
std::string Flatten(const std::string& s)
{
    std::string out;
    for (char c : s)
    {
        if (c == '\n' || c == '\r' || c == '\t')
        {
            if (!out.empty() && out.back() != ' ')
                out.push_back(' ');
        }
        else if (c != '\0')
        {
            out.push_back(c);
        }
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

// 用 WIC 在内存中生成图片，写入文字后交给 Tesseract 识别
std::string RecognizeText(ID2D1Factory* d2d, IDWriteFactory* dw)
{
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IWICImagingFactory),
                                reinterpret_cast<void**>(wic.GetAddressOf()))))
        return "(WIC 初始化失败)";

    const UINT width = 420;
    const UINT height = 120;

    ComPtr<IWICBitmap> bitmap;
    // Direct2D 的 WIC 渲染目标要求预乘 alpha 的 PBGRA 格式
    if (FAILED(wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA,
                                 WICBitmapCacheOnLoad, bitmap.GetAddressOf())))
        return "(创建 WIC 位图失败)";

    ComPtr<ID2D1RenderTarget> rt;
    HRESULT hr = d2d->CreateWicBitmapRenderTarget(
        bitmap.Get(), D2D1::RenderTargetProperties(), rt.GetAddressOf());
    if (FAILED(hr))
        return "(创建 WIC 渲染目标失败，错误码：" + std::to_string(static_cast<long>(hr)) + ")";

    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black),
                                         brush.GetAddressOf())) ||
        FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr,
                                    DWRITE_FONT_WEIGHT_BOLD,
                                    DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 52.0f,
                                    L"en-US", format.GetAddressOf())))
        return "(创建绘制资源失败)";

    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(D2D1::ColorF::White));
    const wchar_t* sample = L"QuickOcr 2026"; // 固定测试样本
    rt->DrawTextW(sample, static_cast<UINT32>(std::wcslen(sample)), format.Get(),
                  D2D1::RectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)),
                  brush.Get());
    if (FAILED(rt->EndDraw()))
        return "(绘制 WIC 位图失败)";

    // D2D 渲染目标会一直持有 WIC 位图的锁，先释放它再读取像素
    rt.Reset();
    brush.Reset();
    format.Reset();

    ComPtr<IWICBitmapLock> lock;
    if (FAILED(bitmap->Lock(nullptr, WICBitmapLockRead, lock.GetAddressOf())))
        return "(锁定 WIC 位图失败)";

    UINT stride = 0;
    UINT bufferSize = 0;
    BYTE* data = nullptr;
    lock->GetStride(&stride);
    lock->GetDataPointer(&bufferSize, &data);
    (void)bufferSize; // MinGW 该接口第一个参数是缓冲区大小，stride 用 GetStride 获取
    std::vector<unsigned char> pixels(static_cast<size_t>(stride) * height, 0);
    std::memcpy(pixels.data(), data, pixels.size());

    tesseract::TessBaseAPI api;
    const std::string tessdata = strings::ToUtf8(paths::GetExeDir() + L"tessdata\\");
    if (api.Init(tessdata.c_str(), "eng", tesseract::OEM_LSTM_ONLY) != 0)
        return "(Tesseract 初始化失败：" + tessdata + ")";

    api.SetImage(pixels.data(), static_cast<int>(width), static_cast<int>(height),
                 4, static_cast<int>(stride));
    api.SetVariable("preserve_interword_spaces", "1");

    char* utf8 = api.GetUTF8Text();
    std::string result = utf8 ? utf8 : "";
    delete[] utf8;
    api.End();
    return Flatten(result);
}

// 用 ZXing-cpp 生成二维码图像并立即解码回来
std::string QrRoundTrip()
{
    const std::string content = "https://github.com/mylxnet/QuickOcr"; // 固定测试样本

    ZXing::MultiFormatWriter writer(ZXing::BarcodeFormat::QRCode);
    writer.setMargin(4);
    ZXing::BitMatrix matrix = writer.encode(content, 320, 320);

    const int width = matrix.width();
    const int height = matrix.height();
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4, 0xFF);

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            unsigned char* p = &pixels[(static_cast<size_t>(y) * width + x) * 4];
            if (matrix.get(x, y))
                p[0] = p[1] = p[2] = 0x00; // 黑色模块
            else
                p[0] = p[1] = p[2] = 0xFF; // 白色模块
            p[3] = 0xFF;
        }
    }

    ZXing::ReaderOptions options;
    options.setFormats(ZXing::BarcodeFormat::QRCode);
    options.setTryHarder(true);
    options.setTryRotate(true);
    options.setTryInvert(true);

    ZXing::ImageView view(pixels.data(), width, height, ZXing::ImageFormat::BGRA,
                          width * 4);
    const ZXing::Barcodes results = ZXing::ReadBarcodes(view, options);
    return results.empty() ? std::string("(未解码到二维码)") : results.front().text();
}

} // namespace

int RunSelfTest()
{
    ComPtr<ID2D1Factory> d2d;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                 __uuidof(ID2D1Factory), nullptr,
                                 reinterpret_cast<void**>(d2d.GetAddressOf()))))
        return 1;

    ComPtr<IDWriteFactory> dw;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                   __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dw.GetAddressOf()))))
        return 1;

    const std::string ocr = RecognizeText(d2d.Get(), dw.Get());
    const std::string qr = QrRoundTrip();
    const std::string result = "OCR: " + ocr + "\nQR: " + qr + "\n";

    return WriteUtf8File(paths::GetExeDir() + L"selftest_result.txt", result) ? 0 : 1;
}

} // namespace snaplite::selftest
