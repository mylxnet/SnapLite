#pragma once

#include <vector>

#include "capture/Geometry.h"

namespace snaplite::ui {

// 工具栏模型与布局（纯逻辑，不含窗口 / GDI / D2D 调用）
enum class ToolId {                         // 顺序即 demo 中从左到右的顺序
    Rect, Ellipse, Arrow, Pen, Text, Mosaic,   // 标注工具（2b 只显示，点击无效果，阶段 3 接入）
    Sep1, Undo, Sep2, Ocr, Qr, Sep3,           // Undo / Ocr / Qr 在 2b 置灰
    Save, Cancel, Copy, Record                 // v1.0.3 末项「录制」；另用于录制模式专用精简工具栏
};
struct ToolItem {
    ToolId id = ToolId::Rect;
    bool separator = false;
    bool enabled = true;
    bool checked = false;
    const wchar_t* tooltip = L"";
};

// 默认工具栏项数（v1.0.7 去掉录制图标后为 15 项：12 个按钮 + 3 个分隔线）
constexpr size_t kDefaultToolbarCount = 15;

// 返回 demo 顺序的 15 项（含 3 个分隔线，不含「录制」）；tooltip 为中文，含快捷键，如 L"保存 (Ctrl+S)"
std::vector<ToolItem> DefaultToolbar();
// v1.0.3 录制框选专用精简工具栏（2 项）：开始录制 / 取消。
// 不影响 DefaultToolbar 的项数、顺序与下标，既有布局/命中测试直接复用。
std::vector<ToolItem> RecordToolbar();

struct ToolbarMetrics { int button = 32, sepWidth = 9, padding = 4, gap = 2; };   // DIP，按 DPI 缩放后使用
ToolbarMetrics ScaleMetrics(unsigned dpi);                // 四舍五入；96 → 原值
// 宽 = 2*padding + Σ(按钮/分隔线) + gap*(n-1)；高 = 2*padding + button
capture::Size ToolbarSize(const std::vector<ToolItem>&, const ToolbarMetrics&);

enum class ToolbarPlace { BelowOutside, AboveOutside, InsideBottom };
struct ToolbarLayout { capture::Rect rect; ToolbarPlace place; };
// 规则（PROJECT 5.3，demo showBars）：
// 1) 首选选区下方外侧：右对齐 sel.Right()，y = sel.Bottom() + gap
// 2) 底部超出 monitor.work → 上方外侧 y = sel.y - h - gap
// 3) 上方也超出 → 选区内侧右下 y = sel.Bottom() - h - gap
// 水平方向钳制在 monitor.work 内（x ∈ [work.x, work.Right()-w]）
ToolbarLayout PlaceToolbar(capture::Rect sel, capture::Size bar, capture::Rect work, int gap = 8);

// 命中：返回按钮下标（DefaultToolbar 下标），分隔线和空白返回 -1
int ToolbarHitTest(const ToolbarLayout&, const std::vector<ToolItem>&, const ToolbarMetrics&, capture::Point p);

} // namespace snaplite::ui
