// 阶段 3a 测试 —— Annotation 与 IsMeaningful（T-ANN）
// 依据：doc/tasks/stage3_interfaces.md 第 2 节
// 覆盖：每种 Tool 类型阈值边界（3 与 4、点数 2 与 3、空白文字）

#include <doctest/doctest.h>

#include "annotate/Annotation.h"

using namespace snaplite::annotate;

namespace {
// 辅助：构造 Rect 类型
Annotation MakeRect(int w, int h) {
    Annotation a;
    a.type = Tool::Rect;
    a.p1 = {0.f, 0.f};
    a.p2 = {(float)w, (float)h};
    return a;
}
// 辅助：Ellipse（同样阈值规则：外接矩形宽或高 > 3）
Annotation MakeEllipse(int w, int h) {
    Annotation a;
    a.type = Tool::Ellipse;
    a.p1 = {0.f, 0.f};
    a.p2 = {(float)w, (float)h};
    return a;
}
// 辅助：Arrow（长度阈值 > 3）
Annotation MakeArrow(float len) {
    Annotation a;
    a.type = Tool::Arrow;
    a.p1 = {0.f, 0.f};
    a.p2 = {len, 0.f};  // 水平向右，长度就是 len
    return a;
}
// 辅助：Pen（点数阈值 > 2）
Annotation MakePen(int n) {
    Annotation a;
    a.type = Tool::Pen;
    for (int i = 0; i < n; ++i) a.points.push_back({(float)i, (float)i});
    return a;
}
// 辅助：Text（去掉空白后非空）
Annotation MakeText(std::wstring s) {
    Annotation a;
    a.type = Tool::Text;
    a.text = std::move(s);
    a.textPos = {10.f, 10.f};
    a.fontSize = 14.f;
    return a;
}
// 辅助：Mosaic（cells 非空）
Annotation MakeMosaic(int ncells) {
    Annotation a;
    a.type = Tool::Mosaic;
    a.cell = 8;
    for (int i = 0; i < ncells; ++i) a.cells.push_back({i * 8, i * 8, 0xFFE53935});
    return a;
}
} // namespace

// ============ Rect ============

TEST_CASE("T-ANN-01 Rect —— 宽 4×1 高 > 3，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    // p2-p1 = (4, 1)，Normalize 后外接矩形宽 4 高 1，宽 > 3
    Annotation a = MakeRect(4, 1);
    CHECK(IsMeaningful(a));
}

TEST_CASE("T-ANN-02 Rect —— 宽 3×1 宽 == 3，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    Annotation a = MakeRect(3, 1);
    CHECK_FALSE(IsMeaningful(a));
}

TEST_CASE("T-ANN-03 Rect —— 宽 1×4 高 > 3，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    Annotation a = MakeRect(1, 4);
    CHECK(IsMeaningful(a));
}

TEST_CASE("T-ANN-04 Rect —— 宽 3×3 都 == 3，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    Annotation a = MakeRect(3, 3);
    CHECK_FALSE(IsMeaningful(a));
}

TEST_CASE("T-ANN-05 Rect —— 宽 4×4 都 > 3，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    Annotation a = MakeRect(4, 4);
    CHECK(IsMeaningful(a));
}

// ============ Ellipse ============

TEST_CASE("T-ANN-06 Ellipse —— 同 Rect 阈值规则（宽或高 > 3 即有效）" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeEllipse(3, 3)));   // 都 == 3，无效
    CHECK(IsMeaningful(MakeEllipse(4, 1)));         // 宽 4 > 3，有效
    CHECK(IsMeaningful(MakeEllipse(1, 4)));         // 高 4 > 3，有效
    CHECK(IsMeaningful(MakeEllipse(0, 10)));        // 高 10 > 3，有效
    CHECK(IsMeaningful(MakeEllipse(10, 0)));        // 宽 10 > 3，有效
    CHECK_FALSE(IsMeaningful(MakeEllipse(3, 0)));   // 宽 3、高 0，都不 > 3，无效
    CHECK_FALSE(IsMeaningful(MakeEllipse(0, 3)));   // 宽 0、高 3，都不 > 3，无效
}

// ============ Arrow ============

TEST_CASE("T-ANN-07 Arrow —— 长度 4 > 3，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK(IsMeaningful(MakeArrow(4.f)));
}

TEST_CASE("T-ANN-08 Arrow —— 长度 3 == 3，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeArrow(3.f)));
}

TEST_CASE("T-ANN-09 Arrow —— 长度 0.1 极短，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeArrow(0.1f)));
}

TEST_CASE("T-ANN-10 Arrow —— 斜线长度 5 > 3，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    Annotation a;
    a.type = Tool::Arrow;
    a.p1 = {0.f, 0.f};
    a.p2 = {3.f, 4.f};  // 长度 5
    CHECK(IsMeaningful(a));
}

TEST_CASE("T-ANN-11 Arrow —— 斜线长度恰好 3，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    // (0,0) → (1.8, 2.4)，长度 = sqrt(1.8²+2.4²) = sqrt(3.24+5.76) = sqrt(9) = 3
    Annotation a;
    a.type = Tool::Arrow;
    a.p1 = {0.f, 0.f};
    a.p2 = {1.8f, 2.4f};
    CHECK_FALSE(IsMeaningful(a));
}

// ============ Pen ============

TEST_CASE("T-ANN-12 Pen —— 3 个点 > 2，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK(IsMeaningful(MakePen(3)));
}

TEST_CASE("T-ANN-13 Pen —— 2 个点 == 2，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakePen(2)));
}

TEST_CASE("T-ANN-14 Pen —— 1 个点，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakePen(1)));
}

TEST_CASE("T-ANN-15 Pen —— 0 个点，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakePen(0)));
}

// ============ Text ============

TEST_CASE("T-ANN-16 Text —— 非空 'Hi'，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK(IsMeaningful(MakeText(L"Hi")));
}

TEST_CASE("T-ANN-17 Text —— 全空白 '   '，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeText(L"   ")));
}

TEST_CASE("T-ANN-18 Text —— 空串，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeText(L"")));
}

TEST_CASE("T-ANN-19 Text —— 前后空白 '  abc  '，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    // 去掉空白后 = "abc"，非空
    CHECK(IsMeaningful(MakeText(L"  abc  ")));
}

TEST_CASE("T-ANN-20 Text —— 纯换行回车，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeText(L"\n\r\t")));
}

// ============ Mosaic ============

TEST_CASE("T-ANN-21 Mosaic —— cells 非空，有效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK(IsMeaningful(MakeMosaic(1)));
    CHECK(IsMeaningful(MakeMosaic(100)));
}

TEST_CASE("T-ANN-22 Mosaic —— cells 为空，无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    CHECK_FALSE(IsMeaningful(MakeMosaic(0)));
}

// ============ None ============

TEST_CASE("T-ANN-23 Tool::None —— 无效" * doctest::test_suite("Annotation::IsMeaningful"))
{
    Annotation a;
    CHECK_FALSE(IsMeaningful(a));
}
