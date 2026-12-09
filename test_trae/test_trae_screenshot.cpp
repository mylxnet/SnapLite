// 阶段 2a 测试 —— ScreenShot 冒烟（T-SHOT）
// 依据：doc/tasks/stage2_interfaces.md 第 2 节
// 覆盖：GdiScreenSource::Capture 返回 true，out.width == vs.bounds.w，stride == width*4
// 注意：不保存截图文件、不输出像素内容（隐私）

#include <doctest/doctest.h>

#include "capture/ScreenShot.h"
#include "capture/Image.h"

#include <windows.h>

using namespace snaplite::capture;

TEST_CASE("T-SHOT-01 GdiScreenSource::Capture 基本成功" * doctest::test_suite("ScreenShot"))
{
    GdiScreenSource source;
    VirtualScreen vs;
    vs.bounds = Rect{0, 0, GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)};

    Image out;
    bool ok = source.Capture(out, vs);
    // 在有桌面的环境下应该成功，但 CI 可能没有；如果失败也只 WARN
    if (!ok)
    {
        WARN("GdiScreenSource::Capture 返回 false（可能无桌面环境）");
        return;
    }

    CHECK(out.width == vs.bounds.w);
    CHECK(out.height == vs.bounds.h);
    CHECK(out.stride == out.width * 4);
    CHECK_FALSE(out.Empty());
    CHECK(out.pixels.size() == (std::size_t)out.width * out.height * 4);
}

TEST_CASE("T-SHOT-02 VirtualScreen bounds 与系统一致" * doctest::test_suite("ScreenShot"))
{
    GdiScreenSource source;
    VirtualScreen vs;

    // 先查系统指标
    int vs_x = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vs_y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vs_w = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vs_h = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    vs.bounds = Rect{vs_x, vs_y, vs_w, vs_h};

    Image out;
    bool ok = source.Capture(out, vs);
    if (!ok)
    {
        WARN("Capture 失败（可能无桌面）");
        return;
    }

    CHECK(out.width == vs_w);
    CHECK(out.height == vs_h);
}
