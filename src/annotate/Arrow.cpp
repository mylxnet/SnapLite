#include "annotate/Arrow.h"

namespace snaplite::annotate {
namespace {

constexpr float kHalfAngle = 3.14159265358979323846f / 7.0f;   // 半角 π/7（弧度）

} // namespace

ArrowGeom ComputeArrow(PointF p1, PointF p2, float lineWidth)
{
    const float dx = p2.x - p1.x;
    const float dy = p2.y - p1.y;
    const float length = std::sqrt(dx * dx + dy * dy);

    // 极短箭头：L 等于线段长度，箭头只剩头部，不会反向
    const float wanted = 10.0f + 3.0f * (lineWidth > 0.0f ? lineWidth : 0.0f);   // 物理像素
    const float L = wanted < length ? wanted : length;
    const float angle = length > 0.0f ? std::atan2(dy, dx) : 0.0f;

    // 线身终点：距 p2 为 0.8L（沿箭头方向后退）
    const float shaftBack = 0.8f * L;
    const PointF shaftEnd{p2.x - std::cos(angle) * shaftBack, p2.y - std::sin(angle) * shaftBack};

    // 两翼：从 p2 沿 angle±半角 后退 L
    const PointF left{p2.x - std::cos(angle - kHalfAngle) * L,
                      p2.y - std::sin(angle - kHalfAngle) * L};
    const PointF right{p2.x - std::cos(angle + kHalfAngle) * L,
                       p2.y - std::sin(angle + kHalfAngle) * L};

    return ArrowGeom{shaftEnd, p2, left, right};
}

} // namespace snaplite::annotate
