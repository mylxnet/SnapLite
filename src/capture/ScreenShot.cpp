#include "capture/ScreenShot.h"

#include <windows.h>

#include <cstring>

#include "util/Logger.h"

namespace snaplite::capture {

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

} // namespace snaplite::capture
