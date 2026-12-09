#include "annotate/Renderer.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "annotate/Arrow.h"
#include "ui/D2D.h"
#include "util/Logger.h"

namespace snaplite::annotate {
namespace {

// 0xRRGGBB → D2D 颜色（Alpha 固定 1）
D2D1_COLOR_F Rgb(uint32_t rgb)
{
    return D2D1_COLOR_F{static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                        static_cast<float>(rgb & 0xFF) / 255.0f,
                        1.0f};
}

// 0xAARRGGBB 的马赛克格颜色：格本身不透明
D2D1_COLOR_F CellRgb(uint32_t argb)
{
    return Rgb(argb & 0xFFFFFFu);
}

std::wstring Hex(HRESULT hr)
{
    wchar_t buf[16]{};
    std::swprintf(buf, 16, L"%08lX", static_cast<unsigned long>(hr));
    return buf;
}

// 失败时记日志，不静默返回；界面提示由上层（导出 / 复制 / 保存）负责
ID2D1SolidColorBrush* MakeBrush(ID2D1RenderTarget* target, D2D1_COLOR_F color, const wchar_t* what)
{
    ID2D1SolidColorBrush* brush = nullptr;
    const D2D1_BRUSH_PROPERTIES props{1.0f, D2D1_MATRIX_3X2_F{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}};
    const HRESULT hr = target->CreateSolidColorBrush(color, props, &brush);
    if (FAILED(hr) || !brush)
    {
        log::ErrorW(std::wstring(L"创建标注画刷失败（") + what + L"），HRESULT 0x" + Hex(hr));
        return nullptr;
    }
    return brush;
}

// 圆形线帽 / 圆角的线型；失败时返回 nullptr（D2D 使用默认线型继续画）
ID2D1StrokeStyle* RoundStroke(ui::D2DContext& d2d)
{
    ID2D1StrokeStyle* style = d2d.StrokeStyle(D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    if (!style)
        log::ErrorW(L"创建标注线型（圆帽 / 圆角）失败，改用默认线型");
    return style;
}

// 把归一化矩形转成 D2D 矩形（物理像素）
D2D1_RECT_F RectF(PointF a, PointF b)
{
    return D2D1_RECT_F{a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y,
                       a.x < b.x ? b.x : a.x, a.y < b.y ? b.y : a.y};
}

void DrawArrow(ID2D1RenderTarget* target, ui::D2DContext& d2d, const Annotation& a,
               ID2D1SolidColorBrush* brush, ID2D1StrokeStyle* stroke)
{
    const ArrowGeom geom = ComputeArrow(a.p1, a.p2, a.lineWidth);
    target->DrawLine(D2D1_POINT_2F{a.p1.x, a.p1.y},
                     D2D1_POINT_2F{geom.shaftEnd.x, geom.shaftEnd.y},
                     brush, a.lineWidth, stroke);   // lineWidth：物理像素

    if (!d2d.Factory())
    {
        log::ErrorW(L"绘制箭头失败：D2D 工厂为空，无法创建三角形路径");
        return;
    }

    ID2D1PathGeometry* path = nullptr;
    HRESULT hr = d2d.Factory()->CreatePathGeometry(&path);
    if (FAILED(hr) || !path)
    {
        log::ErrorW(L"创建箭头三角形路径失败，HRESULT 0x" + Hex(hr));
        return;
    }

    ID2D1GeometrySink* sink = nullptr;
    hr = path->Open(&sink);
    if (SUCCEEDED(hr) && sink)
    {
        sink->BeginFigure(D2D1_POINT_2F{geom.tip.x, geom.tip.y}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(D2D1_POINT_2F{geom.left.x, geom.left.y});
        sink->AddLine(D2D1_POINT_2F{geom.right.x, geom.right.y});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        hr = sink->Close();
        sink->Release();
        sink = nullptr;
    }
    else
    {
        log::ErrorW(L"打开箭头三角形路径失败，HRESULT 0x" + Hex(hr));
    }

    if (SUCCEEDED(hr))
        target->FillGeometry(path, brush);
    else
        log::ErrorW(L"提交箭头三角形路径失败，HRESULT 0x" + Hex(hr));
    path->Release();
}

// 画笔：二次贝塞尔中点平滑（PROJECT 6.3），线宽为物理像素
void DrawPen(ID2D1RenderTarget* target, ui::D2DContext& d2d, const Annotation& a,
             ID2D1SolidColorBrush* brush, ID2D1StrokeStyle* stroke)
{
    const std::vector<PointF>& pts = a.points;
    if (pts.empty())
        return;

    if (pts.size() == 1)
    {
        // 单点：画一个圆点，半径为线宽的一半（物理像素）
        const D2D1_ELLIPSE dot{D2D1_POINT_2F{pts[0].x, pts[0].y},
                               a.lineWidth / 2.0f, a.lineWidth / 2.0f};
        target->FillEllipse(dot, brush);
        return;
    }

    if (!d2d.Factory())
    {
        log::ErrorW(L"绘制画笔失败：D2D 工厂为空，无法创建路径");
        return;
    }

    ID2D1PathGeometry* path = nullptr;
    HRESULT hr = d2d.Factory()->CreatePathGeometry(&path);
    if (FAILED(hr) || !path)
    {
        log::ErrorW(L"创建画笔路径失败，HRESULT 0x" + Hex(hr));
        return;
    }

    ID2D1GeometrySink* sink = nullptr;
    hr = path->Open(&sink);
    if (FAILED(hr) || !sink)
    {
        log::ErrorW(L"打开画笔路径失败，HRESULT 0x" + Hex(hr));
        path->Release();
        return;
    }

    sink->BeginFigure(D2D1_POINT_2F{pts[0].x, pts[0].y}, D2D1_FIGURE_BEGIN_HOLLOW);
    if (pts.size() == 2)
    {
        sink->AddLine(D2D1_POINT_2F{pts[1].x, pts[1].y});
    }
    else
    {
        // 以相邻两点的中点为曲线终点、原始点为控制点
        for (size_t i = 1; i + 1 < pts.size(); ++i)
        {
            const D2D1_QUADRATIC_BEZIER_SEGMENT seg{
                D2D1_POINT_2F{pts[i].x, pts[i].y},
                D2D1_POINT_2F{(pts[i].x + pts[i + 1].x) / 2.0f, (pts[i].y + pts[i + 1].y) / 2.0f}};
            sink->AddQuadraticBezier(seg);
        }
        // 收尾连到最后一个原始点
        sink->AddLine(D2D1_POINT_2F{pts.back().x, pts.back().y});
    }
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    hr = sink->Close();
    sink->Release();

    if (SUCCEEDED(hr))
        target->DrawGeometry(path, brush, a.lineWidth, stroke);
    else
        log::ErrorW(L"提交画笔路径失败，HRESULT 0x" + Hex(hr));
    path->Release();
}

void DrawText(ID2D1RenderTarget* target, ui::D2DContext& d2d, const Annotation& a,
              ID2D1SolidColorBrush* brush)
{
    if (a.text.empty() || a.fontSize <= 0.0f)
        return;

    IDWriteTextFormat* format = d2d.TextFormat(L"Microsoft YaHei UI", a.fontSize);   // fontSize：物理像素
    if (!format)
    {
        log::ErrorW(L"创建标注文字格式失败（Microsoft YaHei UI），文字未绘制");
        return;
    }

    // 行高 1.3 × 字号；左上角 +1 px 偏移（同 demo）
    const float lineHeight = a.fontSize * 1.3f;   // 物理像素
    size_t begin = 0;
    int line = 0;
    while (begin <= a.text.size())
    {
        const size_t end = a.text.find(L'\n', begin);
        const std::wstring part = a.text.substr(begin, end == std::wstring::npos ? std::wstring::npos : end - begin);
        const float top = a.textPos.y + 1.0f + static_cast<float>(line) * lineHeight;
        const D2D1_RECT_F box{a.textPos.x + 1.0f, top, a.textPos.x + 1.0f + 1.0e6f, top + lineHeight + 1.0f};
        target->DrawTextW(part.c_str(), static_cast<UINT32>(part.size()), format, box, brush,
                          D2D1_DRAW_TEXT_OPTIONS_NONE);
        if (end == std::wstring::npos)
            break;
        begin = end + 1;
        ++line;
    }
}

void DrawMosaic(ID2D1RenderTarget* target, const Annotation& a)
{
    if (a.cell <= 0)
        return;

    // 同一颜色的画刷只创建一次；目标不同的画刷不能复用，所以只在本函数内缓存
    std::map<uint32_t, ID2D1SolidColorBrush*> brushes;
    const float size = static_cast<float>(a.cell);   // 格边长：物理像素
    for (const MosaicCell& c : a.cells)
    {
        uint32_t rgb = c.bgra & 0xFFFFFFu;
        auto it = brushes.find(rgb);
        ID2D1SolidColorBrush* brush = nullptr;
        if (it != brushes.end())
        {
            brush = it->second;
        }
        else
        {
            brush = MakeBrush(target, CellRgb(c.bgra), L"马赛克格");
            if (!brush)
                continue;
            brushes[rgb] = brush;
        }

        const D2D1_RECT_F box{static_cast<float>(c.x), static_cast<float>(c.y),
                              static_cast<float>(c.x) + size, static_cast<float>(c.y) + size};
        target->FillRectangle(box, brush);
    }

    for (auto& item : brushes)
        item.second->Release();
}

} // namespace

void DrawAnnotation(ID2D1RenderTarget* target, ui::D2DContext& d2d, const Annotation& a)
{
    if (!target || a.type == Tool::None)
        return;

    ID2D1StrokeStyle* stroke = RoundStroke(d2d);
    ID2D1SolidColorBrush* brush = MakeBrush(target, Rgb(a.color), L"标注线条");

    switch (a.type)
    {
    case Tool::Rect:
        if (brush)
            target->DrawRectangle(RectF(a.p1, a.p2), brush, a.lineWidth, stroke);   // lineWidth：物理像素
        break;

    case Tool::Ellipse:
        if (brush)
        {
            const D2D1_RECT_F r = RectF(a.p1, a.p2);
            // 注意：radiusX / radiusY 是半径，不是直径（物理像素）
            const D2D1_ELLIPSE ellipse{D2D1_POINT_2F{(r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f},
                                       (r.right - r.left) / 2.0f, (r.bottom - r.top) / 2.0f};
            target->DrawEllipse(ellipse, brush, a.lineWidth, stroke);
        }
        break;

    case Tool::Arrow:
        if (brush)
            DrawArrow(target, d2d, a, brush, stroke);
        break;

    case Tool::Pen:
        if (brush)
            DrawPen(target, d2d, a, brush, stroke);
        break;

    case Tool::Text:
        if (brush)
            DrawText(target, d2d, a, brush);
        break;

    case Tool::Mosaic:
        DrawMosaic(target, a);
        break;

    case Tool::None:
    default:
        break;
    }

    if (brush)
        brush->Release();
}

void DrawAll(ID2D1RenderTarget* target, ui::D2DContext& d2d, const std::vector<Annotation>& items)
{
    for (const Annotation& a : items)
        DrawAnnotation(target, d2d, a);
}

} // namespace snaplite::annotate
