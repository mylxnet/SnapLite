#pragma once

#include <string>
#include <vector>

#include "annotate/Annotation.h"
#include "capture/Image.h"

namespace snaplite::annotate {

// 2b：只导出选区原图（阶段 3 加标注合成，签名不变，增加标注列表参数的重载）
capture::Image ComposeSelection(const capture::Image& shot, capture::Rect sel);   // = Crop，结果 Alpha 一律 0xFF

// 3a：把原图选区和标注合成到一张位图；items 为空时与上面的 2b 版本逐像素相同。
// 失败（WIC / D2D 创建失败）返回空 Image 并写 error，上层把复制 / 保存视为失败并提示。
capture::Image ComposeSelection(const capture::Image& shot, capture::Rect sel,
                                const std::vector<Annotation>& items, std::wstring* error = nullptr);

} // namespace snaplite::annotate
