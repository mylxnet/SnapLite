#pragma once

#include <d2d1.h>

#include "capture/Geometry.h"
#include "ui/StyleBar.h"

namespace snaplite::ui {

class D2DContext;

// 属性栏绘制（对照 demo.html 的 .sb）：白底圆角、阴影、色块、粗细圆点、文字档、马赛克模式。
// 只负责画，不处理鼠标；坐标为截图坐标（物理像素）。
class StyleBarView {
public:
    // scale = 选区所在显示器的 DPI 缩放（96 → 1.0）；metrics 必须是同一 DPI 下的 ScaleStyleMetrics 结果
    void Draw(D2DContext& d2d, ID2D1RenderTarget* target, const std::vector<StyleItem>& items,
              const StyleBarMetrics& metrics, capture::Rect rect, double scale);
};

} // namespace snaplite::ui
