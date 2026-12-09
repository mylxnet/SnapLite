// T-PNL：PlaceResultPanel（接口第 11 节）
// 面板宽 320 DIP；位置：选区右侧 +8 → 放不下换左侧 −8 → 再不行贴选区内右侧；
// 纵向与选区顶对齐并钳制在 work。

#include <doctest/doctest.h>

#include "capture/Geometry.h"
#include "ui/ResultPanel.h"

using namespace snaplite::capture;
using namespace snaplite::ui;

// 常用尺寸：面板 320×400 DIP
static const Size kPanelSize{320, 400};

TEST_SUITE("PlaceResultPanel") {

    // ============ 右侧放得下 ============

    TEST_CASE("T-PNL-01 选区右侧放得下 — 贴选区右边 +8 gap" * doctest::test_suite("PlaceResultPanel"))
    {
        // 选区在 (200, 200)，宽 100，右边 = 300；work 右边界 = 1920
        // panel.x = 300 + 8 = 308，panel.Right() = 628 < 1920 → 放右侧
        Rect sel{200, 200, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        CHECK(panel.x == 308);                    // sel.Right() + gap
        CHECK(panel.y == 200);                    // 与选区顶对齐
        CHECK(panel.w == 320);
        CHECK(panel.h == 400);
        // 面板完全在 work 内
        CHECK(panel.Right() <= work.Right());
        CHECK(panel.y >= work.y);
        CHECK(panel.Bottom() <= work.Bottom());
    }

    TEST_CASE("T-PNL-02 右侧放得下 — gap 默认值 8" * doctest::test_suite("PlaceResultPanel"))
    {
        Rect sel{100, 100, 100, 100};
        Rect work{0, 0, 1920, 1080};
        Size panelSize{50, 50};

        Rect panel = PlaceResultPanel(sel, panelSize, work);  // 不传 gap

        CHECK(panel.x == sel.Right() + 8);
    }

    // ============ 右侧放不下 → 左侧 ============

    TEST_CASE("T-PNL-03 右侧放不下换左侧 — 贴选区左边 −8" * doctest::test_suite("PlaceResultPanel"))
    {
        // 选区在 (1700, 200)，宽 100，右边 = 1800
        // 右侧：panel.x = 1800 + 8 = 1808，panel.Right() = 1808 + 320 = 2128 > 1920 → 放不下
        // 左侧：panel.x = 1700 - 320 - 8 = 1372，panel.x > 0 → 放左侧
        Rect sel{1700, 200, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        CHECK(panel.Right() <= sel.x);   // 在选区左边
        // panel.x = sel.x - panel.w - gap = 1700 - 320 - 8 = 1372
        CHECK(panel.x == 1372);
        CHECK(panel.y == 200);
        CHECK(panel.x >= work.x);
    }

    TEST_CASE("T-PNL-04 右侧恰好放不下 — 边界条件" * doctest::test_suite("PlaceResultPanel"))
    {
        // 右侧 Right() 刚好 == work.Right() 算放下；> 算放不下
        // 这里让 panel.x 使得 panel.Right() == work.Right()
        // sel.Right() + gap + panel.w == work.Right()
        // sel.Right() = 1920 - 320 - 8 = 1592
        Rect sel{1492, 200, 100, 80};   // sel.Right() = 1592
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // panel.Right() = 1592 + 8 + 320 = 1920 == work.Right() → 放右侧
        CHECK(panel.x == 1600);
        CHECK(panel.Right() == 1920);
    }

    // ============ 两侧都放不下 → 贴选区内右侧 ============

    TEST_CASE("T-PNL-05 两侧都放不下 — 贴选区内右侧" * doctest::test_suite("PlaceResultPanel"))
    {
        // panel 宽 320；两侧空间都 < 320 + gap → 贴选区内右侧（sel.Right() - w，不含 gap）
        // 右侧：sel.Right() + gap + panel.w > work.Right()
        // 左侧：sel.x - panel.w - gap < work.x
        Rect sel{200, 200, 300, 100};     // sel.x=200, sel.Right()=500
        Rect work{0, 0, 700, 1080};        // work 只有 700 宽

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // 右侧: 500+8+320=828 > 700 → 放不下
        // 左侧: 200-320-8=-128 < 0 → 放不下
        // 第三档：x = sel.Right() - panel.w = 500 - 320 = 180（实现不含 gap）
        CHECK(panel.x == 180);
        CHECK(panel.Right() == sel.Right());  // 面板右边 = 选区右边
        CHECK(panel.x >= work.x);
        CHECK(panel.Right() <= work.Right());
    }

    TEST_CASE("T-PNL-06 左右两侧都放不下 — 选区在屏幕中间且 panel 超宽" * doctest::test_suite("PlaceResultPanel"))
    {
        // sel 居中 1920 屏，panel 宽 1000
        // 右侧：sel.Right() + 8 + 1000 > 1920
        // 左侧：sel.x - 1000 - 8 < 0
        Size bigPanel{1000, 300};
        Rect sel{460, 200, 1000, 100};    // sel 居中 1920
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, bigPanel, work, 8);

        // 贴选区内右侧
        CHECK(panel.Right() <= sel.Right());
        CHECK(panel.Right() <= work.Right());
    }

    // ============ 纵向钳制 ============

    TEST_CASE("T-PNL-07 纵向：选区靠底 — 面板底部钳制在 work" * doctest::test_suite("PlaceResultPanel"))
    {
        // sel.y 靠底：panel.y + panel.h 会超过 work.Bottom()
        // 期望：panel.y 被钳制，使得 panel.Bottom() == work.Bottom()
        Rect sel{200, 800, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // panel.y 初始 = sel.y = 800；panel.Bottom() = 800 + 400 = 1200 > 1080
        // 应该钳制：panel.y = 1080 - 400 = 680
        CHECK(panel.y == 680);
        CHECK(panel.Bottom() == 1080);
        CHECK(panel.Right() <= work.Right());
    }

    TEST_CASE("T-PNL-08 纵向：选区靠顶 — panel.y 钳制到 work.y" * doctest::test_suite("PlaceResultPanel"))
    {
        Rect sel{200, 10, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // panel.y 初始 = sel.y = 10；panel.y >= work.y = 0，应该 OK
        // 但如果 sel.y < 0 呢？
        CHECK(panel.y >= work.y);
        CHECK(panel.Right() <= work.Right());
    }

    TEST_CASE("T-PNL-09 纵向：选区靠顶（负坐标 work）" * doctest::test_suite("PlaceResultPanel"))
    {
        // 多显示器：work 从 (-1920, 0) 到 (1920, 1080)
        // sel 在左屏顶部：sel.y 刚好 0
        Rect sel{-1800, 5, 100, 80};
        Rect work{-1920, 0, 3840, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        CHECK(panel.y >= work.y);   // 0
        CHECK(panel.Bottom() <= work.Bottom());
    }

    TEST_CASE("T-PNL-10 纵向：面板比工作区还高 — 贴 work 顶部 + 面板比 work 宽时缩窄" * doctest::test_suite("PlaceResultPanel"))
    {
        // panel 高 2000，work 只有 1080 → panel.y = work.y
        Size hugePanel{2500, 2000};   // 宽也比 work 宽
        Rect sel{200, 200, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, hugePanel, work, 8);

        // 面板比工作区还宽 → 缩窄到 work.w
        CHECK(panel.w == 1920);
        // panel.y = work.y = 0（贴顶部）
        CHECK(panel.y == 0);
        // 水平：缩窄后 x=0（贴 work 左边）
        CHECK(panel.x == 0);
    }

    // ============ 负坐标工作区 ============

    TEST_CASE("T-PNL-11 负坐标 work — 右侧放得下" * doctest::test_suite("PlaceResultPanel"))
    {
        // 多显示器：左屏在 (-1920, 0) 到 (0, 1080)，右屏 (0, 0) 到 (1920, 1080)
        Rect sel{-1500, 200, 100, 80};
        Rect work{-1920, 0, 3840, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        CHECK(panel.x == sel.Right() + 8);   // -1400 + 8 = -1392
        CHECK(panel.Right() <= work.Right());
        CHECK(panel.x >= work.x);
    }

    TEST_CASE("T-PNL-12 负坐标 work — 右侧放不下换左侧" * doctest::test_suite("PlaceResultPanel"))
    {
        Rect sel{-350, 200, 100, 80};
        Rect work{-1920, 0, 3840, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // 右侧：sel.Right() + 8 + 320 = -250 + 328 = 78 → 其实放得下？
        // 换 sel 到右屏靠右
        sel = Rect{1600, 200, 100, 80};
        panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // 右侧：1700 + 8 + 320 = 2028 > 1920（右屏右边）→ 放不下
        // 左侧：1600 - 320 - 8 = 1272 → 放左侧
        CHECK(panel.x == 1272);
        CHECK(panel.y == 200);
    }

    // ============ 综合 ============

    TEST_CASE("T-PNL-13 综合：右屏靠右下 — 右侧放不下换左侧 + 纵向钳制" * doctest::test_suite("PlaceResultPanel"))
    {
        // sel 在右屏靠右且靠下
        Rect sel{1700, 750, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // 右侧放不下 → 左侧：panel.x = 1700 - 320 - 8 = 1372
        CHECK(panel.x == 1372);

        // 纵向：panel.y = 750；panel.Bottom() = 750 + 400 = 1150 > 1080 → 钳制
        // panel.y = 1080 - 400 = 680
        CHECK(panel.y == 680);
        CHECK(panel.Bottom() == 1080);
    }

    TEST_CASE("T-PNL-14 gap 参数生效" * doctest::test_suite("PlaceResultPanel"))
    {
        Rect sel{200, 200, 100, 80};
        Rect work{0, 0, 1920, 1080};

        Rect panel_small = PlaceResultPanel(sel, kPanelSize, work, 4);
        Rect panel_large = PlaceResultPanel(sel, kPanelSize, work, 20);

        CHECK(panel_small.x == sel.Right() + 4);
        CHECK(panel_large.x == sel.Right() + 20);
    }

    TEST_CASE("T-PNL-15 选区占满屏幕 — 两侧都放不下贴选区内右侧 + 纵向钳制" * doctest::test_suite("PlaceResultPanel"))
    {
        Rect sel{0, 0, 1920, 1080};    // 全屏选区
        Rect work{0, 0, 1920, 1080};

        Rect panel = PlaceResultPanel(sel, kPanelSize, work, 8);

        // 右侧：1920 + 8 + 320 = 2248 > 1920 → 放不下
        // 左侧：0 - 320 - 8 = -328 < 0 → 放不下
        // → 第三档：x = sel.Right() - panel.w = 1920 - 320 = 1600（面板右边 = 选区右边）
        CHECK(panel.Right() == sel.Right());
        CHECK(panel.Right() <= work.Right());
        // 纵向：panel.Bottom() = 0 + 400 = 400 <= 1080 → 不钳制
        CHECK(panel.y == 0);
    }

} // TEST_SUITE
