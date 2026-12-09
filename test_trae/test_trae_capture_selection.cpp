// 阶段 2a 测试 —— SelectionModel（T-SEL）
// 依据：doc/tasks/stage2_interfaces.md 第 4 节
// 覆盖：8 条规则逐条；8 个手柄 HitTest；锁定行为；Resize 翻转/恢复；Move 钳制；Reset

#include <doctest/doctest.h>

#include "capture/Selection.h"

using namespace snaplite::capture;

// 便捷：Rect 逐字段比较（生产代码没有 operator==）
static bool RectEq(const Rect& a, const Rect& b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// 辅助：完整执行一次 down→move→up 序列（编码 Agent 的 Drag 尺寸由 OnMouseMove 驱动）
static void DragTo(SelectionModel& m, Point down, Point up)
{
    m.OnMouseDown(down);
    m.OnMouseMove(up);
    m.OnMouseUp(up);
}

// 辅助：从 Idle 建立一个选区到 Adjust 状态
static void MakeSelection(SelectionModel& m, Point a, Point b)
{
    DragTo(m, a, b);
    // 断言：确实到了 Adjust 且有选区
    REQUIRE(m.Mode() == SelMode::Adjust);
    REQUIRE(m.HasSelection());
}

// 通用 bounds
static constexpr Rect kBounds{0, 0, 500, 400};

// ============ 规则 1：Idle 按下 → Drag ============

TEST_CASE("T-SEL-01 Idle 按下 → Drag" * doctest::test_suite("SelectionModel::Rule1"))
{
    SelectionModel model(kBounds);
    CHECK(model.Mode() == SelMode::Idle);
    CHECK_FALSE(model.HasSelection());

    model.OnMouseDown(Point{100, 100});
    CHECK(model.Mode() == SelMode::Drag);
    CHECK_FALSE(model.HasSelection());
}

TEST_CASE("T-SEL-02 Drag 中移动 → Current() 实时更新并钳制" * doctest::test_suite("SelectionModel::Rule1"))
{
    SelectionModel model(kBounds);
    model.OnMouseDown(Point{50, 50});
    CHECK(model.Mode() == SelMode::Drag);

    // 向右下拖动
    model.OnMouseMove(Point{200, 150});
    {
        Rect r = model.Current();
        CHECK(r.x == 50); CHECK(r.y == 50); CHECK(r.w == 150); CHECK(r.h == 100);
    }

    // 向左上拖回（翻转）
    model.OnMouseMove(Point{10, 20});
    {
        Rect r = model.Current();
        CHECK(r.x == 10); CHECK(r.y == 20); CHECK(r.w == 40); CHECK(r.h == 30);
    }

    // 拖动超出 bounds → 钳制
    model.OnMouseMove(Point{600, 500});
    Rect cur = model.Current();
    CHECK(cur.Right() <= 500);
    CHECK(cur.Bottom() <= 400);
    CHECK(cur.x >= 0);
    CHECK(cur.y >= 0);
}

// ============ 规则 2：松开 → Adjust 或 Idle ============

TEST_CASE("T-SEL-03 正常尺寸松开 → Adjust 有选区" * doctest::test_suite("SelectionModel::Rule2"))
{
    SelectionModel model(kBounds);
    DragTo(model, Point{50, 50}, Point{200, 150});
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(model.HasSelection());
    Rect r = model.Current();
    CHECK(r.x == 50); CHECK(r.y == 50); CHECK(r.w == 150); CHECK(r.h == 100);
}

TEST_CASE("T-SEL-04 宽 < kMinSize 松开 → 回到 Idle 无选区" * doctest::test_suite("SelectionModel::Rule2"))
{
    SelectionModel model(kBounds);
    DragTo(model, Point{50, 50}, Point{51, 200});  // w=1 < kMinSize=2
    CHECK(model.Mode() == SelMode::Idle);
    CHECK_FALSE(model.HasSelection());
}

TEST_CASE("T-SEL-05 高 < kMinSize 松开 → 回到 Idle 无选区" * doctest::test_suite("SelectionModel::Rule2"))
{
    SelectionModel model(kBounds);
    DragTo(model, Point{50, 50}, Point{200, 51});  // h=1 < kMinSize=2
    CHECK(model.Mode() == SelMode::Idle);
    CHECK_FALSE(model.HasSelection());
}

TEST_CASE("T-SEL-06 恰好 kMinSize = 2 → Adjust" * doctest::test_suite("SelectionModel::Rule2"))
{
    SelectionModel model(kBounds);
    DragTo(model, Point{50, 50}, Point{52, 52});  // w=2, h=2
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(model.HasSelection());
}

// ============ 规则 3：Adjust 按下 → Resize / Move / 重新 Drag ============

TEST_CASE("T-SEL-07 Adjust 选区内按下 → Move" * doctest::test_suite("SelectionModel::Rule3"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{300, 200});  // {100,100,200,100}

    model.OnMouseDown(Point{150, 130});  // 选区内
    CHECK(model.Mode() == SelMode::Move);
    CHECK(model.HasSelection());
}

TEST_CASE("T-SEL-08 Adjust 选区外按下 → 丢弃旧选区，重新 Drag" * doctest::test_suite("SelectionModel::Rule3"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{300, 200});

    // 选域外按下
    model.OnMouseDown(Point{400, 300});
    CHECK(model.Mode() == SelMode::Drag);
    CHECK_FALSE(model.HasSelection());
    // 旧选区应该被丢弃
    DragTo(model, Point{400, 300}, Point{450, 350});
    CHECK(model.Mode() == SelMode::Adjust);
    Rect r = model.Current();
    CHECK(r.x == 400); CHECK(r.y == 300); CHECK(r.w == 50); CHECK(r.h == 50);
}

// ============ 规则 5：Move 保持宽高，整体钳制 ============

TEST_CASE("T-SEL-09 Move 正常位移保持宽高" * doctest::test_suite("SelectionModel::Rule5"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{300, 200});  // {100,100,200,100}

    model.OnMouseDown(Point{150, 130});  // 选区内
    model.OnMouseMove(Point{250, 180});
    Rect r = model.Current();
    CHECK(r.x == 200); CHECK(r.y == 150); CHECK(r.w == 200); CHECK(r.h == 100);
}

TEST_CASE("T-SEL-10 Move 向右钳制不超 bounds" * doctest::test_suite("SelectionModel::Rule5"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{300, 100}, Point{400, 200});  // {300,100,100,100}

    model.OnMouseDown(Point{350, 150});
    model.OnMouseMove(Point{900, 150});
    CHECK(model.Mode() == SelMode::Move);
    Rect cur = model.Current();
    CHECK(cur.Right() <= 500);
    CHECK(cur.w == 100);
}

TEST_CASE("T-SEL-11 Move 向左钳制不越界" * doctest::test_suite("SelectionModel::Rule5"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});  // {100,100,100,100}

    model.OnMouseDown(Point{150, 150});
    model.OnMouseMove(Point{-100, 150});
    CHECK(model.Mode() == SelMode::Move);
    Rect cur = model.Current();
    CHECK(cur.x >= 0);
    CHECK(cur.w == 100);
}

TEST_CASE("T-SEL-12 Move 松开 → Adjust" * doctest::test_suite("SelectionModel::Rule7"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});
    model.OnMouseDown(Point{150, 150});
    model.OnMouseMove(Point{180, 180});
    model.OnMouseUp(Point{180, 180});
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(model.HasSelection());
}

// ============ 规则 6：Resize 翻转 + 恢复 ============

TEST_CASE("T-SEL-13 Resize 右下手柄向右下拉 → 扩大" * doctest::test_suite("SelectionModel::Rule6"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});  // {100,100,100,100}

    model.OnMouseDown(Point{199, 199});  // BR 手柄
    CHECK(model.Mode() == SelMode::Resize);
    model.OnMouseMove(Point{250, 250});
    Rect r = model.Current();
    CHECK(r.x == 100); CHECK(r.y == 100); CHECK(r.w == 150); CHECK(r.h == 150);
}

TEST_CASE("T-SEL-14 Resize 右下手柄越过对边翻转" * doctest::test_suite("SelectionModel::Rule6"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});  // {100,100,100,100}

    model.OnMouseDown(Point{199, 199});
    model.OnMouseMove(Point{50, 50});  // 拉过对边 (100,100)
    // 编码 Agent 的实现：l=100, t=100, r=50, b=50 → Normalize({100,100},{50,50})
    // Normalize 取 min/max：x=min(100,50)=50, y=min(100,50)=50, w=|50-100|=50, h=50
    Rect r = model.Current();
    CHECK(r.x == 50); CHECK(r.y == 50); CHECK(r.w == 50); CHECK(r.h == 50);
}

TEST_CASE("T-SEL-15 Resize 松开太小 → 恢复原选区" * doctest::test_suite("SelectionModel::Rule6"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});
    Rect orig = model.Current();

    model.OnMouseDown(Point{199, 199});  // BR 手柄
    model.OnMouseMove(Point{101, 101});  // 拉到只剩 1×1
    model.OnMouseUp(Point{101, 101});

    // 松开后 h<kMinSize，恢复原选区
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(model.Current().w >= 2);
    CHECK(model.Current().h >= 2);
    CHECK(RectEq(model.Current(), orig));
}

TEST_CASE("T-SEL-16 Resize 左手柄正常拖动" * doctest::test_suite("SelectionModel::Rule6"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});  // {100,100,100,100}

    model.OnMouseDown(Point{100, 150});  // L 手柄中心
    model.OnMouseMove(Point{50, 150});
    CHECK(model.Mode() == SelMode::Resize);
    Rect r = model.Current();
    CHECK(r.x == 50); CHECK(r.y == 100); CHECK(r.w == 150); CHECK(r.h == 100);
}

// ============ 8 个手柄 HitTest ============

TEST_CASE("T-SEL-17 HitTest 8 个手柄中心（radius=3）" * doctest::test_suite("SelectionModel::HitTest"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{300, 200});  // {100,100,200,100}

    // 手柄中心：
    CHECK(model.HitTest(Point{100, 100}, 3) == Handle::TL);
    CHECK(model.HitTest(Point{200, 100}, 3) == Handle::T);
    CHECK(model.HitTest(Point{299, 100}, 3) == Handle::TR);
    CHECK(model.HitTest(Point{299, 150}, 3) == Handle::R);
    CHECK(model.HitTest(Point{299, 199}, 3) == Handle::BR);
    CHECK(model.HitTest(Point{200, 199}, 3) == Handle::B);
    CHECK(model.HitTest(Point{100, 199}, 3) == Handle::BL);
    CHECK(model.HitTest(Point{100, 150}, 3) == Handle::L);
}

TEST_CASE("T-SEL-18 HitTest 手柄半径边界 ±radius（含）" * doctest::test_suite("SelectionModel::HitTest"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});

    // TL 中心 (100, 100)，radius=3
    CHECK(model.HitTest(Point{103, 100}, 3) == Handle::TL);   // x 边缘含
    CHECK(model.HitTest(Point{104, 100}, 3) == Handle::None); // x 超出
    CHECK(model.HitTest(Point{100, 103}, 3) == Handle::TL);   // y 边缘含
    CHECK(model.HitTest(Point{100, 104}, 3) == Handle::None); // y 超出
}

TEST_CASE("T-SEL-19 HitTest 选区内（非手柄）→ None" * doctest::test_suite("SelectionModel::HitTest"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{300, 200});
    CHECK(model.HitTest(Point{150, 150}, 3) == Handle::None);
}

TEST_CASE("T-SEL-20 HitTest Idle 状态 → None" * doctest::test_suite("SelectionModel::HitTest"))
{
    SelectionModel model(kBounds);
    CHECK(model.HitTest(Point{100, 100}, 3) == Handle::None);
}

// ============ 规则 4：锁定行为 ============

TEST_CASE("T-SEL-21 锁定时手柄按下不改变选区" * doctest::test_suite("SelectionModel::Locked"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});
    Rect before = model.Current();

    model.SetLocked(true);
    model.OnMouseDown(Point{199, 199});  // BR 手柄
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(RectEq(model.Current(), before));
}

TEST_CASE("T-SEL-22 锁定时选区内按下不改变选区" * doctest::test_suite("SelectionModel::Locked"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});
    Rect before = model.Current();

    model.SetLocked(true);
    model.OnMouseDown(Point{150, 150});
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(RectEq(model.Current(), before));
}

TEST_CASE("T-SEL-23 锁定时选区外按下不改变选区" * doctest::test_suite("SelectionModel::Locked"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});
    Rect before = model.Current();

    model.SetLocked(true);
    model.OnMouseDown(Point{400, 400});
    CHECK(model.Mode() == SelMode::Adjust);
    CHECK(RectEq(model.Current(), before));
}

TEST_CASE("T-SEL-24 HitTest 锁定时返回 None" * doctest::test_suite("SelectionModel::HitTest"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});

    model.SetLocked(true);
    CHECK(model.HitTest(Point{199, 199}, 3) == Handle::None);
}

TEST_CASE("T-SEL-25 解锁后正常" * doctest::test_suite("SelectionModel::Locked"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});

    model.SetLocked(true);
    CHECK(model.Locked());
    model.SetLocked(false);
    CHECK_FALSE(model.Locked());

    CHECK(model.HitTest(Point{199, 199}, 3) == Handle::BR);
}

// ============ Reset ============

TEST_CASE("T-SEL-26 Reset 回到 Idle，解除锁定" * doctest::test_suite("SelectionModel::Reset"))
{
    SelectionModel model(kBounds);
    MakeSelection(model, Point{100, 100}, Point{200, 200});
    model.SetLocked(true);

    model.Reset();
    CHECK(model.Mode() == SelMode::Idle);
    CHECK_FALSE(model.HasSelection());
    CHECK_FALSE(model.Locked());
    CHECK(model.Current().Empty());
}

TEST_CASE("T-SEL-27 Drag 中 Reset" * doctest::test_suite("SelectionModel::Reset"))
{
    SelectionModel model(kBounds);
    model.OnMouseDown(Point{100, 100});
    model.OnMouseMove(Point{200, 200});
    CHECK(model.Mode() == SelMode::Drag);

    model.Reset();
    CHECK(model.Mode() == SelMode::Idle);
    CHECK(model.Current().Empty());
}
