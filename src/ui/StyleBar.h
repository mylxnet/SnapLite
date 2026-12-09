#pragma once

#include <vector>

#include "annotate/Style.h"
#include "capture/Geometry.h"
#include "ui/Toolbar.h"

namespace snaplite::ui {

// 属性栏模型与布局（纯逻辑，不含窗口 / GDI / D2D 调用）
// 顺序与 demo.html 的 buildStyle 一致：
//   Rect/Ellipse/Arrow/Pen：6 色 | 分隔 | 3 档粗细
//   Text：6 色 | 分隔 | 3 档字号
//   Mosaic：3 档粗细（=格大小） | 分隔 | 涂抹、框选（无颜色）
//   None：空
enum class StyleItemKind { Color, Thickness, FontSize, MosaicMode, Separator };

struct StyleItem {
    StyleItemKind kind = StyleItemKind::Separator;
    int value = 0;        // Color: 调色板下标 0..5；Thickness/FontSize: 0..2；MosaicMode: 0=Brush 1=Box
    bool checked = false; // 当前样式是否选中该项
};

std::vector<StyleItem> BuildStyleBar(annotate::Tool tool, const annotate::StyleState& s);

// 全部为 DIP；height = 属性栏总高度
struct StyleBarMetrics {
    int swatch = 20;     // 色块直径
    int sizeBtn = 26;    // 粗细按钮边长（按钮内画实心圆点）
    int textBtnW = 40;   // 文字档 / 马赛克模式按钮宽度
    int sepWidth = 9;    // 分隔线所在槽宽
    int padding = 6;     // 属性栏左右内边距
    int gap = 6;         // 相邻项间距
    int height = 34;     // 属性栏高度
};
StyleBarMetrics ScaleStyleMetrics(unsigned dpi);   // 四舍五入；96 → 原值

// 宽 = 2*padding + Σ(项宽) + gap*(n-1)，高 = metrics.height；空列表返回 0×0
capture::Size StyleBarSize(const std::vector<StyleItem>&, const StyleBarMetrics&);

// 属性栏位置（对照 demo showBars）：
// 工具栏在选区下方 → 贴在工具栏下方 gap；工具栏在上方或内侧 → 贴在工具栏上方；
// 放不下就翻到另一侧；水平与工具栏左对齐并钳制在 work 内。
capture::Rect PlaceStyleBar(capture::Rect toolbar, ToolbarPlace place, capture::Size bar,
                            capture::Rect work, int gap = 6);

// 命中：返回下标（items 下标；分隔线 / 空白返回 -1）
int StyleBarHitTest(capture::Rect barRect, const std::vector<StyleItem>&, const StyleBarMetrics&,
                    capture::Point p);

// 点击后更新样式（返回新样式；Separator 或越界值不变）
annotate::StyleState ApplyStyleItem(annotate::StyleState s, const StyleItem& item);

// 布局辅助：每项在属性栏内的矩形（分隔线也占位），绘制与命中共用。
// 纵向占满属性栏高度，垂直居中由绘制方处理。
std::vector<capture::Rect> StyleItemRects(capture::Rect barRect, const std::vector<StyleItem>&,
                                          const StyleBarMetrics&);

} // namespace snaplite::ui
