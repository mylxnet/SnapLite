#pragma once

#include <d2d1.h>
#include <map>
#include <string>

#include <vector>

#include "capture/Geometry.h"
#include "ui/Toolbar.h"

namespace snaplite::ui {

class D2DContext;

// 工具栏的绘制（对照 demo 的 .tb）：阴影、白底圆角、按钮悬停底色、分隔线、SVG 路径图标、悬停提示标签。
// 只负责画，不处理鼠标；坐标为截图坐标（物理像素）。
class ToolbarView {
public:
    ToolbarView() = default;
    ~ToolbarView();

    ToolbarView(const ToolbarView&) = delete;
    ToolbarView& operator=(const ToolbarView&) = delete;

    // scale = 选区所在显示器的 DPI 缩放（96 → 1.0）；metrics 必须是同一 DPI 下的 ScaleMetrics 结果
    void Draw(D2DContext& d2d, ID2D1RenderTarget* target, const std::vector<ToolItem>& items,
              const ToolbarMetrics& metrics, capture::Rect rect, double scale, int hoverIndex);

    // 悬停提示：画在第 index 个按钮上方（放不下时画到工具栏下方），整体限制在 bounds 内
    void DrawTooltip(D2DContext& d2d, ID2D1RenderTarget* target, const std::wstring& text,
                     const std::vector<ToolItem>& items, const ToolbarMetrics& metrics,
                     capture::Rect bar, int index, double scale, capture::Rect bounds);

private:
    ID2D1PathGeometry* Icon(D2DContext& d2d, ToolId id);
    void ReleaseIcons();

    std::map<ToolId, ID2D1PathGeometry*> icons_;   // 属于 D2D 工厂；工厂重建后需要清空
};

} // namespace snaplite::ui
