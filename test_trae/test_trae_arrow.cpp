// 阶段 3a 测试 —— ComputeArrow（T-ARW）
// 依据：doc/tasks/stage3_interfaces.md 第 5 节
// 覆盖：水平、垂直、斜向；极短箭头（长度 < 10+3w）L 等于长度且不反向；
//       左右翼关于轴对称、夹角 2π/7

#include <doctest/doctest.h>

#include <cmath>

#include "annotate/Arrow.h"

using namespace snaplite::annotate;

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfAngle = kPi / 7.f;   // π/7 ≈ 25.71°
constexpr float kCosHalf = std::cos(kHalfAngle);
constexpr float kSinHalf = std::sin(kHalfAngle);

// 比较两个 float，绝对误差 < 1e-3
bool Near(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) < eps;
}
bool PointNear(PointF a, PointF b, float eps = 1e-3f) {
    return Near(a.x, b.x, eps) && Near(a.y, b.y, eps);
}
float Dist(PointF a, PointF b) {
    float dx = b.x - a.x, dy = b.y - a.y;
    return std::sqrt(dx * dx + dy * dy);
}
} // namespace

// ============ 水平箭头 ============

TEST_CASE("T-ARW-01 水平向右 —— tip 在 p2，shaftEnd 在 p2 - 0.8*L" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{0.f, 0.f}, p2{100.f, 0.f};
    float w = 4.f;
    ArrowGeom g = ComputeArrow(p1, p2, w);
    float L = std::fmin(10.f + 3.f * w, Dist(p1, p2));  // min(22, 100) = 22

    // tip 应在 p2
    CHECK(PointNear(g.tip, p2));

    // shaftEnd = p2 - 0.8*L 方向 (1,0) → (100 - 17.6, 0)
    CHECK(PointNear(g.shaftEnd, {p2.x - 0.8f * L, p2.y}));

    // 左右翼关于轴（x 轴）对称
    CHECK(Near(g.left.y, -g.right.y));
    CHECK(Near(g.left.x, g.right.x));
}

TEST_CASE("T-ARW-02 水平向左 —— shaftEnd 也反向" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{100.f, 0.f}, p2{0.f, 0.f};
    float w = 4.f;
    ArrowGeom g = ComputeArrow(p1, p2, w);

    // tip 在 p2
    CHECK(PointNear(g.tip, p2));

    // shaftEnd = p2 - 0.8*L 方向 (-1,0) → L ≈ 22
    float L = 22.f;
    CHECK(PointNear(g.shaftEnd, {p2.x + 0.8f * L, p2.y}));  // 方向反向
}

// ============ 垂直箭头 ============

TEST_CASE("T-ARW-03 垂直向下" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{50.f, 0.f}, p2{50.f, 100.f};
    float w = 4.f;
    ArrowGeom g = ComputeArrow(p1, p2, w);
    float L = 22.f;

    CHECK(PointNear(g.tip, p2));
    CHECK(PointNear(g.shaftEnd, {p2.x, p2.y - 0.8f * L}));

    // 左右翼关于轴（y 轴）对称 → x 对称
    CHECK(Near(g.left.x - p2.x, -(g.right.x - p2.x)));
}

TEST_CASE("T-ARW-04 垂直向上" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{50.f, 100.f}, p2{50.f, 0.f};
    ArrowGeom g = ComputeArrow(p1, p2, 4.f);
    CHECK(PointNear(g.tip, p2));
    // shaftEnd 在 tip 下方 0.8*L
    float L = 22.f;
    CHECK(PointNear(g.shaftEnd, {p2.x, p2.y + 0.8f * L}));
}

// ============ 斜向箭头 ============

TEST_CASE("T-ARW-05 45° 斜向 —— 轴方向单位向量 (cos45, sin45)" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{0.f, 0.f}, p2{100.f, 100.f};
    ArrowGeom g = ComputeArrow(p1, p2, 4.f);

    CHECK(PointNear(g.tip, p2));

    // shaftEnd = tip - 0.8*L * dir；dir = (cos45, sin45)
    float L = 22.f;
    float c = std::cos(kPi / 4.f), s = std::sin(kPi / 4.f);
    PointF expectedShaft{ p2.x - 0.8f * L * c, p2.y - 0.8f * L * s };
    CHECK(PointNear(g.shaftEnd, expectedShaft));
}

// ============ 极短箭头 ============

TEST_CASE("T-ARW-06 极短箭头 —— 长度 < 10+3w 时 L 等于长度" * doctest::test_suite("Arrow::ComputeArrow"))
{
    // p1→p2 长度 = 15, w=4 → 10+3w = 22, min(22, 15) = 15
    PointF p1{0.f, 0.f}, p2{15.f, 0.f};
    ArrowGeom g = ComputeArrow(p1, p2, 4.f);

    float actualLen = Dist(p1, p2);  // 15
    float expectedL = actualLen;      // L = actualLen < 22

    // shaftEnd = tip - 0.8*L = (15 - 12, 0) = (3, 0)
    PointF expectedShaft{ p2.x - 0.8f * expectedL, p2.y };
    CHECK(PointNear(g.shaftEnd, expectedShaft));
}

TEST_CASE("T-ARW-07 极短箭头 —— 长度 < 0.8*(10+3w) 时 shaftEnd 不会反向越过 p1" * doctest::test_suite("Arrow::ComputeArrow"))
{
    // 长度 5, w=4 → 10+3w = 22, L = 5
    // shaftEnd = tip - 0.8*5 = tip - 4 = (1, 0)，仍在 p1→p2 方向上
    PointF p1{0.f, 0.f}, p2{5.f, 0.f};
    ArrowGeom g = ComputeArrow(p1, p2, 4.f);

    // shaftEnd 应在 p1 和 tip 之间，不反向
    CHECK(g.shaftEnd.x >= p1.x);
    CHECK(g.shaftEnd.x <= g.tip.x);
}

TEST_CASE("T-ARW-08 极短箭头 —— 长度 3 时 L=3 不反向" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{0.f, 0.f}, p2{3.f, 0.f};
    ArrowGeom g = ComputeArrow(p1, p2, 4.f);
    // shaftEnd = 3 - 0.8*3 = 0.6
    CHECK(g.shaftEnd.x >= p1.x);
    CHECK(g.shaftEnd.x <= g.tip.x);
}

// ============ 角度与翼长 ============

TEST_CASE("T-ARW-09 左右翼夹角 = 2π/7" * doctest::test_suite("Arrow::ComputeArrow"))
{
    // 水平箭头：left 在 tip 的左上方，right 在左下方
    PointF p1{0.f, 0.f}, p2{100.f, 0.f};
    ArrowGeom g = ComputeArrow(p1, p2, 4.f);

    // 左右翼各自与轴夹角 π/7 → 两翼夹角 = 2π/7
    // 用向量 tip→left 与 tip→right 的夹角验证
    PointF vl{g.left.x - g.tip.x, g.left.y - g.tip.y};
    PointF vr{g.right.x - g.tip.x, g.right.y - g.tip.y};
    float dot = vl.x * vr.x + vl.y * vr.y;
    float magL = std::sqrt(vl.x*vl.x + vl.y*vl.y);
    float magR = std::sqrt(vr.x*vr.x + vr.y*vr.y);
    REQUIRE(magL > 0);
    float cosAngle = dot / (magL * magR);
    float expectedCos = std::cos(2.f * kHalfAngle);  // cos(2π/7)
    CHECK(Near(cosAngle, expectedCos, 1e-2f));
}

TEST_CASE("T-ARW-10 左右翼长度相等" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{10.f, 20.f}, p2{100.f, 80.f};
    ArrowGeom g = ComputeArrow(p1, p2, 6.f);

    float lenL = Dist(g.tip, g.left);
    float lenR = Dist(g.tip, g.right);
    CHECK(Near(lenL, lenR, 1e-2f));
}

// ============ shaftEnd 到 tip 距离 = 0.8*L ============

TEST_CASE("T-ARW-11 shaftEnd 到 tip 距离 = 0.8 * min(10+3w, |p2-p1|)" * doctest::test_suite("Arrow::ComputeArrow"))
{
    PointF p1{7.f, 13.f}, p2{107.f, 13.f};  // 长度 100
    float w = 2.f;
    ArrowGeom g = ComputeArrow(p1, p2, w);
    float L = std::fmin(10.f + 3.f * w, 100.f);  // 16
    float expected = 0.8f * L;
    float actual = Dist(g.shaftEnd, g.tip);
    CHECK(Near(actual, expected, 1e-2f));
}
