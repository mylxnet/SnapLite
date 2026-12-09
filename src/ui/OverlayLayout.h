#pragma once

#include <string>

#include "capture/Geometry.h"

namespace snaplite::ui {

// 尺寸标签贴在选区左上角上方 gap；上方放不下（sel.y - label.h - gap < monitor.y）时
// 放在选区内左上角 (x+4, y+4)；水平方向钳制在 monitor 内
capture::Point SizeLabelPos(capture::Rect sel, capture::Size label, capture::Rect monitor, int gap = 4);

std::wstring SizeLabelText(capture::Rect sel);      // L"W × H"（× 为 U+00D7，两侧各一个空格）

} // namespace snaplite::ui
