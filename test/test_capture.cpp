// 阶段 2a 编码 Agent 自己的冒烟用例（Geometry / Image / Selection / OverlayLayout）
// 完整覆盖由测试 Agent（test_trae/）负责，这里只做最基本的回归保护。

#include <doctest/doctest.h>

#include "capture/Geometry.h"
#include "capture/Image.h"

using namespace snaplite::capture;

// 接口未给 Rect 定义 operator==，测试里逐字段比较
static bool Same(Rect a, Rect b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

TEST_CASE("Geometry：Normalize 两点转正宽高矩形")
{
    const Rect r = Normalize(Point{30, 50}, Point{10, 20});
    CHECK(r.x == 10);
    CHECK(r.y == 20);
    CHECK(r.w == 20);
    CHECK(r.h == 30);
}

TEST_CASE("Geometry：Clamp 部分越界裁剪，完全在外为空")
{
    const Rect bounds{0, 0, 100, 100};
    const Rect part = Clamp(Rect{-10, 80, 100, 100}, bounds);
    CHECK(part.x == 0);
    CHECK(part.y == 80);
    CHECK(part.w == 90);
    CHECK(part.h == 20);

    CHECK(Clamp(Rect{200, 0, 10, 10}, bounds).Empty());
}

TEST_CASE("Geometry：Intersect 相邻不相交为空")
{
    CHECK(Intersect(Rect{0, 0, 100, 100}, Rect{100, 0, 100, 100}).Empty());
    const Rect r = Intersect(Rect{0, 0, 100, 100}, Rect{50, 50, 100, 100});
    CHECK(r.x == 50);
    CHECK(r.y == 50);
    CHECK(r.w == 50);
    CHECK(r.h == 50);
}

TEST_CASE("Image：Create 全 0，At 越界返回 0")
{
    Image img = Image::Create(4, 3);
    CHECK(img.stride == 16);
    CHECK(img.pixels.size() == 48u);
    CHECK(img.At(0, 0) == 0u);
    CHECK(img.At(3, 2) == 0u);
    CHECK(img.At(4, 0) == 0u);
    CHECK(img.At(0, 3) == 0u);
    CHECK(Image::Create(0, 3).Empty());
}

TEST_CASE("Image：At 按 0xAARRGGBB 取值")
{
    Image img = Image::Create(2, 2);
    uint8_t* p = img.pixels.data() + img.stride + 4;   // (1,1)
    p[0] = 0x11;   // B
    p[1] = 0x22;   // G
    p[2] = 0x33;   // R
    p[3] = 0xFF;   // A
    CHECK(img.At(1, 1) == 0xFF332211u);
}

TEST_CASE("Image：Crop 正常与完全越界")
{
    Image img = Image::Create(10, 10);
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 10; ++x)
        {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = static_cast<uint8_t>(x);
            p[1] = static_cast<uint8_t>(y);
            p[2] = 0;
            p[3] = 0xFF;
        }

    Image part = Crop(img, Rect{2, 3, 4, 5});
    CHECK(part.width == 4);
    CHECK(part.height == 5);
    CHECK(part.stride == 16);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 4; ++x)
            CHECK(part.At(x, y) == img.At(2 + x, 3 + y));

    CHECK(Crop(img, Rect{50, 50, 4, 4}).Empty());
}

// ============ Selection ============

#include "capture/Selection.h"

TEST_CASE("Selection：框选 → Adjust → 松开太小回 Idle")
{
    SelectionModel sel(Rect{0, 0, 100, 100});
    CHECK(sel.Mode() == SelMode::Idle);
    CHECK_FALSE(sel.HasSelection());
    CHECK(sel.Current().Empty());

    sel.OnMouseDown(Point{80, 20});
    CHECK(sel.Mode() == SelMode::Drag);
    CHECK_FALSE(sel.HasSelection());
    sel.OnMouseMove(Point{20, 70});
    CHECK(Same(sel.Current(), Rect{20, 20, 60, 50}));
    sel.OnMouseUp(Point{20, 70});
    CHECK(sel.Mode() == SelMode::Adjust);
    CHECK(sel.HasSelection());
    CHECK(Same(sel.Current(), Rect{20, 20, 60, 50}));

    // 越界部分被钳制
    sel.OnMouseDown(Point{90, 90});
    sel.OnMouseMove(Point{200, -50});
    CHECK(Same(sel.Current(), Rect{90, 0, 10, 90}));

    // 太小：回到 Idle
    sel.OnMouseDown(Point{10, 10});
    sel.OnMouseMove(Point{11, 10});
    sel.OnMouseUp(Point{11, 10});
    CHECK(sel.Mode() == SelMode::Idle);
    CHECK(sel.Current().Empty());
}

TEST_CASE("Selection：Adjust 下手柄 / 内部 / 外部三种按下")
{
    SelectionModel sel(Rect{0, 0, 100, 100});
    sel.OnMouseDown(Point{10, 10});
    sel.OnMouseMove(Point{50, 40});
    sel.OnMouseUp(Point{50, 40});
    CHECK(Same(sel.Current(), Rect{10, 10, 40, 30}));

    SUBCASE("命中右下手柄 → Resize，越过对边翻转")
    {
        CHECK(sel.HitTest(Point{49, 39}, 3) == Handle::BR);
        sel.OnMouseDown(Point{49, 39});
        CHECK(sel.Mode() == SelMode::Resize);
        sel.OnMouseMove(Point{5, 2});
        CHECK(Same(sel.Current(), Rect{5, 2, 5, 8}));
        sel.OnMouseUp(Point{5, 2});
        CHECK(sel.Mode() == SelMode::Adjust);
        CHECK(Same(sel.Current(), Rect{5, 2, 5, 8}));
    }

    SUBCASE("选区内按下 → Move，保持宽高并钳制")
    {
        sel.OnMouseDown(Point{20, 20});
        CHECK(sel.Mode() == SelMode::Move);
        sel.OnMouseMove(Point{500, -500});
        CHECK(Same(sel.Current(), Rect{60, 0, 40, 30}));
        sel.OnMouseUp(Point{500, -500});
        CHECK(sel.Mode() == SelMode::Adjust);
    }

    SUBCASE("选区外按下 → 丢弃旧选区重新 Drag")
    {
        sel.OnMouseDown(Point{80, 80});
        CHECK(sel.Mode() == SelMode::Drag);
        CHECK(sel.Current().Empty());
    }

    SUBCASE("锁定时三种按下都不改变选区")
    {
        sel.SetLocked(true);
        CHECK(sel.HitTest(Point{49, 39}, 7) == Handle::None);
        sel.OnMouseDown(Point{49, 39});
        CHECK(sel.Mode() == SelMode::Adjust);
        sel.OnMouseDown(Point{20, 20});
        sel.OnMouseDown(Point{80, 80});
        sel.OnMouseMove(Point{90, 90});
        CHECK(sel.Mode() == SelMode::Adjust);
        CHECK(Same(sel.Current(), Rect{10, 10, 40, 30}));
        sel.Reset();
        CHECK_FALSE(sel.Locked());
        CHECK(sel.Mode() == SelMode::Idle);
    }
}

TEST_CASE("Selection：8 个手柄中心与半径边界")
{
    SelectionModel sel(Rect{0, 0, 100, 100});
    sel.OnMouseDown(Point{10, 10});
    sel.OnMouseMove(Point{50, 40});
    sel.OnMouseUp(Point{50, 40});   // 选区 {10,10,40,30}

    CHECK(sel.HitTest(Point{10, 10}, 0) == Handle::TL);
    CHECK(sel.HitTest(Point{30, 10}, 0) == Handle::T);
    CHECK(sel.HitTest(Point{49, 10}, 0) == Handle::TR);
    CHECK(sel.HitTest(Point{49, 25}, 0) == Handle::R);
    CHECK(sel.HitTest(Point{49, 39}, 0) == Handle::BR);
    CHECK(sel.HitTest(Point{30, 39}, 0) == Handle::B);
    CHECK(sel.HitTest(Point{10, 39}, 0) == Handle::BL);
    CHECK(sel.HitTest(Point{10, 25}, 0) == Handle::L);

    CHECK(sel.HitTest(Point{17, 10}, 7) == Handle::TL);    // 半径含
    CHECK(sel.HitTest(Point{18, 10}, 7) == Handle::None);  // 超出半径
}

TEST_CASE("Selection：Resize 松开后太小恢复拖动前的选区")
{
    SelectionModel sel(Rect{0, 0, 100, 100});
    sel.OnMouseDown(Point{10, 10});
    sel.OnMouseMove(Point{50, 40});
    sel.OnMouseUp(Point{50, 40});
    CHECK(Same(sel.Current(), Rect{10, 10, 40, 30}));

    sel.OnMouseDown(Point{49, 39});   // BR 手柄
    sel.OnMouseMove(Point{48, 30});
    sel.OnMouseUp(Point{48, 30});
    CHECK(Same(sel.Current(), Rect{10, 10, 38, 20}));

    sel.OnMouseDown(Point{47, 29});   // BR 手柄
    sel.OnMouseMove(Point{11, 60});   // 宽度被压到 1
    sel.OnMouseUp(Point{11, 60});
    CHECK(sel.Mode() == SelMode::Adjust);
    CHECK(Same(sel.Current(), Rect{10, 10, 38, 20}));   // 恢复拖动前
}

// ============ OverlayLayout ============

// 位置用例里把期望点写进 Rect 的 x/y，只比较 x/y
static bool SameRect(Point p, Rect r)
{
    return p.x == r.x && p.y == r.y;
}

#include "ui/OverlayLayout.h"

TEST_CASE("OverlayLayout：尺寸标签位置")
{
    using snaplite::ui::SizeLabelPos;
    const Rect monitor{0, 0, 1920, 1080};
    const Size label{60, 18};

    // 上方放得下：贴左上角上方 4 px
    CHECK(SameRect(SizeLabelPos(Rect{100, 200, 300, 200}, label, monitor), {100, 178, 0, 0}));
    // 刚好放得下：sel.y - h - gap == monitor.y
    CHECK(SameRect(SizeLabelPos(Rect{100, 22, 300, 200}, label, monitor), {100, 0, 0, 0}));
    // 上方放不下：选区内左上角 (x+4, y+4)
    CHECK(SameRect(SizeLabelPos(Rect{100, 21, 300, 200}, label, monitor), {104, 25, 0, 0}));
    // 贴右边：钳制在显示器内
    CHECK(SameRect(SizeLabelPos(Rect{1900, 500, 20, 20}, label, monitor), {1860, 478, 0, 0}));
    // 负坐标副屏
    const Rect left{-1920, 0, 1920, 1080};
    CHECK(SameRect(SizeLabelPos(Rect{-1900, 10, 100, 100}, label, left), {-1896, 14, 0, 0}));   // 上方放不下 → 选区内
}

TEST_CASE("OverlayLayout：尺寸标签文字 W × H")
{
    CHECK(snaplite::ui::SizeLabelText(Rect{0, 0, 100, 50}) == L"100 \u00D7 50");
}

TEST_CASE("OverlayLayout：保存对话框避开选区")
{
    using snaplite::ui::DialogAvoidSelection;
    // 选区右侧空间够：贴右侧，垂直与选区对齐
    CHECK(SameRect(DialogAvoidSelection(Rect{100, 100, 300, 160}, Size{500, 300}, Rect{0, 0, 1920, 1040}),
                   {408, 100, 0, 0}));
    // 右侧放不下、左侧够
    CHECK(SameRect(DialogAvoidSelection(Rect{500, 100, 250, 150}, Size{300, 200}, Rect{0, 0, 800, 600}),
                   {192, 100, 0, 0}));
    // 左右都放不下、下方够
    CHECK(SameRect(DialogAvoidSelection(Rect{500, 100, 1400, 200}, Size{500, 300}, Rect{0, 0, 1920, 1040}),
                   {500, 308, 0, 0}));
    // 四边都放不下：取重叠最小的右下角（重叠仅 8×95）
    CHECK(SameRect(DialogAvoidSelection(Rect{600, 300, 420, 260}, Size{908, 575}, Rect{0, 0, 1920, 1040}),
                   {1012, 465, 0, 0}));
}

// ============ Monitor ============

#include "capture/Monitor.h"

TEST_CASE("Monitor：MonitorForRect 取交集最大、最近、空列表")
{
    std::vector<MonitorDesc> monitors;
    monitors.push_back(MonitorDesc{Rect{0, 0, 1920, 1080}, Rect{0, 0, 1920, 1040}, 96});
    monitors.push_back(MonitorDesc{Rect{1920, 0, 2560, 1440}, Rect{1920, 0, 2560, 1400}, 144});

    CHECK(MonitorForRect(monitors, Rect{100, 100, 50, 50}) == &monitors[0]);
    // 跨两屏：右屏交集 200 列，左屏 100 列
    CHECK(MonitorForRect(monitors, Rect{1820, 100, 300, 50}) == &monitors[1]);
    // 完全不相交：离右屏中心更近
    CHECK(MonitorForRect(monitors, Rect{3000, 2000, 50, 50}) == &monitors[1]);
    CHECK(MonitorForRect({}, Rect{0, 0, 10, 10}) == nullptr);
}

// ============ ScreenShot ============

#include <windows.h>

#include "capture/ScreenShot.h"

TEST_CASE("ScreenShot：GDI 截取整个虚拟屏（冒烟，不保存内容）")
{
    GdiScreenSource source;
    Image img;
    VirtualScreen vs;
    REQUIRE(source.Capture(img, vs));
    CHECK(img.width == vs.bounds.w);
    CHECK(img.height == vs.bounds.h);
    CHECK(img.stride == img.width * 4);
    CHECK(img.pixels.size() == static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 4);
    CHECK(vs.bounds.w == GetSystemMetrics(SM_CXVIRTUALSCREEN));
    CHECK(vs.bounds.x == GetSystemMetrics(SM_XVIRTUALSCREEN));
}

// ============ CaptureSession ============

#include "capture/CaptureSession.h"

TEST_CASE("CaptureSession：初始未运行（串行锁）")
{
    CHECK_FALSE(CaptureSession::IsRunning());
}
