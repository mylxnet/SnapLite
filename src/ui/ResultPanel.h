#pragma once

#include "capture/Geometry.h"

namespace snaplite::ui {

// 结果面板的定位（纯逻辑，对照 demo.html 的 placePanel）。
// 所有参数与返回值都是**物理像素**（面板宽度 320 DIP 由调用方按 DPI 换算后传入）。
// 规则：
// 1) 首选选区右侧，x = sel.Right() + gap；
// 2) 右侧放不下（x + 面板宽 > work.Right()）换左侧，x = sel.x - 面板宽 - gap；
// 3) 左侧也放不下（x < work.x）贴选区内右侧：面板右边与选区右边对齐，x = sel.Right() - 面板宽；
// 4) 纵向与选区顶对齐，钳制在 work 内；面板比工作区还高时贴 work 顶部；
// 5) 面板比工作区还宽时缩窄到工作区宽度。
capture::Rect PlaceResultPanel(capture::Rect sel, capture::Size panel, capture::Rect work, int gap = 8);

} // namespace snaplite::ui
