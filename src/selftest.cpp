// 自测专用：Tesseract 文字识别 + ZXing-cpp 二维码生成/解码。
// 识别与解码走实际交付的 ocr::TesseractEngine / qr::DecodeQr，保证覆盖真实代码路径。

#include "selftest.h"

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <ZXing/BitMatrix.h>
#include <ZXing/MultiFormatWriter.h>

#include <cwchar>
#include <cstring>
#include <string>
#include <vector>

#include "ocr/TesseractEngine.h"
#include "ocr/TessdataManager.h"
#include "qr/QrDecoder.h"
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

// 用 WIC 在内存中生成文字图片，再交给 TesseractEngine 识别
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
    const wchar_t* sample = L"SnapLite 2026"; // 固定测试样本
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

    capture::Image img = capture::Image::Create(static_cast<int>(width), static_cast<int>(height));
    for (UINT y = 0; y < height; ++y)
    {
        std::memcpy(img.pixels.data() + static_cast<size_t>(y) * img.stride,
                    data + static_cast<size_t>(y) * stride,
                    static_cast<size_t>(width) * 4); // 每像素 4 字节 BGRA
    }

    settings::Settings s;
    s.language = L"eng";
    ocr::TesseractEngine engine(s.language, ocr::WinHttpTessdataSource());
    const ocr::OcrResult result = engine.Recognize(img, std::stop_token{}, nullptr);
    if (!result.ok)
        return "(" + strings::ToUtf8(result.error) + ")";
    return Flatten(strings::ToUtf8(result.text));
}

// 用 ZXing-cpp 生成二维码图像，再用实际交付的 qr::DecodeQr 解码回来
std::string QrRoundTrip()
{
    const std::string content = "https://github.com/mylxnet/SnapLite"; // 固定测试样本

    ZXing::MultiFormatWriter writer(ZXing::BarcodeFormat::QRCode);
    writer.setMargin(4);
    const ZXing::BitMatrix matrix = writer.encode(content, 320, 320);

    const int width = matrix.width();
    const int height = matrix.height();
    capture::Image img = capture::Image::Create(width, height);
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            uint8_t* p = img.pixels.data() + static_cast<size_t>(y) * img.stride +
                         static_cast<size_t>(x) * 4;
            const unsigned char value = matrix.get(x, y) ? 0x00 : 0xFF;
            p[0] = p[1] = p[2] = value; // 黑色模块为 0，白色为 255
            p[3] = 0xFF;
        }
    }

    const auto items = qr::DecodeQr(img);
    return items.empty() ? std::string("(未解码到二维码)") : strings::ToUtf8(items.front().text);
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
