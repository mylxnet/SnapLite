#include "ui/StyleBarView.h"

#include <dwrite.h>

#include <cstdio>
#include <cwchar>
#include <string>

#include "annotate/Style.h"
#include "ui/D2D.h"
#include "util/Logger.h"

namespace snaplite::ui {
namespace {

// 与 demo 一致的配色
const D2D1_COLOR_F kBarBg{1.0f, 1.0f, 1.0f, 1.0f};
const D2D1_COLOR_F kShadow{0.0f, 0.0f, 0.0f, 0.07f};                          // 4 层叠加约 0.28
const D2D1_COLOR_F kAccent{75.0f / 255.0f, 63.0f / 255.0f, 227.0f / 255.0f, 1.0f};  // #4B3FE3
const D2D1_COLOR_F kCheckedBg{232.0f / 255.0f, 230.0f / 255.0f, 252.0f / 255.0f, 1.0f}; // #E8E6FC
const D2D1_COLOR_F kRing{201.0f / 255.0f, 205.0f / 255.0f, 212.0f / 255.0f, 1.0f}; // #C9CDD4
const D2D1_COLOR_F kInk{48.0f / 255.0f, 52.0f / 255.0f, 59.0f / 255.0f, 1.0f};     // #30343B
const D2D1_COLOR_F kSeparator{227.0f / 255.0f, 229.0f / 255.0f, 233.0f / 255.0f, 1.0f}; // #E3E5E9
const D2D1_COLOR_F kWhite{1.0f, 1.0f, 1.0f, 1.0f};

constexpr int kShadowLayers = 4;

std::wstring Hex(HRESULT hr)
{
    wchar_t buf[16]{};
    std::swprintf(buf, 16, L"%08lX", static_cast<unsigned long>(hr));
    return buf;
}

// 0xRRGGBB → D2D 颜色（Alpha 固定 1）
D2D1_COLOR_F Rgb(uint32_t rgb)
{
    return D2D1_COLOR_F{static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                        static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                        static_cast<float>(rgb & 0xFF) / 255.0f,
                        1.0f};
}

// 一次绘制内有效的画刷（同 ToolbarView 的做法，目标重建后不会残留失效画刷）
class ScopedBrush {
public:
    ScopedBrush(ID2D1RenderTarget* target, D2D1_COLOR_F color)
    {
        D2D1_BRUSH_PROPERTIES props{};
        props.opacity = 1.0f;
        const HRESULT hr = target->CreateSolidColorBrush(color, props, &brush_);
        if (FAILED(hr) || !brush_)
        {
            brush_ = nullptr;
            log::ErrorW(L"属性栏画刷创建失败，HRESULT 0x" + Hex(hr));
        }
    }
    ~ScopedBrush() { if (brush_) brush_->Release(); }
    ScopedBrush(const ScopedBrush&) = delete;
    ScopedBrush& operator=(const ScopedBrush&) = delete;
    operator ID2D1SolidColorBrush*() const { return brush_; }

private:
    ID2D1SolidColorBrush* brush_ = nullptr;
};

void DrawCenteredText(D2DContext& d2d, ID2D1RenderTarget* target, const std::wstring& text,
                      D2D1_RECT_F box, float sizePx, ID2D1SolidColorBrush* brush)
{
    IDWriteTextFormat* format = d2d.TextFormat(L"Microsoft YaHei UI", sizePx);
    capture::Size measured{};
    if (!format || !D2DContext::MeasureText(d2d.WriteFactory(), format, text, measured))
    {
        log::ErrorW(L"属性栏文字测量失败，跳过文字");
        return;
    }

    const float x = (box.left + box.right) / 2.0f - static_cast<float>(measured.w) / 2.0f;
    const float y = (box.top + box.bottom) / 2.0f - static_cast<float>(measured.h) / 2.0f;
    const D2D1_RECT_F textBox{x, y, x + static_cast<float>(measured.w), y + static_cast<float>(measured.h)};
    target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format, textBox, brush,
                      D2D1_DRAW_TEXT_OPTIONS_NONE);
}

} // namespace

void StyleBarView::Draw(D2DContext& d2d, ID2D1RenderTarget* target, const std::vector<StyleItem>& items,
                        const StyleBarMetrics& metrics, capture::Rect rect, double scale)
{
    if (!target || items.empty() || rect.w <= 0 || rect.h <= 0)
        return;

    const float s = static_cast<float>(scale);
    const float radius = 6.0f * s;
    const D2D1_RECT_F body{static_cast<float>(rect.x), static_cast<float>(rect.y),
                           static_cast<float>(rect.Right()), static_cast<float>(rect.Bottom())};

    // 1. 阴影：与工具栏一致，用 4 层逐级放大的半透明矩形模拟模糊
    ScopedBrush shadow(target, kShadow);
    if (shadow)
    {
        for (int i = kShadowLayers; i >= 1; --i)
        {
            const float grow = 3.0f * s * static_cast<float>(i);
            const float drop = 1.5f * s * static_cast<float>(i);
            const D2D1_RECT_F r{body.left - grow, body.top - grow + drop,
                                body.right + grow, body.bottom + grow + drop};
            target->FillRoundedRectangle(D2D1_ROUNDED_RECT{r, radius + grow, radius + grow}, shadow);
        }
    }

    // 2. 白底圆角 6 px
    ScopedBrush bg(target, kBarBg);
    if (bg)
        target->FillRoundedRectangle(D2D1_ROUNDED_RECT{body, radius, radius}, bg);

    ScopedBrush accent(target, kAccent);
    ScopedBrush checkedBg(target, kCheckedBg);
    ScopedBrush ring(target, kRing);
    ScopedBrush ink(target, kInk);
    ScopedBrush separator(target, kSeparator);
    ScopedBrush white(target, kWhite);
    if (!accent || !checkedBg || !ring || !ink || !separator || !white)
    {
        log::ErrorW(L"属性栏画刷创建失败，部分项未绘制");
        return;
    }

    const std::vector<capture::Rect> rects = StyleItemRects(rect, items, metrics);
    for (size_t i = 0; i < items.size(); ++i)
    {
        const StyleItem& item = items[i];
        const capture::Rect r = rects[i];
        const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) / 2.0f;
        const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) / 2.0f;

        switch (item.kind)
        {
        case StyleItemKind::Separator:
        {
            // 1×18 px 分隔线（尺寸按 DPI 缩放），垂直居中
            const float half = 9.0f * s;
            target->DrawLine(D2D1_POINT_2F{cx, cy - half}, D2D1_POINT_2F{cx, cy + half},
                             separator, s, nullptr);
            break;
        }

        case StyleItemKind::Color:
        {
            // 色块：白边 2 px + 外圈 1 px；选中时外圈换成 2 px 主色（demo .sw / .sw.on）
            const float outer = static_cast<float>(metrics.swatch) / 2.0f;   // 半径，不是直径
            const D2D1_ELLIPSE fill{D2D1_POINT_2F{cx, cy}, outer, outer};
            target->FillEllipse(fill, white);

            const float inner = outer - 2.0f * s;   // 去掉 2 px 白边后的半径
            if (inner > 0.0f)
            {
                const D2D1_ELLIPSE dot{D2D1_POINT_2F{cx, cy}, inner, inner};
                ScopedBrush color(target, Rgb(annotate::kPalette[item.value]));
                if (color)
                    target->FillEllipse(dot, color);
            }
            const float ringRadius = outer + (item.checked ? 1.0f * s : 0.5f * s);
            const D2D1_ELLIPSE outline{D2D1_POINT_2F{cx, cy}, ringRadius, ringRadius};
            target->DrawEllipse(outline, item.checked ? accent : ring,
                                (item.checked ? 2.0f : 1.0f) * s, nullptr);
            break;
        }

        case StyleItemKind::Thickness:
        {
            if (item.checked)
            {
                const D2D1_RECT_F box{static_cast<float>(r.x), static_cast<float>(r.y),
                                      static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
                target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, 4.0f * s, 4.0f * s}, checkedBg);
            }

            // demo [6,9,13] px 三个不同大小的实心圆点；这里按 DPI 缩放
            static const int kDots[3] = {6, 9, 13};
            const float dot = static_cast<float>(kDots[item.value]) * s;
            const D2D1_ELLIPSE circle{D2D1_POINT_2F{cx, cy}, dot / 2.0f, dot / 2.0f};   // 半径
            target->FillEllipse(circle, item.checked ? accent : ink);
            break;
        }

        case StyleItemKind::FontSize:
        {
            if (item.checked)
            {
                const D2D1_RECT_F box{static_cast<float>(r.x), static_cast<float>(r.y),
                                      static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
                target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, 4.0f * s, 4.0f * s}, checkedBg);
            }
            static const wchar_t* kLabels[3] = {L"小", L"中", L"大"};
            const D2D1_RECT_F box{static_cast<float>(r.x), static_cast<float>(r.y),
                                  static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
            DrawCenteredText(d2d, target, kLabels[item.value], box, 12.0f * s,
                             item.checked ? accent : ink);
            break;
        }

        case StyleItemKind::MosaicMode:
        {
            if (item.checked)
            {
                const D2D1_RECT_F box{static_cast<float>(r.x), static_cast<float>(r.y),
                                      static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
                target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, 4.0f * s, 4.0f * s}, checkedBg);
            }
            const D2D1_RECT_F box{static_cast<float>(r.x), static_cast<float>(r.y),
                                  static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
            DrawCenteredText(d2d, target, item.value == 0 ? L"涂抹" : L"框选", box, 12.0f * s,
                             item.checked ? accent : ink);
            break;
        }
        }
    }
}

} // namespace snaplite::ui
