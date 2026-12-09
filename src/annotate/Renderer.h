#pragma once

#include <vector>

#include <d2d1.h>

#include "annotate/Annotation.h"

namespace snaplite::ui { class D2DContext; }

namespace snaplite::annotate {

// 在当前变换下把标注画到 target；target 坐标即截图物理像素（遮罩里需先平移 / 裁剪到选区）
void DrawAnnotation(ID2D1RenderTarget* target, ui::D2DContext& d2d, const Annotation& a);
void DrawAll(ID2D1RenderTarget* target, ui::D2DContext& d2d, const std::vector<Annotation>& items);

} // namespace snaplite::annotate
