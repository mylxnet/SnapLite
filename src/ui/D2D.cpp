#include "ui/D2D.h"

#include <windows.h>

#include <cstdio>
#include <string>

#include "util/Logger.h"

namespace snaplite::ui {
namespace {

// 不依赖 libuuid 里的符号：IID 直接取自 d2d1.h / dwrite.h 的 DEFINE_GUID
constexpr IID kIID_D2DFactory = {0x06152247, 0x6f50, 0x465a, {0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07}};
constexpr IID kIID_DWriteFactory = {0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};

constexpr float kTargetDpi = 96.0f;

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

// 画刷缓存的键：颜色量化到 8 位
UINT32 ColorKey(D2D1_COLOR_F c)
{
    auto q = [](float v) -> UINT32 {
        if (v < 0.0f) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        return static_cast<UINT32>(v * 255.0f + 0.5f);
    };
    return (q(c.r) << 24) | (q(c.g) << 16) | (q(c.b) << 8) | q(c.a);
}

} // namespace

D2DContext::~D2DContext()
{
    Destroy();
}

bool D2DContext::Initialize()
{
    if (!factory_)
    {
        D2D1_FACTORY_OPTIONS options{};
        options.debugLevel = D2D1_DEBUG_LEVEL_NONE;
        HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, kIID_D2DFactory,
                                       &options, reinterpret_cast<void**>(&factory_));
        if (FAILED(hr))
        {
            factory_ = nullptr;
            log::ErrorW(L"创建 D2D 工厂失败，HRESULT 0x" +
                        Hex(hr));
            return false;
        }
    }

    if (!writeFactory_)
    {
        const DWRITE_FACTORY_TYPE type = DWRITE_FACTORY_TYPE_SHARED;
        HRESULT hr = DWriteCreateFactory(type, kIID_DWriteFactory,
                                         reinterpret_cast<IUnknown**>(&writeFactory_));
        if (FAILED(hr))
        {
            writeFactory_ = nullptr;
            log::ErrorW(L"创建 DWrite 工厂失败，HRESULT 0x" +
                        Hex(hr));
            return false;
        }
    }
    return true;
}

bool D2DContext::CreateTarget(HWND hwnd, int width, int height)
{
    if (!factory_ || !hwnd || width <= 0 || height <= 0)
        return false;

    DestroyTarget();

    D2D1_RENDER_TARGET_PROPERTIES props{};
    props.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    props.dpiX = kTargetDpi;
    props.dpiY = kTargetDpi;
    props.usage = D2D1_RENDER_TARGET_USAGE_NONE;
    props.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;

    D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps{};
    hwndProps.hwnd = hwnd;
    hwndProps.pixelSize = D2D1_SIZE_U{static_cast<UINT32>(width), static_cast<UINT32>(height)};
    hwndProps.presentOptions = D2D1_PRESENT_OPTIONS_NONE;

    HRESULT hr = factory_->CreateHwndRenderTarget(props, hwndProps, &target_);
    if (FAILED(hr))
    {
        target_ = nullptr;
        log::ErrorW(L"创建 HwndRenderTarget 失败，HRESULT 0x" +
                    Hex(hr));
        return false;
    }

    hwnd_ = hwnd;
    width_ = width;
    height_ = height;
    return true;
}

void D2DContext::ClearTargetResources()
{
    for (auto& item : brushes_)
        item.second->Release();
    brushes_.clear();
}

void D2DContext::DestroyTarget()
{
    ClearTargetResources();
    Release(target_);
    hwnd_ = nullptr;
    width_ = 0;
    height_ = 0;
}

ID2D1StrokeStyle* D2DContext::StrokeStyle(D2D1_CAP_STYLE cap, D2D1_LINE_JOIN join)
{
    const auto key = std::make_pair(static_cast<int>(cap), static_cast<int>(join));
    auto it = strokes_.find(key);
    if (it != strokes_.end())
        return it->second;

    if (!factory_)
        return nullptr;

    ID2D1StrokeStyle* style = nullptr;
    D2D1_STROKE_STYLE_PROPERTIES props{};
    props.startCap = cap;
    props.endCap = cap;
    props.dashCap = cap;
    props.lineJoin = join;
    props.miterLimit = 10.0f;
    props.dashStyle = D2D1_DASH_STYLE_SOLID;
    props.dashOffset = 0.0f;
    if (FAILED(factory_->CreateStrokeStyle(props, nullptr, 0, &style)) || !style)
        return nullptr;
    strokes_[key] = style;
    return style;
}

void D2DContext::Destroy()
{
    DestroyTarget();
    for (auto& item : strokes_)
        item.second->Release();
    strokes_.clear();
    for (auto& item : formats_)
        item.second->Release();
    formats_.clear();
    Release(writeFactory_);
    Release(factory_);
}

ID2D1SolidColorBrush* D2DContext::Brush(D2D1_COLOR_F color)
{
    if (!target_)
        return nullptr;

    const UINT32 key = ColorKey(color);
    auto it = brushes_.find(key);
    if (it != brushes_.end())
        return it->second;

    ID2D1SolidColorBrush* brush = nullptr;
    D2D1_BRUSH_PROPERTIES props{};
    props.opacity = 1.0f;
    if (FAILED(target_->CreateSolidColorBrush(color, props, &brush)) || !brush)
        return nullptr;
    brushes_[key] = brush;
    return brush;
}

IDWriteTextFormat* D2DContext::TextFormat(const wchar_t* family, float sizePx)
{
    const auto key = std::make_pair(std::wstring(family), sizePx);
    auto it = formats_.find(key);
    if (it != formats_.end())
        return it->second;

    if (!writeFactory_)
        return nullptr;

    IDWriteTextFormat* format = nullptr;
    HRESULT hr = writeFactory_->CreateTextFormat(
        family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, sizePx, L"", &format);
    if (FAILED(hr) || !format)
        return nullptr;
    // 单行文字，不允许换行
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    formats_[key] = format;
    return format;
}

ID2D1Bitmap* D2DContext::CreateBitmap(const capture::Image& image)
{
    if (!target_ || image.Empty())
        return nullptr;

    D2D1_BITMAP_PROPERTIES props{};
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    props.dpiX = kTargetDpi;
    props.dpiY = kTargetDpi;

    ID2D1Bitmap* bitmap = nullptr;
    const D2D1_SIZE_U size{static_cast<UINT32>(image.width), static_cast<UINT32>(image.height)};
    const HRESULT hr = target_->CreateBitmap(size, image.pixels.data(),
                                             static_cast<UINT32>(image.stride), props, &bitmap);
    if (FAILED(hr))
    {
        log::ErrorW(L"创建截图位图失败，HRESULT 0x" +
                    Hex(hr));
        return nullptr;
    }
    return bitmap;
}

bool D2DContext::MeasureText(IDWriteFactory* factory, IDWriteTextFormat* format,
                             const std::wstring& text, capture::Size& size)
{
    size = capture::Size{};
    if (!factory || !format)
        return false;

    IDWriteTextLayout* layout = nullptr;
    HRESULT hr = factory->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                           format, 1.0e6f, 1.0e6f, &layout);
    if (FAILED(hr) || !layout)
        return false;

    DWRITE_TEXT_METRICS metrics{};
    hr = layout->GetMetrics(&metrics);
    layout->Release();
    if (FAILED(hr))
        return false;

    // 向上取整，避免裁掉末尾像素
    size.w = static_cast<int>(metrics.widthIncludingTrailingWhitespace + 0.5f);
    size.h = static_cast<int>(metrics.height + 0.5f);
    if (size.w < 1) size.w = 1;
    if (size.h < 1) size.h = 1;
    return true;
}

bool D2DContext::Render(const std::function<void(ID2D1HwndRenderTarget*)>& draw, bool* recreated)
{
    if (recreated)
        *recreated = false;
    if (!target_)
        return false;

    target_->BeginDraw();
    draw(target_);
    HRESULT hr = target_->EndDraw();

    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET))
    {
        // 设备丢失：重建目标和画刷，再画一次
        log::WarnW(L"D2D 渲染目标丢失，正在重建");
        const HWND hwnd = hwnd_;
        const int width = width_;
        const int height = height_;
        if (!CreateTarget(hwnd, width, height))
            return false;
        if (recreated)
            *recreated = true;

        target_->BeginDraw();
        draw(target_);
        hr = target_->EndDraw();
    }

    if (FAILED(hr))
    {
        log::ErrorW(L"D2D EndDraw 失败，HRESULT 0x" +
                    Hex(hr));
        return false;
    }
    return true;
}

} // namespace snaplite::ui
