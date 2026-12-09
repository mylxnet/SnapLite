// 阶段 4b 单元测试：结果面板定位（P1 冒烟用例，对照 stage4_interfaces.md 第 11 节）

#include <doctest/doctest.h>

#include "ui/ResultPanel.h"

using namespace snaplite;

TEST_CASE("T-PNL 右侧放得下")
{
    // 选区右边 300 + 间距 8 → 面板从 308 开始；纵向与选区顶对齐
    const capture::Rect r = ui::PlaceResultPanel(capture::Rect{100, 100, 200, 150},
                                                 capture::Size{320, 200},
                                                 capture::Rect{0, 0, 1920, 1080});
    CHECK(r.x == 308);
    CHECK(r.y == 100);
    CHECK(r.w == 320);
    CHECK(r.h == 200);
}

TEST_CASE("T-PNL 右侧放不下换左侧")
{
    // 右侧 1858 + 320 超出 1920；左侧 1600 - 320 - 8 = 1272
    const capture::Rect r = ui::PlaceResultPanel(capture::Rect{1600, 100, 250, 150},
                                                 capture::Size{320, 200},
                                                 capture::Rect{0, 0, 1920, 1080});
    CHECK(r.x == 1272);
    CHECK(r.y == 100);
}

TEST_CASE("T-PNL 两侧都放不下贴选区内右侧")
{
    // 右侧 508 + 320 > 600，左侧 300 - 320 - 8 < 0 → 面板右边与选区右边对齐：500 - 320 = 180
    const capture::Rect r = ui::PlaceResultPanel(capture::Rect{300, 40, 200, 100},
                                                 capture::Size{320, 200},
                                                 capture::Rect{0, 0, 600, 300});
    CHECK(r.x == 180);
    CHECK(r.Right() == 500);
}

TEST_CASE("T-PNL 纵向钳制在 work 内")
{
    // 选区靠底：100 + 200 > 1080 → 顶对齐后改成 880
    const capture::Rect bottom = ui::PlaceResultPanel(capture::Rect{100, 1000, 200, 50},
                                                      capture::Size{320, 200},
                                                      capture::Rect{0, 0, 1920, 1080});
    CHECK(bottom.y == 880);

    // 选区靠顶（工作区从 100 开始）：顶对齐后钳制到 100
    const capture::Rect top = ui::PlaceResultPanel(capture::Rect{100, 20, 200, 50},
                                                   capture::Size{320, 200},
                                                   capture::Rect{0, 100, 1920, 900});
    CHECK(top.y == 100);
}

TEST_CASE("T-PNL 负坐标工作区")
{
    // 虚拟屏原点可为负：右侧放得下就不动
    const capture::Rect r = ui::PlaceResultPanel(capture::Rect{-1800, 100, 200, 150},
                                                 capture::Size{320, 200},
                                                 capture::Rect{-1920, 0, 1920, 1080});
    CHECK(r.x == -1592);
    CHECK(r.y == 100);
}

TEST_CASE("T-PNL 面板比工作区还高时贴 work 顶部")
{
    const capture::Rect r = ui::PlaceResultPanel(capture::Rect{200, 100, 100, 100},
                                                 capture::Size{320, 500},
                                                 capture::Rect{0, 0, 800, 400});
    CHECK(r.y == 0);
    CHECK(r.x == 308);
}

TEST_CASE("T-PNL 面板比工作区还宽时缩窄并贴左边")
{
    // 右侧 308 + 600 > 500，左侧 100 - 600 - 8 < 0 → 面板缩窄到工作区宽度 500 并贴左边
    const capture::Rect r = ui::PlaceResultPanel(capture::Rect{100, 100, 100, 100},
                                                 capture::Size{600, 200},
                                                 capture::Rect{0, 0, 500, 300});
    CHECK(r.x == 0);
    CHECK(r.w == 500);
    CHECK(r.Right() == 500);
}
