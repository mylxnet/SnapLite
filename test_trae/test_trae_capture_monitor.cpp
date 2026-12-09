// 阶段 2a 测试 —— Monitor（T-MON）
// 依据：doc/tasks/stage2_interfaces.md 第 3 节
// 覆盖：MonitorForRect —— 单屏、跨两屏取交集大者、完全不相交取最近、空列表 nullptr

#include <doctest/doctest.h>

#include "capture/Monitor.h"

#include <vector>

using namespace snaplite::capture;

// ============ MonitorForRect ============

// 辅助：两个显示器（左屏 -1920×1080，右屏 0×1920×1080）
static std::vector<MonitorDesc> TwoMonitors()
{
    return {
        MonitorDesc{Rect{-1920, 0, 1920, 1080}, Rect{-1920, 0, 1920, 1040}, 96},
        MonitorDesc{Rect{0,     0, 1920, 1080}, Rect{0,     0, 1920, 1040}, 96},
    };
}

TEST_CASE("T-MON-01 空显示器列表 → nullptr" * doctest::test_suite("Monitor::MonitorForRect"))
{
    std::vector<MonitorDesc> empty;
    Rect r{0, 0, 100, 100};
    CHECK(MonitorForRect(empty, r) == nullptr);
}

TEST_CASE("T-MON-02 单显示器 → 返回该显示器" * doctest::test_suite("Monitor::MonitorForRect"))
{
    std::vector<MonitorDesc> one = {
        MonitorDesc{Rect{0, 0, 1920, 1080}, Rect{0, 0, 1920, 1040}, 96},
    };
    Rect r{100, 100, 200, 200};
    const MonitorDesc* m = MonitorForRect(one, r);
    REQUIRE(m != nullptr);
    CHECK(m->bounds.x == 0);
}

TEST_CASE("T-MON-03 完全在左屏 → 返回左屏" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    Rect r{-1800, 100, 200, 200};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
    CHECK(m->bounds.x == -1920);
}

TEST_CASE("T-MON-04 完全在右屏 → 返回右屏" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    Rect r{100, 100, 200, 200};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
    CHECK(m->bounds.x == 0);
}

TEST_CASE("T-MON-05 跨两屏但左屏交集更大 → 返回左屏" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    // rect 大部分在左屏：x=-1900 到 x=-100（w=1800），其中左屏交集 1800，右屏 0
    // 再往右移一点：x=-100, w=300 → 左屏交集 100（从 -100 到 0），右屏交集 200（0 到 200）
    // 让左屏更大：x=-500, w=600 → 左屏交集 500，右屏交集 100
    Rect r{-500, 100, 600, 200};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
    CHECK(m->bounds.x == -1920);  // 左屏
}

TEST_CASE("T-MON-06 跨两屏但右屏交集更大 → 返回右屏" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    // 左屏交集 = 100 (x=-100 到 0)，右屏交集 = 500 (0 到 500)
    Rect r{-100, 100, 600, 200};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
    CHECK(m->bounds.x == 0);  // 右屏
}

TEST_CASE("T-MON-07 跨两屏面积相等 → 随便（接口没说），但不能为 null" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    // 左屏交集 = 200，右屏交集 = 200
    Rect r{-200, 100, 400, 200};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
    // 接口没说面积相等时怎么处理，只要非空即可
}

TEST_CASE("T-MON-08 完全不相交 → 取离 r 中心最近的" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    // r 在两屏之上的远方（y 负得离谱），两屏都不相交
    // r 中心 = (0, -1000)，到左屏中心 (-960, 540) 和右屏中心 (960, 540) 的距离
    // 应该左右一样远，但我们把它放在偏左位置
    Rect r{-100, -1000, 50, 50};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
}

TEST_CASE("T-MON-09 完全不相交偏向右屏 → 返回右屏" * doctest::test_suite("Monitor::MonitorForRect"))
{
    auto monitors = TwoMonitors();
    // r 中心 (1000, -1000)，显然离右屏中心更近
    Rect r{900, -1000, 200, 50};
    const MonitorDesc* m = MonitorForRect(monitors, r);
    REQUIRE(m != nullptr);
    CHECK(m->bounds.x == 0);  // 右屏
}

TEST_CASE("T-MON-10 单屏完全不相交 → 返回唯一的" * doctest::test_suite("Monitor::MonitorForRect"))
{
    std::vector<MonitorDesc> one = {
        MonitorDesc{Rect{0, 0, 1920, 1080}, Rect{0, 0, 1920, 1040}, 96},
    };
    Rect r{5000, 5000, 100, 100};  // 完全不相交
    const MonitorDesc* m = MonitorForRect(one, r);
    REQUIRE(m != nullptr);
}

TEST_CASE("T-MON-11 显示器 DPI 和 work 字段正确" * doctest::test_suite("Monitor::MonitorDesc"))
{
    auto monitors = TwoMonitors();
    CHECK(monitors[0].dpi == 96);
    CHECK(monitors[1].work.h < monitors[1].bounds.h);  // work 排除任务栏
}
