#include "ui/ToolbarView.h"

#include <cstdlib>

#include "ui/D2D.h"

namespace snaplite::ui {
namespace {

// 与 demo 一致的配色
const D2D1_COLOR_F kToolbarBg{1.0f, 1.0f, 1.0f, 1.0f};
const D2D1_COLOR_F kToolbarShadow{0.0f, 0.0f, 0.0f, 0.07f};                      // 4 层叠加约 0.28
const D2D1_COLOR_F kButtonHover{240.0f / 255.0f, 241.0f / 255.0f, 244.0f / 255.0f, 1.0f};   // #F0F1F4
const D2D1_COLOR_F kButtonChecked{232.0f / 255.0f, 230.0f / 255.0f, 252.0f / 255.0f, 1.0f}; // #E8E6FC（demo 的 button.on）
const D2D1_COLOR_F kSeparator{227.0f / 255.0f, 229.0f / 255.0f, 233.0f / 255.0f, 1.0f};     // #E3E5E9
const D2D1_COLOR_F kIcon{48.0f / 255.0f, 52.0f / 255.0f, 59.0f / 255.0f, 1.0f};             // #30343b
const D2D1_COLOR_F kIconPrimary{75.0f / 255.0f, 63.0f / 255.0f, 227.0f / 255.0f, 1.0f};   // #4B3FE3
const D2D1_COLOR_F kWhite{1.0f, 1.0f, 1.0f, 1.0f};
const D2D1_COLOR_F kTooltipBg{20.0f / 255.0f, 22.0f / 255.0f, 28.0f / 255.0f, 0.8f};      // rgba(20,22,28,.8)

// demo：svg 18×18，viewBox 24×24，stroke-width 1.8
constexpr float kIconScale = 18.0f / 24.0f;
constexpr float kStrokeWidth = 1.8f;
constexpr float kDisabledOpacity = 0.3f;
constexpr int kShadowLayers = 4;

// 图标的 SVG 路径，逐条取自 demo.html 各按钮的 <svg>（椭圆工具用 <ellipse>，单独处理）
struct IconSpec {
    ToolId id;
    const char* path;
};
const IconSpec kIcons[] = {
    {ToolId::Rect,    "M5 5h14a1 1 0 0 1 1 1v12a1 1 0 0 1 -1 1H5a1 1 0 0 1 -1 -1V6a1 1 0 0 1 1 -1z"},
    {ToolId::Arrow,   "M5 19L19 5M10 5h9v9"},
    {ToolId::Pen,     "M4 20l4-1L19 8l-3-3L5 16z"},
    {ToolId::Text,    "M5 7V5h14v2M12 5v14M9 19h6"},
    {ToolId::Mosaic,  "M4 4h5v5H4zM15 4h5v5h-5zM9.5 9.5h5v5h-5zM4 15h5v5H4zM15 15h5v5h-5z"},
    {ToolId::Undo,    "M9 14L4 9l5-5M4 9h10a6 6 0 010 12h-3"},
    {ToolId::Ocr,     "M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4M8 9h8M12 9v7"},
    {ToolId::Qr,      "M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h2v2h-2zM18 18h2v2h-2zM18 14h2v2M14 18v2h2"},
    {ToolId::Save,    "M12 4v11M7 10l5 5 5-5M5 20h14"},
    {ToolId::Cancel,  "M6 6l12 12M18 6L6 18"},
    {ToolId::Copy,    "M5 12.5l4.5 4.5L19 7.5"},
    // v1.0.3 录制：摄像机 + 中心圆点（24×24 viewBox，与 demo 的录制按钮同构）
    {ToolId::Record,  "M3 8h12v8H3zM15 11l6-3v8l-6-3M8 12h3"},
};

// 解析 SVG path 的 d 属性（只支持 demo 用到的 M L H V A Z 及其小写形式），写入 D2D sink
class PathParser
{
public:
    static bool Build(const char* d, ID2D1GeometrySink* sink)
    {
        PathParser parser{d};
        return parser.Run(sink);
    }

private:
    explicit PathParser(const char* d) : p_(d) {}

    void Skip()
    {
        while (*p_ == ' ' || *p_ == ',' || *p_ == '\t' || *p_ == '\n')
            ++p_;
    }

    bool Number(double& v)
    {
        Skip();
        char* end = nullptr;
        v = std::strtod(p_, &end);
        if (end == p_)
            return false;
        p_ = end;
        return true;
    }

    // 读弧线标志位：SVG 规定 large-arc-flag 和 sweep-flag 各只占一个字符（如 "010 12" = 0,1,0,12）
    bool Flag(double& v)
    {
        Skip();
        if (*p_ != '0' && *p_ != '1')
            return false;
        v = (*p_++ == '1') ? 1.0 : 0.0;
        return true;
    }

    // 读一对坐标；relative 时加到当前点上
    bool Pair(double& x, double& y, bool relative)
    {
        double a = 0.0, b = 0.0;
        if (!Number(a) || !Number(b))
            return false;
        x = relative ? x + a : a;
        y = relative ? y + b : b;
        return true;
    }

    bool Run(ID2D1GeometrySink* sink)
    {
        double x = 0.0, y = 0.0;
        bool open = false;
        char cmd = 0;
        for (;;)
        {
            Skip();
            if (*p_ == '\0')
                break;
            // 带命令字母时读入；否则沿用上一个命令（SVG 的隐式重复，如 "l5 5 5-5" 表示两段线）
            const char ch = *p_;
            const bool letter = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
            if (letter)
            {
                cmd = ch;
                ++p_;
            }
            else if (cmd == 'M' || cmd == 'm')
            {
                // M 后面多余的坐标对按直线处理
                cmd = cmd == 'M' ? 'L' : 'l';
            }
            else if (cmd == 'Z' || cmd == 'z')
                return false;

            const bool relative = cmd >= 'a';
            switch (cmd)
            {
            case 'M':
            case 'm':
                // SVG 中新的 M 会隐式结束上一个子路径
                if (open)
                {
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    open = false;
                }
                if (!Pair(x, y, relative))
                    return false;
                sink->BeginFigure(D2D1_POINT_2F{static_cast<float>(x), static_cast<float>(y)},
                                  D2D1_FIGURE_BEGIN_FILLED);
                open = true;
                break;

            case 'L':
            case 'l':
                if (!open || !Pair(x, y, relative))
                    return false;
                sink->AddLine(D2D1_POINT_2F{static_cast<float>(x), static_cast<float>(y)});
                break;

            case 'H':
            case 'h':
            {
                double v = 0.0;
                if (!open || !Number(v))
                    return false;
                x = relative ? x + v : v;
                sink->AddLine(D2D1_POINT_2F{static_cast<float>(x), static_cast<float>(y)});
                break;
            }

            case 'V':
            case 'v':
            {
                double v = 0.0;
                if (!open || !Number(v))
                    return false;
                y = relative ? y + v : v;
                sink->AddLine(D2D1_POINT_2F{static_cast<float>(x), static_cast<float>(y)});
                break;
            }

            case 'A':
            case 'a':
            {
                // a rx ry x-axis-rotation large-arc-flag sweep-flag dx dy
                double rx = 0.0, ry = 0.0, rotation = 0.0, large = 0.0, sweep = 0.0;
                if (!open || !Number(rx) || !Number(ry) || !Number(rotation) ||
                    !Flag(large) || !Flag(sweep) || !Pair(x, y, relative))
                    return false;
                if (rx <= 0.0 || ry <= 0.0)
                    return false;
                D2D1_ARC_SEGMENT arc{};
                arc.point = D2D1_POINT_2F{static_cast<float>(x), static_cast<float>(y)};
                arc.size = D2D1_SIZE_F{static_cast<float>(rx * 2.0), static_cast<float>(ry * 2.0)};
                arc.rotationAngle = static_cast<float>(rotation);
                arc.sweepDirection = sweep != 0.0 ? D2D1_SWEEP_DIRECTION_CLOCKWISE
                                                   : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
                arc.arcSize = large != 0.0 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
                sink->AddArc(arc);
                break;
            }

            case 'Z':
            case 'z':
                if (!open)
                    return false;
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                open = false;
                break;

            default:
                return false;   // 用到未支持的命令
            }
        }
        if (open)
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
        return true;
    }

    const char* p_;
};

// 一次绘制内有效的画刷：在调用方传入的渲染目标上创建，绘制结束即释放。
// 不做缓存：渲染目标因设备丢失而重建后，旧画刷会失效，而每次绘制只创建几个画刷。
class ScopedBrush
{
public:
    ScopedBrush(ID2D1RenderTarget* target, D2D1_COLOR_F color)
    {
        D2D1_BRUSH_PROPERTIES props{};
        props.opacity = 1.0f;
        if (FAILED(target->CreateSolidColorBrush(color, props, &brush_)))
            brush_ = nullptr;
    }
    ~ScopedBrush() { if (brush_) brush_->Release(); }
    ScopedBrush(const ScopedBrush&) = delete;
    ScopedBrush& operator=(const ScopedBrush&) = delete;
    operator ID2D1SolidColorBrush*() const { return brush_; }

private:
    ID2D1SolidColorBrush* brush_ = nullptr;
};

// 第 index 个按钮的矩形
D2D1_RECT_F ButtonRect(capture::Rect bar, const std::vector<ToolItem>& items, const ToolbarMetrics& m, int index)
{
    int offset = m.padding;
    for (int i = 0; i < index; ++i)
        offset += (items[static_cast<size_t>(i)].separator ? m.sepWidth : m.button) + m.gap;
    return D2D1_RECT_F{static_cast<float>(bar.x + offset), static_cast<float>(bar.y + m.padding),
                       static_cast<float>(bar.x + offset + m.button),
                       static_cast<float>(bar.y + m.padding + m.button)};
}

} // namespace

ToolbarView::~ToolbarView()
{
    ReleaseIcons();
}

void ToolbarView::ReleaseIcons()
{
    for (auto& item : icons_)
        item.second->Release();
    icons_.clear();
}

ID2D1PathGeometry* ToolbarView::Icon(D2DContext& d2d, ToolId id)
{
    auto it = icons_.find(id);
    if (it != icons_.end())
        return it->second;

    ID2D1Factory* factory = d2d.Factory();
    if (!factory)
        return nullptr;

    const IconSpec* spec = nullptr;
    for (const IconSpec& candidate : kIcons)
    {
        if (candidate.id == id)
            spec = &candidate;
    }
    if (!spec && id != ToolId::Ellipse)
        return nullptr;

    ID2D1PathGeometry* geometry = nullptr;
    ID2D1GeometrySink* sink = nullptr;
    bool ok = SUCCEEDED(factory->CreatePathGeometry(&geometry)) && geometry;
    if (ok)
        ok = SUCCEEDED(geometry->Open(&sink)) && sink;
    if (ok && id == ToolId::Ellipse)
    {
        // 椭圆工具在 demo 里是 <ellipse cx=12 cy=12 rx=8.5 ry=6.5>：用两段半圆弧画出
        D2D1_ARC_SEGMENT arc{};
        arc.size = D2D1_SIZE_F{8.5f, 6.5f};   // 半径（demo rx=8.5 ry=6.5），不是直径
        arc.sweepDirection = D2D1_SWEEP_DIRECTION_CLOCKWISE;
        arc.arcSize = D2D1_ARC_SIZE_SMALL;
        sink->BeginFigure(D2D1_POINT_2F{3.5f, 12.0f}, D2D1_FIGURE_BEGIN_FILLED);
        arc.point = D2D1_POINT_2F{20.5f, 12.0f};
        sink->AddArc(arc);
        arc.point = D2D1_POINT_2F{3.5f, 12.0f};
        sink->AddArc(arc);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    else if (ok)
    {
        ok = PathParser::Build(spec->path, sink);
    }
    if (sink)
    {
        const HRESULT hr = sink->Close();
        ok = ok && SUCCEEDED(hr);
        sink->Release();
    }
    if (!ok)
    {
        if (geometry)
            geometry->Release();
        return nullptr;
    }
    icons_[id] = geometry;
    return geometry;
}

void ToolbarView::Draw(D2DContext& d2d, ID2D1RenderTarget* target, const std::vector<ToolItem>& items,
                      const ToolbarMetrics& m, capture::Rect bar, double scale, int hoverIndex)
{
    const float s = static_cast<float>(scale);
    const float radius = 6.0f * s;
    const D2D1_RECT_F body{static_cast<float>(bar.x), static_cast<float>(bar.y),
                           static_cast<float>(bar.Right()), static_cast<float>(bar.Bottom())};

    // 1. 阴影：demo 为 0 4px 16px rgba(0,0,0,.28)，这里用 4 层逐级放大的半透明矩形模拟模糊
    ScopedBrush shadow(target, kToolbarShadow);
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

    // 2. 白底，圆角 6 px
    ScopedBrush bg(target, kToolbarBg);
    if (bg)
        target->FillRoundedRectangle(D2D1_ROUNDED_RECT{body, radius, radius}, bg);

    // 3. 分隔线、按钮
    ScopedBrush separatorBrush(target, kSeparator);
    ScopedBrush checkedBrush(target, kButtonChecked);
    ScopedBrush hoverBrush(target, kButtonHover);
    ScopedBrush iconBrush(target, kIcon);
    ScopedBrush primaryBrush(target, kIconPrimary);
    ScopedBrush disabledBrush(target, D2D1_COLOR_F{kIcon.r, kIcon.g, kIcon.b, kDisabledOpacity});
    ID2D1StrokeStyle* stroke = d2d.StrokeStyle(D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);

    int offset = m.padding;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const ToolItem& item = items[i];
        if (item.separator)
        {
            // 分隔线 1×20，垂直居中；线的左边缘落在整数像素上，保证清晰
            if (separatorBrush)
            {
                const float left = static_cast<float>(bar.x + offset) + (static_cast<float>(m.sepWidth) - s) / 2.0f;
                const float cy = (body.top + body.bottom) / 2.0f;
                const float half = 10.0f * s;
                target->DrawLine(D2D1_POINT_2F{left + s / 2.0f, cy - half}, D2D1_POINT_2F{left + s / 2.0f, cy + half},
                                 separatorBrush, s, stroke);
            }
        }
        else
        {
            const D2D1_RECT_F button = ButtonRect(bar, items, m, static_cast<int>(i));

            // 选中态底色（demo 的 button.on：淡紫底 + 主色图标）；置灰按钮不显示
            if (item.checked && item.enabled && checkedBrush)
                target->FillRoundedRectangle(D2D1_ROUNDED_RECT{button, 4.0f * s, 4.0f * s}, checkedBrush);

            // 悬停底色；置灰按钮不显示（与 demo 的 button:disabled 规则一致）
            if (static_cast<int>(i) == hoverIndex && item.enabled && hoverBrush)
                target->FillRoundedRectangle(D2D1_ROUNDED_RECT{button, 4.0f * s, 4.0f * s}, hoverBrush);

            // 图标：坐标系 24×24 缩放到 18×18，在按钮内居中
            ID2D1PathGeometry* icon = Icon(d2d, item.id);
            ID2D1SolidColorBrush* brush = iconBrush;
            if (item.id == ToolId::Copy || (item.checked && item.enabled))
                brush = primaryBrush;
            if (!item.enabled)
                brush = disabledBrush;
            if (icon && brush && stroke)
            {
                const float iconPx = 18.0f * s;
                const float dx = button.left + (static_cast<float>(m.button) - iconPx) / 2.0f;
                const float dy = button.top + (static_cast<float>(m.button) - iconPx) / 2.0f;
                const float k = kIconScale * s;

                D2D1_MATRIX_3X2_F previous{};
                target->GetTransform(&previous);
                target->SetTransform(D2D1_MATRIX_3X2_F{k, 0.0f, 0.0f, k, dx, dy});
                target->DrawGeometry(icon, brush, kStrokeWidth, stroke);
                target->SetTransform(previous);
            }
        }
        offset += (item.separator ? m.sepWidth : m.button) + m.gap;
    }
}

void ToolbarView::DrawTooltip(D2DContext& d2d, ID2D1RenderTarget* target, const std::wstring& text,
                              const std::vector<ToolItem>& items, const ToolbarMetrics& m,
                              capture::Rect bar, int index, double scale, capture::Rect bounds)
{
    if (index < 0 || index >= static_cast<int>(items.size()))
        return;

    const float s = static_cast<float>(scale);
    IDWriteTextFormat* format = d2d.TextFormat(L"Microsoft YaHei UI", 12.0f * s);
    capture::Size textSize{};
    if (!format || !D2DContext::MeasureText(d2d.WriteFactory(), format, text, textSize))
        return;

    const float padX = 6.0f * s;
    const float padY = 3.0f * s;
    const float gap = 6.0f * s;
    const float w = static_cast<float>(textSize.w) + padX * 2.0f;
    const float h = static_cast<float>(textSize.h) + padY * 2.0f;

    // 画在按钮正上方；上方超出范围时改画到工具栏下方
    const D2D1_RECT_F button = ButtonRect(bar, items, m, index);
    float x = (button.left + button.right) / 2.0f - w / 2.0f;
    float y = static_cast<float>(bar.y) - h - gap;
    if (y < static_cast<float>(bounds.y))
        y = static_cast<float>(bar.Bottom()) + gap;

    const float minX = static_cast<float>(bounds.x);
    const float maxX = static_cast<float>(bounds.Right()) - w;
    if (x > maxX)
        x = maxX;
    if (x < minX)
        x = minX;

    const D2D1_RECT_F box{x, y, x + w, y + h};
    ScopedBrush bg(target, kTooltipBg);
    if (bg)
        target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, 4.0f * s, 4.0f * s}, bg);
    ScopedBrush fg(target, kWhite);
    if (fg)
    {
        const D2D1_RECT_F textRect{x + padX, y + padY, x + padX + static_cast<float>(textSize.w),
                                  y + padY + static_cast<float>(textSize.h)};
        target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format, textRect, fg,
                          D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
}

} // namespace snaplite::ui
