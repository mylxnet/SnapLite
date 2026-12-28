#include "capture/ScreenShot.h"

#include <windows.h>

#include <cstring>

#include "util/Logger.h"

namespace snaplite::capture {

// 纯函数：屏幕 DC 绝对坐标（虚拟屏度量坐标，可为负）→ 整屏位图内局部坐标。
// 遮罩的 Selection() 用局部坐标，FrameGrabber 的 BitBlt 源用绝对坐标，二者由此桥接。
Rect ToVirtualScreenLocal(const Rect& virtualRect, const VirtualScreen& vs)
{
    return Rect{virtualRect.x - vs.bounds.x, virtualRect.y - vs.bounds.y,
                virtualRect.w, virtualRect.h};
}

// out 的坐标原点对应 vs.bounds 的左上角：out.width == vs.bounds.w
bool GdiScreenSource::Capture(Image& out, VirtualScreen& vs)
{
    vs.bounds = Rect{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                     GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    out = Image{};
    if (vs.bounds.w <= 0 || vs.bounds.h <= 0)
    {
        log::ErrorW(L"虚拟屏尺寸无效，截图失败");
        return false;
    }

    const int w = vs.bounds.w;
    const int h = vs.bounds.h;

    HDC screen = GetDC(nullptr);
    if (!screen)
    {
        log::ErrorW(L"获取屏幕 DC 失败，截图失败");
        return false;
    }

    bool ok = false;
    HDC mem = CreateCompatibleDC(screen);
    if (mem)
    {
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;          // 负高度：自上而下
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dib && bits)
        {
            HGDIOBJ old = SelectObject(mem, dib);
            // CAPTUREBLT：把分层窗口也截进来
            const BOOL blit = BitBlt(mem, 0, 0, w, h, screen, 0, 0, SRCCOPY | CAPTUREBLT);
            if (blit)
            {
                // DIB section 的 stride 恒为 width*4，与 Image 相同，整块拷贝
                Image img = Image::Create(w, h);
                std::memcpy(img.pixels.data(), bits, img.pixels.size());
                // 屏幕内容不透明：BitBlt 得到的 Alpha 为 0，统一补成 0xFF
                for (size_t i = 3; i < img.pixels.size(); i += 4)
                    img.pixels[i] = 0xFF;
                out = std::move(img);
                ok = true;
            }
            else
            {
                log::ErrorW(L"BitBlt 返回 0，错误码 " + std::to_wstring(GetLastError()));
            }
            SelectObject(mem, old);
        }
        else
        {
            log::ErrorW(L"创建 DIB section 失败，错误码 " + std::to_wstring(GetLastError()));
        }
        if (dib)
            DeleteObject(dib);
        DeleteDC(mem);
    }
    else
    {
        log::ErrorW(L"创建兼容 DC 失败，错误码 " + std::to_wstring(GetLastError()));
    }

    ReleaseDC(nullptr, screen);
    return ok;
}


// v1.0.3 区域录制：只抓屏幕 DC 绝对坐标下的矩形，避免每帧复制整张虚拟屏。
// region.x/y 允许为负（左侧/上方副屏）；宽高由调用方做偶数对齐，这里只做有效性校验。
// 与 Capture() 一样复用「兼容 DC + DIBSection」样板，但严格逆序释放全部 GDI 对象。
bool GdiScreenSource::CaptureRect(const Rect& region, Image& out)
{
    out = Image{};
    if (region.w <= 0 || region.h <= 0)
    {
        log::ErrorW(L"抓选区帧失败：矩形宽高无效");
        return false;
    }
    const int virtualW = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int virtualH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (region.w > virtualW || region.h > virtualH)
    {
        log::ErrorW(L"抓选区帧失败：矩形超出虚拟屏范围");
        return false;
    }

    HDC screen = GetDC(nullptr);
    if (!screen)
    {
        log::ErrorW(L"抓选区帧失败：获取屏幕 DC 失败");
        return false;
    }

    bool ok = false;
    HDC mem = CreateCompatibleDC(screen);
    if (!mem)
    {
        log::ErrorW(L"抓选区帧失败：创建兼容 DC 失败，错误码 " + std::to_wstring(GetLastError()));
        ReleaseDC(nullptr, screen);
        return false;
    }

    const int w = region.w;
    const int h = region.h;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;          // 负高度：自上而下，与 Image.pixels 行序一致
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits)
    {
        log::ErrorW(L"抓选区帧失败：创建 DIB section 失败，错误码 " + std::to_wstring(GetLastError()));
    }
    else
    {
        HGDIOBJ old = SelectObject(mem, dib);
        // 源坐标直接传 region.x/y：屏幕 DC 原点与 GetSystemMetrics 同一坐标系，天然支持负坐标
        const BOOL blit = BitBlt(mem, 0, 0, w, h, screen, region.x, region.y, SRCCOPY | CAPTUREBLT);
        if (blit)
        {
            Image img = Image::Create(w, h);
            std::memcpy(img.pixels.data(), bits, img.pixels.size());
            for (size_t i = 3; i < img.pixels.size(); i += 4)
                img.pixels[i] = 0xFF;
            out = std::move(img);
            ok = true;
        }
        else
        {
            log::ErrorW(L"抓选区帧失败：BitBlt 返回 0，错误码 " + std::to_wstring(GetLastError()));
        }
        SelectObject(mem, old);
    }
    if (dib)
        DeleteObject(dib);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return ok;
}

} // namespace snaplite::capture
