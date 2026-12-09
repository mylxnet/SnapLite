#pragma once

#include "capture/Image.h"

namespace snaplite::annotate {

// 2b：只导出选区原图（阶段 3 加标注合成，签名不变，增加标注列表参数的重载）
capture::Image ComposeSelection(const capture::Image& shot, capture::Rect sel);   // = Crop，结果 Alpha 一律 0xFF

} // namespace snaplite::annotate
