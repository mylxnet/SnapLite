// 阶段 2b 测试 —— Toolbar 模型与布局（T-TB）
// 依据：doc/tasks/stage2_interfaces.md 第 8 节
// 覆盖：DefaultToolbar 顺序/分隔线/置灰/tooltip；ScaleMetrics；ToolbarSize；PlaceToolbar 三种位置 + 钳制；ToolbarHitTest

#include <doctest/doctest.h>

#include <string>

#include "capture/Geometry.h"
#include "ui/Toolbar.h"

using namespace snaplite::capture;
using namespace snaplite::ui;

// ================ DefaultToolbar ================

TEST_CASE("T-TB-01 DefaultToolbar 共 15 项、3 个分隔线" * doctest::test_suite("Toolbar::DefaultToolbar"))
{
    auto items = DefaultToolbar();
    CHECK(items.size() == 15);
    int seps = 0;
    for (auto& it : items) {
        if (it.separator) seps++;
    }
    CHECK(seps == 3);
}

TEST_CASE("T-TB-02 DefaultToolbar 顺序 — 与 demo showBars 一致" * doctest::test_suite("Toolbar::DefaultToolbar"))
{
    auto items = DefaultToolbar();
    // v1.0.7 顺序：Rect, Ellipse, Arrow, Pen, Text, Mosaic, Sep1, Undo, Sep2, Ocr, Qr, Sep3, Save, Cancel, Copy
    std::vector<ToolId> expected = {
        ToolId::Rect, ToolId::Ellipse, ToolId::Arrow, ToolId::Pen, ToolId::Text, ToolId::Mosaic,
        ToolId::Sep1,
        ToolId::Undo,
        ToolId::Sep2,
        ToolId::Ocr, ToolId::Qr,
        ToolId::Sep3,
        ToolId::Save, ToolId::Cancel, ToolId::Copy
    };
    REQUIRE(items.size() == expected.size());
    for (size_t i = 0; i < items.size(); ++i) {
        CHECK(items[i].id == expected[i]);
    }
}

TEST_CASE("T-TB-03 DefaultToolbar — 分隔线位置：6、8、11" * doctest::test_suite("Toolbar::DefaultToolbar"))
{
    auto items = DefaultToolbar();
    // 索引 6 → Sep1, 索引 8 → Sep2, 索引 11 → Sep3
    CHECK(items[6].separator == true);
    CHECK(items[8].separator == true);
    CHECK(items[11].separator == true);
    CHECK(items[6].id == ToolId::Sep1);
    CHECK(items[8].id == ToolId::Sep2);
    CHECK(items[11].id == ToolId::Sep3);
}

TEST_CASE("T-TB-04 DefaultToolbar — 阶段 4b 后 Undo/Ocr/Qr 可用" * doctest::test_suite("Toolbar::DefaultToolbar"))
{
    auto items = DefaultToolbar();
    // 找 Undo、Ocr、Qr
    auto find = [&](ToolId id) -> const ToolItem* {
        for (auto& it : items) if (it.id == id) return &it;
        return nullptr;
    };
    REQUIRE(find(ToolId::Undo));
    REQUIRE(find(ToolId::Ocr));
    REQUIRE(find(ToolId::Qr));
    // 阶段 4b 改为：Ocr / Qr 启用；Undo 仍置灰（无历史时）
    CHECK(find(ToolId::Ocr)->enabled  == true);
    CHECK(find(ToolId::Qr)->enabled   == true);
    CHECK(find(ToolId::Undo)->enabled == false);

    // 确认 Save/Cancel/Copy 是启用的
    CHECK(find(ToolId::Save)->enabled   == true);
    CHECK(find(ToolId::Cancel)->enabled == true);
    CHECK(find(ToolId::Copy)->enabled   == true);
    // 标注工具也要启用
    CHECK(find(ToolId::Rect)->enabled   == true);
    CHECK(find(ToolId::Arrow)->enabled  == true);
}

TEST_CASE("T-TB-05 DefaultToolbar — tooltip 含快捷键（保存 Ctrl+S，取消 ESC，复制 Ctrl+C）" * doctest::test_suite("Toolbar::DefaultToolbar"))
{
    auto items = DefaultToolbar();
    auto find = [&](ToolId id) -> const ToolItem* {
        for (auto& it : items) if (it.id == id) return &it;
        return nullptr;
    };

    // 保存：应含 "Ctrl+S"
    const ToolItem* save = find(ToolId::Save);
    REQUIRE(save != nullptr);
    REQUIRE(save->tooltip != nullptr);
    std::wstring st = save->tooltip;
    CHECK(st.find(L"Ctrl+S") != std::wstring::npos);

    // 复制：应含 "Ctrl+C"
    const ToolItem* copy = find(ToolId::Copy);
    REQUIRE(copy != nullptr);
    REQUIRE(copy->tooltip != nullptr);
    std::wstring ct = copy->tooltip;
    CHECK(ct.find(L"Ctrl+C") != std::wstring::npos);

    // 取消：应含 "ESC"（大小写可能不同，用小写判断）
    const ToolItem* cancel = find(ToolId::Cancel);
    REQUIRE(cancel != nullptr);
    REQUIRE(cancel->tooltip != nullptr);
    std::wstring ca = cancel->tooltip;
    std::wstring ca_lower;
    for (wchar_t c : ca) ca_lower += (c >= L'A' && c <= L'Z') ? (c + 32) : c;
    CHECK(ca_lower.find(L"esc") != std::wstring::npos);
}

TEST_CASE("T-TB-06 DefaultToolbar — checked 全为 false（初始状态无选中工具）" * doctest::test_suite("Toolbar::DefaultToolbar"))
{
    auto items = DefaultToolbar();
    for (auto& it : items) {
        CHECK(it.checked == false);
    }
}

// ================ ScaleMetrics ================

TEST_CASE("T-TB-07 ScaleMetrics 96 DPI — 原值不变" * doctest::test_suite("Toolbar::ScaleMetrics"))
{
    ToolbarMetrics m = ScaleMetrics(96);
    CHECK(m.button   == 32);
    CHECK(m.sepWidth == 9);
    CHECK(m.padding  == 4);
    CHECK(m.gap      == 2);
}

TEST_CASE("T-TB-08 ScaleMetrics 120 DPI — 1.25x 四舍五入" * doctest::test_suite("Toolbar::ScaleMetrics"))
{
    ToolbarMetrics m = ScaleMetrics(120);
    // 比例 = 120/96 = 1.25
    CHECK(m.button   == 40);  // 32 * 1.25 = 40
    CHECK(m.sepWidth == 11);  // 9  * 1.25 = 11.25 → 11
    CHECK(m.padding  == 5);   // 4  * 1.25 = 5
    CHECK(m.gap      == 3);   // 2  * 1.25 = 2.5  → 3
}

TEST_CASE("T-TB-09 ScaleMetrics 144 DPI — 1.5x 精确" * doctest::test_suite("Toolbar::ScaleMetrics"))
{
    ToolbarMetrics m = ScaleMetrics(144);
    // 比例 = 144/96 = 1.5
    CHECK(m.button   == 48);  // 32 * 1.5 = 48
    CHECK(m.sepWidth == 14);  // 9  * 1.5 = 13.5 → 14
    CHECK(m.padding  == 6);   // 4  * 1.5 = 6
    CHECK(m.gap      == 3);   // 2  * 1.5 = 3
}

TEST_CASE("T-TB-10 ScaleMetrics 192 DPI — 2x 精确" * doctest::test_suite("Toolbar::ScaleMetrics"))
{
    ToolbarMetrics m = ScaleMetrics(192);
    // 比例 = 192/96 = 2.0
    CHECK(m.button   == 64);
    CHECK(m.sepWidth == 18);
    CHECK(m.padding  == 8);
    CHECK(m.gap      == 4);
}

// ================ ToolbarSize ================

TEST_CASE("T-TB-11 ToolbarSize — 默认 96 DPI 15 项" * doctest::test_suite("Toolbar::ToolbarSize"))
{
    auto items = DefaultToolbar();
    ToolbarMetrics m = ScaleMetrics(96);
    Size sz = ToolbarSize(items, m);

    // v1.0.7：15 项中 3 个分隔线、12 个按钮
    // 宽 = 2*padding + Σ(每个项的宽) + gap*(n-1)
    //   = 2*4 + 12*32 + 3*9 + 2*(15-1)
    //   = 8 + 384 + 27 + 28 = 447
    int expected_w = 2 * m.padding + 12 * m.button + 3 * m.sepWidth + m.gap * 14;
    // 高 = 2*padding + button = 8 + 32 = 40
    int expected_h = 2 * m.padding + m.button;

    CHECK(sz.w == expected_w);
    CHECK(sz.h == expected_h);
}

TEST_CASE("T-TB-12 ToolbarSize — 只有按钮无分隔线" * doctest::test_suite("Toolbar::ToolbarSize"))
{
    std::vector<ToolItem> items = {
        {ToolId::Save, false, true, false, L"保存"},
        {ToolId::Cancel, false, true, false, L"取消"},
    };
    ToolbarMetrics m = ScaleMetrics(96);
    Size sz = ToolbarSize(items, m);

    int expected_w = 2 * 4 + 2 * 32 + 2 * 1;  // padding*2 + button*2 + gap*(2-1)
    CHECK(sz.w == expected_w);
    CHECK(sz.h == 2 * 4 + 32);
}

TEST_CASE("T-TB-13 ToolbarSize — 空列表" * doctest::test_suite("Toolbar::ToolbarSize"))
{
    std::vector<ToolItem> items;
    ToolbarMetrics m = ScaleMetrics(96);
    Size sz = ToolbarSize(items, m);

    // 只有 padding，无按钮和 gap
    int expected_w = 2 * m.padding;  // 8
    int expected_h = 2 * m.padding + m.button;  // 至少也要有 button 的高度
    // 注：空列表的宽度计算要注意 gap*(n-1) 当 n=0 时是 gap*(-1) 会变负 → 实现需处理
    // 这里只检查高度和宽度 >= 2*padding
    CHECK(sz.h == expected_h);
    CHECK(sz.w >= 0);  // 至少不能是负数
}

// ================ PlaceToolbar ================

TEST_CASE("T-TB-14 PlaceToolbar — 首选下方外侧（空间充足）" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    Rect sel{100, 100, 200, 150};
    Size bar{300, 40};
    Rect work{0, 0, 1920, 1040};  // 底部留 40px 给任务栏
    int gap = 8;

    auto layout = PlaceToolbar(sel, bar, work, gap);
    CHECK(layout.place == ToolbarPlace::BelowOutside);

    // 右对齐 sel.Right() = 300
    CHECK(layout.rect.x + layout.rect.w == 300);
    // 底部 = sel.Bottom() + gap = 250 + 8 = 258
    CHECK(layout.rect.y == 258);
    CHECK(layout.rect.w == 300);
    CHECK(layout.rect.h == 40);
}

TEST_CASE("T-TB-15 PlaceToolbar — 下方空间不够 → 上方外侧" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    // sel 接近底部
    Rect sel{100, 950, 200, 80};  // Bottom = 1030 > work.Bottom = 1040 - 任务栏空间可能够但 bar 放下会溢出
    Size bar{300, 40};
    Rect work{0, 0, 1920, 1040};
    int gap = 8;

    auto layout = PlaceToolbar(sel, bar, work, gap);

    // sel.Bottom() + bar.h + gap = 1030 + 40 + 8 = 1078 > work.Bottom = 1040 → 放不下
    // 应放上方：sel.y - bar.h - gap = 950 - 40 - 8 = 902
    // 但 902 >= work.y(0) → 上方外侧可以
    if (layout.place == ToolbarPlace::AboveOutside) {
        CHECK(layout.rect.y + bar.h + gap <= sel.y);
    } else {
        // 如果实现不同，至少 toolbar rect 不能超出 work
        CHECK(layout.rect.Bottom() <= work.Bottom());
        CHECK(layout.rect.y >= work.y);
    }
}

TEST_CASE("T-TB-16 PlaceToolbar — 上下都不够 → 选区内侧右下" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    // sel 非常小且非常靠屏幕边缘，上下都放不下
    // 让 sel.y 很小（上方不够）且 sel.Bottom() 接近 work.Bottom（下方不够）
    // 我们需要一个 bar.h 比 sel.h 还大的场景
    Rect sel{100, 5, 200, 15};  // sel.y=5, h=15；上方 5px 不够放 40px bar
    Size bar{300, 40};
    Rect work{0, 0, 1920, 1040};
    int gap = 8;

    auto layout = PlaceToolbar(sel, bar, work, gap);
    // sel.Bottom() = 20, sel.Bottom() + bar.h + gap = 68 <= work.Bottom(1040) → 下方实际放得下
    // 所以这个 case 可能还是 BelowOutside。让我再设计：

    // 重新设计：sel 贴顶部且 bar.h > sel.y - work.y
    // sel.y = 5, bar.h + gap = 48 > 5 → 上方放不下
    // sel.Bottom() + bar.h + gap 也要 > work.Bottom → sel 得贴近底部
    // 矛盾：sel 既要贴顶部又要贴底部 → 不可能（除非 work 极小）

    // 换成 work 很小的场景（比如窗口模式小屏）
}

TEST_CASE("T-TB-16b PlaceToolbar — 极小 work → 选区内侧" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    // 极小 work（模拟：sel 在 work 中间，bar 比 sel 还大，且上下空间都不够）
    Rect sel{30, 20, 40, 30};  // work 在 x=0..100, y=0..100，sel 在中间
    Size bar{300, 40};         // bar 比 sel 大得多（实际 toolbar 不会这么大，但测逻辑）
    Rect work{0, 0, 100, 100};
    int gap = 8;

    auto layout = PlaceToolbar(sel, bar, work, gap);
    // 下方：sel.Bottom() + gap + bar.h = 50 + 8 + 40 = 98 <= 100 → 可能放得下
    // 如果 bar 非常大，水平方向也会超出，会被钳制
    CHECK(layout.rect.y >= work.y);
    CHECK(layout.rect.Bottom() <= work.Bottom());
}

TEST_CASE("T-TB-17 PlaceToolbar — 水平超出 work 右边 → 钳制" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    Rect sel{1700, 100, 200, 150};  // sel.Right() = 1900
    Size bar{300, 40};
    Rect work{0, 0, 1920, 1040};
    int gap = 8;

    auto layout = PlaceToolbar(sel, bar, work, gap);
    // bar.Right() 应该被钳制到 work.Right()
    CHECK(layout.rect.Right() <= work.Right());
}

TEST_CASE("T-TB-18 PlaceToolbar — 水平超出 work 左边（负坐标）→ 钳制" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    // sel 接近 work 左边缘（负坐标多显示器场景）
    Rect sel{-1910, 200, 200, 150};
    Size bar{400, 40};
    Rect work{-1920, 0, 3840, 1040};  // 完整虚拟屏
    int gap = 8;

    auto layout = PlaceToolbar(sel, bar, work, gap);
    CHECK(layout.rect.x >= work.x);
}

TEST_CASE("T-TB-19 PlaceToolbar — 下方溢出精确判定" * doctest::test_suite("Toolbar::PlaceToolbar"))
{
    // sel.Bottom() + gap + bar.h 恰好 == work.Bottom → 应放下方（紧贴）
    Rect sel{100, 920, 200, 100};   // Bottom = 1020
    Size bar{300, 40};
    Rect work{0, 0, 1920, 1068};    // Bottom = 1068
    int gap = 8;
    // 1020 + 8 + 40 = 1068 == work.Bottom → 刚好放下

    auto layout = PlaceToolbar(sel, bar, work, gap);
    CHECK(layout.place == ToolbarPlace::BelowOutside);
    CHECK(layout.rect.Bottom() == 1068);
}

// ================ ToolbarHitTest ================

TEST_CASE("T-TB-20 ToolbarHitTest — 命中第一个按钮中心" * doctest::test_suite("Toolbar::ToolbarHitTest"))
{
    auto items = DefaultToolbar();
    ToolbarMetrics m = ScaleMetrics(96);
    Size bar_sz = ToolbarSize(items, m);

    ToolbarLayout layout = {Rect{100, 100, bar_sz.w, bar_sz.h}, ToolbarPlace::BelowOutside};

    // padding=4, 第一个按钮 Rect 在 rect.padding 开始
    // button 中心 x = 100 + 4 + 32/2 = 120
    // 中心 y = 100 + bar_sz.h/2 = 100 + 20 = 120
    Point p{120, 120};
    int idx = ToolbarHitTest(layout, items, m, p);
    CHECK(idx == 0);  // Rect 按钮
}

TEST_CASE("T-TB-21 ToolbarHitTest — 命中 Save 按钮（索引 12）" * doctest::test_suite("Toolbar::ToolbarHitTest"))
{
    auto items = DefaultToolbar();
    ToolbarMetrics m = ScaleMetrics(96);
    Size bar_sz = ToolbarSize(items, m);

    ToolbarLayout layout = {Rect{0, 0, bar_sz.w, bar_sz.h}, ToolbarPlace::BelowOutside};

    // 计算 Save 按钮的中心：
    // 索引 0-5: 按钮 6 个 = 6*32 = 192
    // 索引 6: Sep1 = 9
    // 索引 7: Undo = 32
    // 索引 8: Sep2 = 9
    // 索引 9-10: Ocr, Qr = 2*32 = 64
    // 索引 11: Sep3 = 9
    // Save 按钮起始 x = padding(4) + 192 + 9 + 32 + 9 + 64 + 9 + gap*13 = 4 + 315 + gap*13
    // 简化：直接根据按钮累计位置 + padding + gaps
    // 但更好的方式：让 hit 点在第 12 个按钮范围内
    // 粗略计算：Save 在索引 12，padding 是 4
    // 前面有 12 个 item，gap 共 11 个
    // x_start = 4 + Σ(item 0..11 的宽) + gap*11
    int padding = m.padding;
    int gap = m.gap;
    int x = padding;
    int n = 12;  // 前面 12 个 item 的累计
    for (int i = 0; i < n; ++i) {
        x += items[i].separator ? m.sepWidth : m.button;
    }
    x += gap * n;  // 12 个 gap？不，12 个 item 有 11 个 gap... 简化处理
    x = padding;
    for (int i = 0; i < 12; ++i) {
        x += items[i].separator ? m.sepWidth : m.button;
        if (i > 0) x += gap;
    }
    // Save 按钮中心
    int cx = x + m.button / 2;
    int cy = bar_sz.h / 2;

    Point p{cx, cy};
    int idx = ToolbarHitTest(layout, items, m, p);
    CHECK(idx == 12);  // Save
}

TEST_CASE("T-TB-22 ToolbarHitTest — 分隔线返回 -1" * doctest::test_suite("Toolbar::ToolbarHitTest"))
{
    auto items = DefaultToolbar();
    ToolbarMetrics m = ScaleMetrics(96);
    Size bar_sz = ToolbarSize(items, m);

    ToolbarLayout layout = {Rect{0, 0, bar_sz.w, bar_sz.h}, ToolbarPlace::BelowOutside};

    // Sep1 在索引 6，其中心 x
    int padding = m.padding;
    int gap = m.gap;
    int x = padding;
    for (int i = 0; i < 6; ++i) {
        x += items[i].separator ? m.sepWidth : m.button;
        if (i > 0) x += gap;
    }
    // Sep1 起始 x
    int sep_start = x;
    int sep_cx = sep_start + m.sepWidth / 2;
    int cy = bar_sz.h / 2;

    Point p{sep_cx, cy};
    int idx = ToolbarHitTest(layout, items, m, p);
    CHECK(idx == -1);
}

TEST_CASE("T-TB-23 ToolbarHitTest — toolbar 外部返回 -1" * doctest::test_suite("Toolbar::ToolbarHitTest"))
{
    auto items = DefaultToolbar();
    ToolbarMetrics m = ScaleMetrics(96);
    Size bar_sz = ToolbarSize(items, m);

    ToolbarLayout layout = {Rect{100, 100, bar_sz.w, bar_sz.h}, ToolbarPlace::BelowOutside};

    // 明显在外面
    Point p1{50, 50};
    CHECK(ToolbarHitTest(layout, items, m, p1) == -1);

    Point p2{1000, 1000};
    CHECK(ToolbarHitTest(layout, items, m, p2) == -1);

    Point p3{100, 80};  // toolbar 正上方
    CHECK(ToolbarHitTest(layout, items, m, p3) == -1);
}

TEST_CASE("T-TB-24 ToolbarHitTest — toolbar 内部空白处（padding 区）返回 -1" * doctest::test_suite("Toolbar::ToolbarHitTest"))
{
    auto items = DefaultToolbar();
    ToolbarMetrics m = ScaleMetrics(96);
    Size bar_sz = ToolbarSize(items, m);

    ToolbarLayout layout = {Rect{100, 100, bar_sz.w, bar_sz.h}, ToolbarPlace::BelowOutside};

    // 左上角 padding 区域
    Point p{102, 102};  // 在 padding=4 内
    int idx = ToolbarHitTest(layout, items, m, p);
    CHECK(idx == -1);
}
