#include "record/FrameGrabber.h"

#include <windows.h>

#include <cstring>
#include <memory>
#include <utility>

#include "util/Logger.h"

namespace snaplite::record {

// GDI 资源集中放在 Impl，构造时一次创建、全程复用，避免每帧 CreateDIBSection/DeleteObject
struct FrameGrabber::Impl
{
    capture::Rect region{};
    int fps = 30;
    HDC screen = nullptr;
    HDC mem = nullptr;
    HBITMAP dib = nullptr;
    void* bits = nullptr;
    HGDIOBJ old = nullptr;
    bool valid = false;
    std::wstring lastError;

    Impl(const capture::Rect& r, int f) : region(AlignEvenRect(r)), fps(f > 0 ? f : 30) {}
    ~Impl()
    {
        // 严格逆序：恢复选中对象 → 删 DIB → 删兼容 DC → 释放屏幕 DC
        if (mem)
        {
            if (old)
                SelectObject(mem, old);
            if (dib)
                DeleteObject(dib);
            DeleteDC(mem);
        }
        if (screen)
            ReleaseDC(nullptr, screen);
    }
};

FrameGrabber::FrameGrabber(const capture::Rect& region, int fps)
    : impl_(new Impl(region, fps))
{
    Impl& d = *impl_;
    if (d.region.w < 2 || d.region.h < 2)
    {
        d.lastError = L"录制区域过小，无法对齐为偶数尺寸";
        log::ErrorW(d.lastError);
        return;
    }

    d.screen = GetDC(nullptr);
    if (!d.screen)
    {
        d.lastError = L"获取屏幕 DC 失败，无法开始录制";
        log::ErrorW(d.lastError);
        return;
    }
    d.mem = CreateCompatibleDC(d.screen);
    if (!d.mem)
    {
        d.lastError = L"创建兼容 DC 失败，错误码 " + std::to_wstring(GetLastError());
        log::ErrorW(d.lastError);
        return;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = d.region.w;
    bmi.bmiHeader.biHeight = -d.region.h;      // 负高度：顶行在前，匹配 Image.pixels
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    d.dib = CreateDIBSection(d.screen, &bmi, DIB_RGB_COLORS, &d.bits, nullptr, 0);
    if (!d.dib || !d.bits)
    {
        d.lastError = L"创建录制用 DIB section 失败，错误码 " + std::to_wstring(GetLastError());
        log::ErrorW(d.lastError);
        return;
    }
    d.old = SelectObject(d.mem, d.dib);
    d.valid = true;
    log::InfoW(L"抓帧器就绪：" + std::to_wstring(d.region.w) + L"x" +
               std::to_wstring(d.region.h) + L" @ " + std::to_wstring(d.fps) + L" FPS");
}

FrameGrabber::~FrameGrabber()
{
    delete impl_;
}

bool FrameGrabber::Valid() const { return impl_ && impl_->valid; }

bool FrameGrabber::Grab(capture::Image& out)
{
    out = capture::Image{};
    if (!impl_ || !impl_->valid)
        return false;
    Impl& d = *impl_;

    // 源坐标直接用绝对坐标（可为负）；不做 DIP↔像素换算，全程物理像素
    if (!BitBlt(d.mem, 0, 0, d.region.w, d.region.h, d.screen,
                d.region.x, d.region.y, SRCCOPY | CAPTUREBLT))
    {
        d.lastError = L"抓帧 BitBlt 失败，错误码 " + std::to_wstring(GetLastError());
        log::ErrorW(d.lastError);
        return false;
    }

    capture::Image img = capture::Image::Create(d.region.w, d.region.h);
    std::memcpy(img.pixels.data(), d.bits, img.pixels.size());
    // 屏幕内容不透明：BitBlt 得到的 Alpha 为 0，统一补成 0xFF
    for (size_t i = 3; i < img.pixels.size(); i += 4)
        img.pixels[i] = 0xFF;
    out = std::move(img);
    return true;
}

const std::wstring& FrameGrabber::LastError() const
{
    static const std::wstring kEmpty;
    return impl_ ? impl_->lastError : kEmpty;
}

int FrameGrabber::Fps() const { return impl_ ? impl_->fps : 30; }
capture::Rect FrameGrabber::Region() const { return impl_ ? impl_->region : capture::Rect{}; }

} // namespace snaplite::record
