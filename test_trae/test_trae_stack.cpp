// 阶段 3a 测试 —— AnnotationStack（T-STK）
// 依据：doc/tasks/stage3_interfaces.md 第 3 节
// 覆盖：Push 无意义标注被拒；Undo 空栈；Push 3 次 Undo 3 次为空；Items 顺序

#include <doctest/doctest.h>

#include "annotate/Annotation.h"
#include "annotate/AnnotationStack.h"

using namespace snaplite::annotate;

namespace {
Annotation MeaningfulRect(int w, int h) {
    Annotation a;
    a.type = Tool::Rect;
    a.p1 = {0.f, 0.f};
    a.p2 = {(float)w, (float)h};
    a.color = 0xE53935;
    return a;
}
Annotation MeaninglessRect() {
    return MeaningfulRect(1, 1);  // w=1, h=1 → 无效
}
} // namespace

// ============ Push ============

TEST_CASE("T-STK-01 Push —— 有意义标注入栈，返回 true" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    CHECK(s.Push(MeaningfulRect(10, 10)));
    CHECK_FALSE(s.Empty());
    CHECK(s.Size() == 1);
}

TEST_CASE("T-STK-02 Push —— 无意义标注被拒，返回 false" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    CHECK_FALSE(s.Push(MeaninglessRect()));
    CHECK(s.Empty());
    CHECK(s.Size() == 0);
}

TEST_CASE("T-STK-03 Push —— 先拒后接，栈正常" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    CHECK_FALSE(s.Push(MeaninglessRect()));
    CHECK(s.Push(MeaningfulRect(10, 10)));
    CHECK(s.Size() == 1);
}

// ============ Undo ============

TEST_CASE("T-STK-04 Undo —— 空栈返回 false" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    CHECK_FALSE(s.Undo());
    CHECK(s.Empty());
}

TEST_CASE("T-STK-05 Undo —— Push 1 次 Undo 1 次为空" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    s.Push(MeaningfulRect(10, 10));
    CHECK(s.Size() == 1);
    CHECK(s.Undo());
    CHECK(s.Empty());
    CHECK(s.Size() == 0);
}

TEST_CASE("T-STK-06 Undo —— Push 3 次 Undo 3 次为空" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    s.Push(MeaningfulRect(5, 5));
    s.Push(MeaningfulRect(10, 10));
    s.Push(MeaningfulRect(20, 20));
    CHECK(s.Size() == 3);
    CHECK(s.Undo());
    CHECK(s.Undo());
    CHECK(s.Undo());
    CHECK(s.Empty());
    CHECK_FALSE(s.Undo());  // 再 Undo 返回 false
}

// ============ Items 顺序 ============

TEST_CASE("T-STK-07 Items —— 顺序先进先出" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    Annotation a = MeaningfulRect(5, 5);  a.color = 0xE53935;
    Annotation b = MeaningfulRect(10, 10); b.color = 0x43A047;
    Annotation c = MeaningfulRect(20, 20); c.color = 0x1E88E5;
    s.Push(a); s.Push(b); s.Push(c);

    const auto& items = s.Items();
    REQUIRE(items.size() == 3);
    CHECK(items[0].color == 0xE53935);
    CHECK(items[1].color == 0x43A047);
    CHECK(items[2].color == 0x1E88E5);
}

TEST_CASE("T-STK-08 Items —— Undo 后 Items 也移除" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    Annotation a = MeaningfulRect(5, 5);  a.color = 0xE53935;
    Annotation b = MeaningfulRect(10, 10); b.color = 0x43A047;
    s.Push(a); s.Push(b);
    s.Undo();

    const auto& items = s.Items();
    REQUIRE(items.size() == 1);
    CHECK(items[0].color == 0xE53935);
}

// ============ Clear ============

TEST_CASE("T-STK-09 Clear —— 清空栈" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    s.Push(MeaningfulRect(5, 5));
    s.Push(MeaningfulRect(10, 10));
    CHECK(s.Size() == 2);
    s.Clear();
    CHECK(s.Empty());
    CHECK(s.Size() == 0);
    CHECK_FALSE(s.Undo());
}

TEST_CASE("T-STK-10 Clear —— 空栈 Clear 不报错" * doctest::test_suite("AnnotationStack"))
{
    AnnotationStack s;
    s.Clear();  // 不抛异常即可
    CHECK(s.Empty());
}
