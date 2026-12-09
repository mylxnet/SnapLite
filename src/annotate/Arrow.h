#pragma once

#include <cmath>

#include "annotate/Annotation.h"

namespace snaplite::annotate {

// 箭头几何（PROJECT 6.2 / demo drawAnno 的 arrow 分支）
// 箭头长 L = min(10 + 3*lineWidth, |p2-p1|)；半角 π/7；线身画到 p2 - 0.8*L 方向处
struct ArrowGeom { PointF shaftEnd; PointF tip, left, right; };

// 所有坐标与 lineWidth 均为截图位图物理像素
ArrowGeom ComputeArrow(PointF p1, PointF p2, float lineWidth);

} // namespace snaplite::annotate
