#pragma once

#include <string>

#include "capture/Geometry.h"

namespace snaplite::ui {

// 尺寸标签贴在选区左上角上方 gap；上方放不下（sel.y - label.h - gap < monitor.y）时
// 放在选区内左上角 (x+4, y+4)；水平方向钳制在 monitor 内
capture::Point SizeLabelPos(capture::Rect sel, capture::Size label, capture::Rect monitor, int gap = 4);

std::wstring SizeLabelText(capture::Rect sel);      // L"W × H"（× 为 U+00D7，两侧各一个空格）

// v1.0.3：给另存为对话框找位置，尽量不遮挡选区。
// 依次尝试选区右侧 / 左侧 / 下方 / 上方（间距 gap）且完全落工作区内、与选区零重叠的位置；
// 都放不下时退回工作区四角，取与选区重叠面积最小的一角。
capture::Point DialogAvoidSelection(capture::Rect sel, capture::Size dialog, capture::Rect work, int gap = 8);

} // namespace snaplite::ui
