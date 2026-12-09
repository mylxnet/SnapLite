#include "annotate/Exporter.h"

#include <d2d1.h>
#include <wincodec.h>

#include <cstdio>
#include <utility>

#include "annotate/Renderer.h"
#include "ui/D2D.h"
#include "util/Logger.h"

namespace snaplite::annotate {
namespace {

// 不依赖 libuuid：GUID / IID 数值取自 wincodec.h
constexpr GUID kClsidWicImagingFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
constexpr IID kIidWicImagingFactory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
constexpr GUID kPixelFormatPbgra = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}};

template <typename T>
void Release(T*& ptr)
{
    if (ptr)
    {
        ptr->Release();
        ptr = nullptr;
    }
}

std::wstring Hex(HRESULT hr)
{
    wchar_t buf[16]{};
    std::swprintf(buf, 16, L"%08lX", static_cast<unsigned long>(hr));
    return buf;
}

void SetError(std::wstring* error, const std::wstring& text)
{
    if (error)
        *error = text;
}

// 保证本线程已初始化 COM（主程序已初始化；单元测试可能没有）
class ComScope
{
public:
    ComScope() { hr_ = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); }

    ~ComScope()
    {
        // 只有 S_OK 表示本次真正初始化成功；S_FALSE 是已初始化，不能再 CoUninitialize
        if (hr_ == S_OK)
            CoUninitialize();
    }

    // RPC_E_CHANGED_MODE：本线程已是其他套间模型，COM 可用，只是不能重复初始化
    bool Usable() const { return hr_ == S_OK || hr_ == S_FALSE || hr_ == RPC_E_CHANGED_MODE; }
    HRESULT Result() const { return hr_; }

    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    HRESULT hr_ = E_FAIL;
};

void ForceOpaque(capture::Image& img)
{
    for (int y = 0; y < img.height; ++y)
    {
        uint8_t* row = img.pixels.data() + static_cast<size_t>(y) * img.stride;
        for (int x = 0; x < img.width; ++x)
            row[static_cast<size_t>(x) * 4 + 3] = 0xFF;
    }
}

} // namespace

capture::Image ComposeSelection(const capture::Image& shot, capture::Rect sel)
{
    capture::Image out = capture::Crop(shot, sel);
    // 屏幕内容不透明：统一补成 0xFF，保证剪贴板和文件里的 Alpha 一致
    ForceOpaque(out);
    return out;
}

capture::Image ComposeSelection(const capture::Image& shot, capture::Rect sel,
                                const std::vector<Annotation>& items, std::wstring* error)
{
    if (error)
        error->clear();

    // items 为空时必须与 2b 版本逐像素相同
    if (items.empty())
        return ComposeSelection(shot, sel);

    const capture::Image cropped = capture::Crop(shot, sel);
    if (cropped.Empty())
    {
        const std::wstring text = L"合成失败：选区为空或超出截图范围";
        log::ErrorW(text);
        SetError(error, text);
        return capture::Image{};
    }

    IWICImagingFactory* wicFactory = nullptr;
    IWICBitmap* wicBitmap = nullptr;
    ID2D1RenderTarget* target = nullptr;
    ID2D1Bitmap* background = nullptr;

    auto fail = [&](const wchar_t* what, HRESULT hr) {
        const std::wstring text = std::wstring(L"合成截图失败：") + what + L"，HRESULT 0x" + Hex(hr);
        log::ErrorW(text);
        SetError(error, text);
        Release(background);
        Release(target);
        Release(wicBitmap);
        Release(wicFactory);
        return capture::Image{};
    };

    ComScope com;
    if (!com.Usable())
        return fail(L"初始化 COM", com.Result());

    HRESULT hr = CoCreateInstance(kClsidWicImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  kIidWicImagingFactory, reinterpret_cast<void**>(&wicFactory));
    if (FAILED(hr) || !wicFactory)
        return fail(L"创建 WIC 工厂", hr);

    // 32bppPBGRA：渲染目标要求预乘 Alpha；位图缓存到内存，便于渲染后 Lock 读回
    hr = wicFactory->CreateBitmap(static_cast<UINT>(cropped.width), static_cast<UINT>(cropped.height),
                                  kPixelFormatPbgra, WICBitmapCacheOnLoad, &wicBitmap);
    if (FAILED(hr) || !wicBitmap)
        return fail(L"创建 WIC 位图", hr);

    ui::D2DContext d2d;
    if (!d2d.Initialize() || !d2d.Factory())
    {
        return fail(L"初始化 Direct2D 工厂", E_FAIL);
    }

    D2D1_RENDER_TARGET_PROPERTIES props{};
    props.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;          // 32bppBGRA
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;     // 预乘 Alpha
    props.dpiX = 96.0f;                                             // 1 单位 = 1 物理像素
    props.dpiY = 96.0f;
    props.usage = D2D1_RENDER_TARGET_USAGE_NONE;
    props.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;

    hr = d2d.Factory()->CreateWicBitmapRenderTarget(wicBitmap, props, &target);
    if (FAILED(hr) || !target)
        return fail(L"创建 WIC 渲染目标", hr);

    // 背景：把裁好的原图（Alpha 已补 0xFF）画到 (0,0)，尺寸为选区物理像素
    D2D1_BITMAP_PROPERTIES bmpProps{};
    bmpProps.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    bmpProps.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    bmpProps.dpiX = 96.0f;
    bmpProps.dpiY = 96.0f;
    capture::Image opaque = cropped;
    ForceOpaque(opaque);
    const D2D1_SIZE_U size{static_cast<UINT32>(opaque.width), static_cast<UINT32>(opaque.height)};
    hr = target->CreateBitmap(size, opaque.pixels.data(), static_cast<UINT32>(opaque.stride), bmpProps,
                              &background);
    if (FAILED(hr) || !background)
        return fail(L"创建背景位图", hr);

    target->BeginDraw();
    target->Clear(D2D1_COLOR_F{0.0f, 0.0f, 0.0f, 0.0f});
    target->DrawBitmap(background,
                       D2D1_RECT_F{0.0f, 0.0f, static_cast<float>(opaque.width), static_cast<float>(opaque.height)},
                       1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                       D2D1_RECT_F{0.0f, 0.0f, static_cast<float>(opaque.width), static_cast<float>(opaque.height)});

    // 标注坐标是截图坐标：平移到选区原点后按 1:1 画
    target->SetTransform(D2D1_MATRIX_3X2_F{1.0f, 0.0f, 0.0f, 1.0f,
                                          -static_cast<float>(sel.x), -static_cast<float>(sel.y)});
    DrawAll(target, d2d, items);
    target->SetTransform(D2D1_MATRIX_3X2_F{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f});
    hr = target->EndDraw();
    if (FAILED(hr))
        return fail(L"Direct2D 绘制结束", hr);

    Release(background);
    Release(target);

    // 读回像素：WIC 位图与输出图像同为自上而下 BGRA，stride 可能不同，逐行拷贝
    IWICBitmapLock* lock = nullptr;
    const WICRect rect{0, 0, cropped.width, cropped.height};
    hr = wicBitmap->Lock(&rect, WICBitmapLockRead, &lock);
    if (FAILED(hr) || !lock)
        return fail(L"锁定 WIC 位图读取像素", hr);

    UINT stride = 0;
    UINT bufferSize = 0;
    BYTE* data = nullptr;
    hr = lock->GetStride(&stride);
    if (SUCCEEDED(hr))
        hr = lock->GetDataPointer(&bufferSize, &data);
    if (FAILED(hr) || !data)
    {
        lock->Release();
        return fail(L"读取 WIC 位图像素", hr);
    }

    capture::Image out = capture::Image::Create(cropped.width, cropped.height);
    if (out.Empty())
    {
        lock->Release();
        return fail(L"分配输出图像内存", E_OUTOFMEMORY);
    }

    for (int y = 0; y < out.height; ++y)
    {
        const uint8_t* from = data + static_cast<size_t>(y) * stride;
        uint8_t* to = out.pixels.data() + static_cast<size_t>(y) * out.stride;
        for (int x = 0; x < out.width; ++x)
        {
            to[static_cast<size_t>(x) * 4 + 0] = from[static_cast<size_t>(x) * 4 + 0];
            to[static_cast<size_t>(x) * 4 + 1] = from[static_cast<size_t>(x) * 4 + 1];
            to[static_cast<size_t>(x) * 4 + 2] = from[static_cast<size_t>(x) * 4 + 2];
            to[static_cast<size_t>(x) * 4 + 3] = 0xFF;   // 结果一律不透明
        }
    }

    lock->Release();
    Release(wicBitmap);
    Release(wicFactory);
    return out;
}

} // namespace snaplite::annotate
