// 阶段 2a 测试 —— Geometry（T-GEO）
// 依据：doc/tasks/stage2_interfaces.md 第 0 节
// 覆盖：Normalize 四个方向；Clamp 部分/完全在外/负坐标；Intersect 相邻不相交为空

#include <doctest/doctest.h>

#include "capture/Geometry.h"

using namespace snaplite::capture;

// ============ Normalize ============

TEST_CASE("T-GEO-01 Normalize 右下 → 正宽高" * doctest::test_suite("Geometry::Normalize"))
{
    Point a{10, 20}, b{30, 50};
    Rect r = Normalize(a, b);
    CHECK(r.x == 10);
    CHECK(r.y == 20);
    CHECK(r.w == 20);   // |30-10| = 20
    CHECK(r.h == 30);   // |50-20| = 30
}

TEST_CASE("T-GEO-02 Normalize 左上 → 翻转到右下" * doctest::test_suite("Geometry::Normalize"))
{
    Point a{30, 50}, b{10, 20};  // b 在 a 的左上
    Rect r = Normalize(a, b);
    CHECK(r.x == 10);
    CHECK(r.y == 20);
    CHECK(r.w == 20);
    CHECK(r.h == 30);
}

TEST_CASE("T-GEO-03 Normalize 垂直向上 → 正高" * doctest::test_suite("Geometry::Normalize"))
{
    Point a{10, 50}, b{10, 20};  // 同 x，b 在上方
    Rect r = Normalize(a, b);
    CHECK(r.x == 10);
    CHECK(r.y == 20);
    CHECK(r.w == 0);
    CHECK(r.h == 30);
}

TEST_CASE("T-GEO-04 Normalize 水平向左 → 正宽" * doctest::test_suite("Geometry::Normalize"))
{
    Point a{50, 30}, b{20, 30};  // 同 y，b 在左
    Rect r = Normalize(a, b);
    CHECK(r.x == 20);
    CHECK(r.y == 30);
    CHECK(r.w == 30);
    CHECK(r.h == 0);
}

TEST_CASE("T-GEO-05 Normalize 负坐标" * doctest::test_suite("Geometry::Normalize"))
{
    Point a{-10, -20}, b{-30, -50};
    Rect r = Normalize(a, b);
    CHECK(r.x == -30);
    CHECK(r.y == -50);
    CHECK(r.w == 20);
    CHECK(r.h == 30);
}

TEST_CASE("T-GEO-06 Normalize b 端不含 → 右边点不在矩形内" * doctest::test_suite("Geometry::Normalize"))
{
    Point a{0, 0}, b{100, 100};
    Rect r = Normalize(a, b);
    CHECK(r.w == 100);    // b.x - a.x = 100，不含 b.x
    CHECK(r.h == 100);
    CHECK(r.Right() == 100);
    CHECK(r.Bottom() == 100);
    CHECK(r.Contains(Point{99, 99}));
    CHECK_FALSE(r.Contains(Point{100, 100}));  // b 点不含
}

// ============ Rect 基础方法 ============

TEST_CASE("T-GEO-07 Rect Right/Bottom/Empty 语义" * doctest::test_suite("Geometry::Rect"))
{
    Rect r{10, 20, 100, 50};
    CHECK(r.Right() == 110);
    CHECK(r.Bottom() == 70);
    CHECK_FALSE(r.Empty());

    Rect empty{10, 20, 0, 50};
    CHECK(empty.Empty());

    Rect empty2{10, 20, 100, -1};
    CHECK(empty2.Empty());

    Rect empty3{0, 0, 0, 0};
    CHECK(empty3.Empty());
}

TEST_CASE("T-GEO-08 Rect Contains 边界" * doctest::test_suite("Geometry::Rect"))
{
    Rect r{10, 20, 100, 50};  // x∈[10,110), y∈[20,70)
    CHECK(r.Contains(Point{10, 20}));    // 左上角含
    CHECK(r.Contains(Point{109, 69}));   // 右下角内部
    CHECK_FALSE(r.Contains(Point{110, 20}));  // 右边点不含
    CHECK_FALSE(r.Contains(Point{10, 70}));   // 下边点不含
    CHECK_FALSE(r.Contains(Point{9, 20}));    // 左边外
    CHECK_FALSE(r.Contains(Point{10, 19}));    // 上边外
}

// ============ Clamp ============

TEST_CASE("T-GEO-09 Clamp 部分超出右边 → 裁剪" * doctest::test_suite("Geometry::Clamp"))
{
    Rect r{80, 80, 100, 100};
    Rect bounds{0, 0, 100, 100};
    Rect res = Clamp(r, bounds);
    CHECK(res.x == 80);
    CHECK(res.y == 80);
    CHECK(res.w == 20);    // 100 - 80 = 20
    CHECK(res.h == 20);    // 100 - 80 = 20
}

TEST_CASE("T-GEO-10 Clamp 部分超出左边和上边 → 裁剪" * doctest::test_suite("Geometry::Clamp"))
{
    Rect r{-10, -20, 100, 100};
    Rect bounds{0, 0, 100, 100};
    Rect res = Clamp(r, bounds);
    CHECK(res.x == 0);
    CHECK(res.y == 0);
    CHECK(res.w == 90);    // 90 - 0
    CHECK(res.h == 80);    // 80 - 0
}

TEST_CASE("T-GEO-11 Clamp 完全在 bounds 内 → 不变" * doctest::test_suite("Geometry::Clamp"))
{
    Rect r{10, 20, 50, 50};
    Rect bounds{0, 0, 100, 100};
    Rect res = Clamp(r, bounds);
    CHECK(res.x == 10);
    CHECK(res.y == 20);
    CHECK(res.w == 50);
    CHECK(res.h == 50);
}

TEST_CASE("T-GEO-12 Clamp 完全在 bounds 外（右边）→ Empty" * doctest::test_suite("Geometry::Clamp"))
{
    Rect r{200, 0, 100, 100};
    Rect bounds{0, 0, 100, 100};
    Rect res = Clamp(r, bounds);
    CHECK(res.Empty());
}

TEST_CASE("T-GEO-13 Clamp 完全在 bounds 外（上方）→ Empty" * doctest::test_suite("Geometry::Clamp"))
{
    Rect r{0, -200, 100, 100};
    Rect bounds{0, 0, 100, 100};
    Rect res = Clamp(r, bounds);
    CHECK(res.Empty());
}

TEST_CASE("T-GEO-14 Clamp 负坐标 bounds" * doctest::test_suite("Geometry::Clamp"))
{
    // 完整虚拟屏从 (-1920, 0) 到 (1920, 1080)，bounds.w = 3840
    Rect r{-100, 0, 500, 500};
    Rect bounds{-1920, 0, 3840, 1080};
    Rect res = Clamp(r, bounds);
    CHECK(res.x == -100);
    CHECK(res.y == 0);
    CHECK(res.w == 500);
    CHECK(res.h == 500);
}

TEST_CASE("T-GEO-15 Clamp 负坐标 bounds 裁剪（左边部分超出）" * doctest::test_suite("Geometry::Clamp"))
{
    // r 右边在 bounds 内：x=-2000, w=500 → Right()=-1500
    Rect r{-2000, 0, 500, 500};
    Rect bounds{-1920, 0, 3840, 1080};
    Rect res = Clamp(r, bounds);
    // Intersect：left = max(-2000,-1920)=-1920, right = min(-1500,1920)=-1500
    // right > left → 有交集
    CHECK(res.x == -1920);
    CHECK(res.w == 420);  // -1500 - (-1920) = 420
    CHECK(res.y == 0);
    CHECK(res.h == 500);
}

// ============ Intersect ============

TEST_CASE("T-GEO-16 Intersect 正常相交" * doctest::test_suite("Geometry::Intersect"))
{
    Rect a{0, 0, 100, 100};
    Rect b{50, 50, 100, 100};
    Rect res = Intersect(a, b);
    CHECK(res.x == 50);
    CHECK(res.y == 50);
    CHECK(res.w == 50);
    CHECK(res.h == 50);
}

TEST_CASE("T-GEO-17 Intersect 完全包含" * doctest::test_suite("Geometry::Intersect"))
{
    Rect a{0, 0, 200, 200};
    Rect b{50, 50, 100, 100};
    Rect res = Intersect(a, b);
    CHECK(res.x == 50);
    CHECK(res.y == 50);
    CHECK(res.w == 100);
    CHECK(res.h == 100);
}

TEST_CASE("T-GEO-18 Intersect 完全相同" * doctest::test_suite("Geometry::Intersect"))
{
    Rect a{10, 20, 50, 30};
    Rect b{10, 20, 50, 30};
    Rect res = Intersect(a, b);
    CHECK(res.x == 10);
    CHECK(res.y == 20);
    CHECK(res.w == 50);
    CHECK(res.h == 30);
}

TEST_CASE("T-GEO-19 Intersect 相邻不相交（Right==x）→ Empty" * doctest::test_suite("Geometry::Intersect"))
{
    Rect a{0, 0, 100, 100};   // Right() = 100
    Rect b{100, 0, 100, 100};  // x = 100
    Rect res = Intersect(a, b);
    CHECK(res.Empty());
}

TEST_CASE("T-GEO-20 Intersect 相邻不相交（Bottom==y）→ Empty" * doctest::test_suite("Geometry::Intersect"))
{
    Rect a{0, 0, 100, 100};   // Bottom() = 100
    Rect b{0, 100, 100, 100};  // y = 100
    Rect res = Intersect(a, b);
    CHECK(res.Empty());
}

TEST_CASE("T-GEO-21 Intersect 完全分离 → Empty" * doctest::test_suite("Geometry::Intersect"))
{
    Rect a{0, 0, 50, 50};
    Rect b{100, 100, 50, 50};
    Rect res = Intersect(a, b);
    CHECK(res.Empty());
}

TEST_CASE("T-GEO-22 Intersect 负坐标相交" * doctest::test_suite("Geometry::Intersect"))
{
    // a 覆盖完整虚拟屏 (-1920,0)-(1920,1080)，w=3840
    Rect a{-1920, 0, 3840, 1080};
    Rect b{-100, 0, 200, 200};
    Rect res = Intersect(a, b);
    CHECK(res.x == -100);
    CHECK(res.y == 0);
    CHECK(res.w == 200);
    CHECK(res.h == 200);
}
