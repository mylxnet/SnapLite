#pragma once

#include <d2d1.h>
#include <dwrite.h>

#include <functional>
#include <map>
#include <string>
#include <utility>

#include "capture/Image.h"

namespace snaplite::ui {

// Direct2D / DirectWrite 封装。
// 渲染目标 DPI 固定为 96：1 单位 = 1 物理像素，所有绘制都在物理像素空间完成。
class D2DContext {
public:
    D2DContext() = default;
    ~D2DContext();

    D2DContext(const D2DContext&) = delete;
    D2DContext& operator=(const D2DContext&) = delete;

    bool Initialize();     // D2D 工厂 + DWrite 工厂
    bool CreateTarget(HWND hwnd, int width, int height);
    void DestroyTarget();
    void Destroy();        // 释放全部资源

    ID2D1HwndRenderTarget* Target() const { return target_; }
    ID2D1Factory* Factory() const { return factory_; }
    IDWriteFactory* WriteFactory() const { return writeFactory_; }

    // 画刷缓存（属于渲染目标，目标重建后自动重建）
    ID2D1SolidColorBrush* Brush(D2D1_COLOR_F color);

    // 文本格式缓存（字体族 + 字号 px，不换行）
    IDWriteTextFormat* TextFormat(const wchar_t* family, float sizePx);

    // 线型缓存（端点 + 连接方式；工厂级资源，与渲染目标无关）
    ID2D1StrokeStyle* StrokeStyle(D2D1_CAP_STYLE cap, D2D1_LINE_JOIN join);

    // 用截图数据创建位图；返回的指针由调用方 Release，目标重建后需要重新创建
    ID2D1Bitmap* CreateBitmap(const capture::Image& image);

    // 测量一行文字的宽高（像素）
    static bool MeasureText(IDWriteFactory* factory, IDWriteTextFormat* format,
                            const std::wstring& text, capture::Size& size);

    // BeginDraw → draw → EndDraw。遇到 D2DERR_RECREATE_TARGET 时重建目标并重画一次，
    // 此时 *recreated = true（调用方持有的位图等目标资源需要重新创建）。
    bool Render(const std::function<void(ID2D1HwndRenderTarget*)>& draw, bool* recreated);

private:
    void ClearTargetResources();

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    ID2D1Factory* factory_ = nullptr;
    IDWriteFactory* writeFactory_ = nullptr;
    ID2D1HwndRenderTarget* target_ = nullptr;
    std::map<UINT32, ID2D1SolidColorBrush*> brushes_;
    std::map<std::pair<std::wstring, float>, IDWriteTextFormat*> formats_;
    std::map<std::pair<int, int>, ID2D1StrokeStyle*> strokes_;
};

} // namespace snaplite::ui
