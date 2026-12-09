// 阶段 3a 编码 Agent 自己的冒烟用例（A1～A4、A6）
// 完整覆盖由测试 Agent（test_trae/）负责，这里只做最基本的回归保护。

#include <doctest/doctest.h>

#include <cstring>
#include <string>

#include "annotate/Style.h"
#include "annotate/Annotation.h"
#include "annotate/AnnotationStack.h"
#include "annotate/Arrow.h"
#include "annotate/Mosaic.h"
#include "capture/Image.h"
#include "annotate/Exporter.h"

using namespace snaplite::annotate;

// ============ A1 Style ============

TEST_CASE("Style: 常量与接口一致")
{
    CHECK(kPalette[0] == 0xE53935u);
    CHECK(kPalette[1] == 0xFBC02Du);
    CHECK(kPalette[2] == 0x43A047u);
    CHECK(kPalette[3] == 0x1E88E5u);
    CHECK(kPalette[4] == 0x212121u);
    CHECK(kPalette[5] == 0xFFFFFFu);

    CHECK(kLineWidthDip[0] == 2);
    CHECK(kLineWidthDip[1] == 4);
    CHECK(kLineWidthDip[2] == 8);
    CHECK(kFontSizeDip[0] == 14);
    CHECK(kFontSizeDip[1] == 20);
    CHECK(kFontSizeDip[2] == 28);
    CHECK(kMosaicCellPx[0] == 8);
    CHECK(kMosaicCellPx[1] == 12);
    CHECK(kMosaicCellPx[2] == 18);
}

TEST_CASE("Style: Sanitize 回退规则")
{
    StyleState s;
    s.color = 0x123456;          // 不在调色板
    s.thickness = 3;
    s.fontSize = -1;
    const StyleState fixed = Sanitize(s);
    CHECK(fixed.color == 0xE53935u);
    CHECK(fixed.thickness == 1);
    CHECK(fixed.fontSize == 1);

    StyleState ok;
    ok.color = 0x1E88E5;
    ok.thickness = 2;
    ok.fontSize = 0;
    const StyleState same = Sanitize(ok);
    CHECK(same.color == 0x1E88E5u);
    CHECK(same.thickness == 2);
    CHECK(same.fontSize == 0);
}

TEST_CASE("Style: DipToPx 各 DPI")
{
    CHECK(DipToPx(2, 96) == 2);
    CHECK(DipToPx(1, 120) == 1);     // 1.25 → 1
    CHECK(DipToPx(2, 120) == 3);     // 2.5 → 3（四舍五入）
    CHECK(DipToPx(14, 144) == 21);   // 21
    CHECK(DipToPx(8, 192) == 16);
    CHECK(DipToPx(5, 0) == 5);       // dpi 0 按 96
}

// ============ A2 Annotation + Stack ============

TEST_CASE("Annotation: IsMeaningful 各类型阈值")
{
    Annotation a;
    CHECK_FALSE(IsMeaningful(a));   // None

    a.type = Tool::Rect;
    a.p1 = PointF{0, 0};
    a.p2 = PointF{3, 3};
    CHECK_FALSE(IsMeaningful(a));
    a.p2 = PointF{4, 4};
    CHECK(IsMeaningful(a));
    a.p2 = PointF{100, 3};          // 宽或高 > 3 即可
    CHECK(IsMeaningful(a));

    a = Annotation{};
    a.type = Tool::Ellipse;
    a.p1 = PointF{10, 10};
    a.p2 = PointF{10, 13};
    CHECK_FALSE(IsMeaningful(a));
    a.p2 = PointF{10, 14};
    CHECK(IsMeaningful(a));

    a = Annotation{};
    a.type = Tool::Arrow;
    a.p1 = PointF{0, 0};
    a.p2 = PointF{3, 0};
    CHECK_FALSE(IsMeaningful(a));
    a.p2 = PointF{4, 0};
    CHECK(IsMeaningful(a));

    a = Annotation{};
    a.type = Tool::Pen;
    a.points = {PointF{0, 0}, PointF{1, 1}};
    CHECK_FALSE(IsMeaningful(a));
    a.points.push_back(PointF{2, 2});
    CHECK(IsMeaningful(a));

    a = Annotation{};
    a.type = Tool::Text;
    a.text = L"   \t\r\n";
    CHECK_FALSE(IsMeaningful(a));
    a.text = L" 好 ";
    CHECK(IsMeaningful(a));

    a = Annotation{};
    a.type = Tool::Mosaic;
    CHECK_FALSE(IsMeaningful(a));
    a.cells.push_back(MosaicCell{0, 0, 0xFF000000});
    CHECK(IsMeaningful(a));
}

TEST_CASE("AnnotationStack: 拒收、撤销与顺序")
{
    AnnotationStack stack;
    CHECK(stack.Empty());
    CHECK_FALSE(stack.Undo());

    Annotation bad;
    bad.type = Tool::Rect;   // 0×0
    CHECK_FALSE(stack.Push(bad));
    CHECK(stack.Empty());

    for (int i = 0; i < 3; ++i)
    {
        Annotation a;
        a.type = Tool::Rect;
        a.p1 = PointF{0, 0};
        a.p2 = PointF{static_cast<float>(10 + i), 10};
        CHECK(stack.Push(a));
    }
    REQUIRE(stack.Size() == 3u);
    CHECK(stack.Items()[0].p2.x == 10.0f);
    CHECK(stack.Items()[2].p2.x == 12.0f);

    CHECK(stack.Undo());
    CHECK(stack.Size() == 2u);
    CHECK(stack.Undo());
    CHECK(stack.Undo());
    CHECK(stack.Empty());
    CHECK_FALSE(stack.Undo());

    Annotation a;
    a.type = Tool::Rect;
    a.p1 = PointF{0, 0};
    a.p2 = PointF{20, 20};
    stack.Push(a);
    stack.Clear();
    CHECK(stack.Empty());
}

// ============ A3 Arrow ============

namespace {
float Distance(PointF a, PointF b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}
}

TEST_CASE("Arrow: 水平、垂直、斜向与极短")
{
    // 水平：L = 10 + 3*4 = 22
    const ArrowGeom h = ComputeArrow(PointF{0, 0}, PointF{100, 0}, 4.0f);
    CHECK(h.tip.x == doctest::Approx(100.0f));
    CHECK(h.tip.y == doctest::Approx(0.0f));
    CHECK(h.shaftEnd.x == doctest::Approx(100.0f - 17.6f));
    CHECK(h.shaftEnd.y == doctest::Approx(0.0f));
    CHECK(h.left.y == doctest::Approx(-h.right.y));          // 关于轴对称
    CHECK(h.left.x == doctest::Approx(h.right.x));
    CHECK(Distance(h.tip, h.left) == doctest::Approx(22.0f));
    CHECK(Distance(h.tip, h.right) == doctest::Approx(22.0f));

    // 垂直
    const ArrowGeom v = ComputeArrow(PointF{0, 0}, PointF{0, 100}, 0.0f);   // L = 10
    CHECK(v.shaftEnd.y == doctest::Approx(92.0f));
    CHECK(v.left.x == doctest::Approx(-v.right.x));
    CHECK(v.left.y == doctest::Approx(v.right.y));

    // 斜向 45°：两翼夹角为 2π/7
    const ArrowGeom d = ComputeArrow(PointF{10, 20}, PointF{110, 120}, 4.0f);
    const float a1 = std::atan2(d.left.y - d.tip.y, d.left.x - d.tip.x);
    const float a2 = std::atan2(d.right.y - d.tip.y, d.right.x - d.tip.x);
    float diff = std::fabs(a1 - a2);
    if (diff > 3.14159265358979323846f)
        diff = 2.0f * 3.14159265358979323846f - diff;
    CHECK(diff == doctest::Approx(2.0f * 3.14159265358979323846f / 7.0f).epsilon(0.001));

    // 极短：L 等于线段长度，箭头不反向
    const ArrowGeom s = ComputeArrow(PointF{0, 0}, PointF{5, 0}, 2.0f);
    CHECK(Distance(s.tip, s.shaftEnd) == doctest::Approx(4.0f));   // 0.8 * 5
    CHECK(s.shaftEnd.x >= 0.0f);
    CHECK(s.left.x >= 0.0f);
    CHECK(s.right.x >= 0.0f);
}

// ============ A4 Mosaic ============

namespace {
snaplite::capture::Image SolidImage(int w, int h, uint32_t rgb)
{
    snaplite::capture::Image img = snaplite::capture::Image::Create(w, h);
    for (int y = 0; y < h; ++y)
    {
        uint8_t* row = img.pixels.data() + static_cast<size_t>(y) * img.stride;
        for (int x = 0; x < w; ++x)
        {
            row[x * 4 + 0] = static_cast<uint8_t>(rgb & 0xFF);           // B
            row[x * 4 + 1] = static_cast<uint8_t>((rgb >> 8) & 0xFF);    // G
            row[x * 4 + 2] = static_cast<uint8_t>((rgb >> 16) & 0xFF);   // R
            row[x * 4 + 3] = 0xFF;                                      // A
        }
    }
    return img;
}

bool HasCell(const std::vector<MosaicCell>& cells, int x, int y)
{
    for (const MosaicCell& c : cells)
        if (c.x == x && c.y == y)
            return true;
    return false;
}
}

TEST_CASE("Mosaic: 纯色格、去重与网格对齐")
{
    const auto shot = SolidImage(64, 64, 0x336699);
    MosaicBuilder b(shot, snaplite::capture::Rect{0, 0, 64, 64}, 12);
    b.BrushAt(PointF{6, 6});
    CHECK(HasCell(b.Cells(), 0, 0));
    CHECK(HasCell(b.Cells(), 12, 0));
    CHECK(HasCell(b.Cells(), 0, 12));
    CHECK_FALSE(HasCell(b.Cells(), 12, 12));   // 格心距 16.97 > 15.6

    uint32_t color = 0;
    for (const MosaicCell& c : b.Cells())
        if (c.x == 0 && c.y == 0)
            color = c.bgra;
    CHECK(color == 0xFF336699u);

    const size_t before = b.Cells().size();
    b.BrushAt(PointF{6, 6});
    CHECK(b.Cells().size() == before);         // 同点两次不重复

    // 负坐标也向下取整到 cell 的整数倍
    MosaicBuilder neg(shot, snaplite::capture::Rect{-24, -24, 48, 48}, 12);
    neg.BrushAt(PointF{-18, -18});
    CHECK(HasCell(neg.Cells(), -24, -24));
}

TEST_CASE("Mosaic: BrushTo 快速长距离不断线")
{
    const auto shot = SolidImage(300, 50, 0xFFFFFF);
    MosaicBuilder b(shot, snaplite::capture::Rect{0, 0, 300, 50}, 12);
    b.BrushAt(PointF{5, 5});
    b.BrushTo(PointF{250, 5});

    std::vector<int> xs;
    for (const MosaicCell& c : b.Cells())
        if (c.y == 0)
            xs.push_back(c.x);
    std::sort(xs.begin(), xs.end());
    REQUIRE(xs.size() > 10);
    for (size_t i = 1; i < xs.size(); ++i)
        CHECK(xs[i] - xs[i - 1] == 12);        // 相邻格连通，无空档
}

TEST_CASE("Mosaic: 框选过小、clip 外与 Build 过滤")
{
    const auto shot = SolidImage(64, 64, 0x112233);

    MosaicBuilder small(shot, snaplite::capture::Rect{0, 0, 64, 64}, 12);
    small.SetBox(PointF{10, 10}, PointF{13, 13});   // 3×3
    CHECK(small.Cells().empty());
    CHECK(small.Build(MosaicMode::Box).cells.empty());

    MosaicBuilder outside(shot, snaplite::capture::Rect{0, 0, 10, 10}, 12);
    outside.SetBox(PointF{30, 30}, PointF{40, 40});
    CHECK(outside.Cells().empty());

    MosaicBuilder ok(shot, snaplite::capture::Rect{0, 0, 64, 64}, 12);
    ok.SetBox(PointF{0, 0}, PointF{24, 24});
    const Annotation a = ok.Build(MosaicMode::Box);
    CHECK(a.type == Tool::Mosaic);
    CHECK(a.cell == 12);
    CHECK_FALSE(a.cells.empty());
}

TEST_CASE("Mosaic: CellColor 越界部分不计且 Alpha 为 0xFF")
{
    const auto shot = SolidImage(10, 10, 0x445566);
    CHECK(CellColor(shot, 0, 0, 8) == 0xFF445566u);
    // 右下角只覆盖 (8,8) 一个样点，其余越界
    CHECK(CellColor(shot, 8, 8, 12) == 0xFF445566u);
    // 完全在截图外
    CHECK(CellColor(shot, 100, 100, 8) == 0xFF000000u);
}

// ============ A6 Exporter ============

TEST_CASE("Exporter: 空 items 与 2b 版本逐像素相同")
{
    const auto shot = SolidImage(80, 60, 0x336699);
    const snaplite::capture::Rect sel{10, 10, 40, 30};
    const auto base = ComposeSelection(shot, sel);
    const auto withEmpty = ComposeSelection(shot, sel, {});
    REQUIRE(base.width == withEmpty.width);
    REQUIRE(base.height == withEmpty.height);
    REQUIRE(base.stride == withEmpty.stride);
    CHECK(std::memcmp(base.pixels.data(), withEmpty.pixels.data(), base.pixels.size()) == 0);
}

TEST_CASE("Exporter: 红色矩形边框与平移")
{
    const auto shot = SolidImage(100, 100, 0xFFFFFF);
    const snaplite::capture::Rect sel{10, 20, 40, 40};

    Annotation a;
    a.type = Tool::Rect;
    a.color = 0xE53935;
    a.lineWidth = 4.0f;
    a.p1 = PointF{15.0f, 25.0f};    // 选区坐标
    a.p2 = PointF{35.0f, 45.0f};

    std::wstring error;
    const auto out = ComposeSelection(shot, sel, {a}, &error);
    REQUIRE(error.empty());
    REQUIRE_FALSE(out.Empty());
    CHECK(out.width == 40);
    CHECK(out.height == 40);

    // 边框上边：屏幕 y=25 → 输出 y=5；线宽 4 覆盖 3..7
    CHECK(out.At(20, 5) == 0xFFE53935u);
    // 内部仍是原图（白）
    CHECK(out.At(20, 20) == 0xFFFFFFFFu);
    // 全部不透明
    CHECK((out.At(0, 0) >> 24) == 0xFFu);
    CHECK((out.At(39, 39) >> 24) == 0xFFu);
}

TEST_CASE("Exporter: 马赛克格颜色写入")
{
    const auto shot = SolidImage(64, 64, 0xFFFFFF);
    const snaplite::capture::Rect sel{0, 0, 64, 64};

    Annotation a;
    a.type = Tool::Mosaic;
    a.cell = 8;
    a.cells.push_back(MosaicCell{16, 24, 0xFF112233});

    std::wstring error;
    const auto out = ComposeSelection(shot, sel, {a}, &error);
    REQUIRE(error.empty());
    REQUIRE_FALSE(out.Empty());
    CHECK(out.At(17, 25) == 0xFF112233u);
    CHECK(out.At(0, 0) == 0xFFFFFFFFu);
}

TEST_CASE("Exporter: 失败返回空图并写 error")
{
    const auto shot = SolidImage(20, 20, 0xFFFFFF);
    Annotation a;
    a.type = Tool::Rect;
    a.color = 0xE53935;
    a.lineWidth = 2.0f;
    a.p1 = PointF{1, 1};
    a.p2 = PointF{10, 10};

    std::wstring error;
    const auto out = ComposeSelection(shot, snaplite::capture::Rect{0, 0, 0, 0}, {a}, &error);
    CHECK(out.Empty());
    CHECK_FALSE(error.empty());
}

TEST_CASE("Exporter: 六种类型均可绘制")
{
    const auto shot = SolidImage(100, 100, 0xFFFFFF);
    const snaplite::capture::Rect sel{0, 0, 100, 100};

    std::vector<Annotation> items;
    Annotation rect;
    rect.type = Tool::Rect;
    rect.color = 0xE53935;
    rect.lineWidth = 4;
    rect.p1 = PointF{10, 10};
    rect.p2 = PointF{30, 30};
    items.push_back(rect);

    Annotation ellipse = rect;
    ellipse.type = Tool::Ellipse;
    ellipse.p1 = PointF{35, 10};
    ellipse.p2 = PointF{55, 30};
    items.push_back(ellipse);

    Annotation arrow = rect;
    arrow.type = Tool::Arrow;
    arrow.p1 = PointF{60, 10};
    arrow.p2 = PointF{90, 30};
    items.push_back(arrow);

    Annotation pen;
    pen.type = Tool::Pen;
    pen.color = 0x1E88E5;
    pen.lineWidth = 3;
    pen.points = {PointF{10, 50}, PointF{25, 60}, PointF{40, 50}, PointF{55, 65}};
    items.push_back(pen);

    Annotation text;
    text.type = Tool::Text;
    text.color = 0x212121;
    text.fontSize = 20;
    text.textPos = PointF{10, 70};
    text.text = L"Hi 标注";
    items.push_back(text);

    Annotation mosaic;
    mosaic.type = Tool::Mosaic;
    mosaic.cell = 8;
    mosaic.cells.push_back(MosaicCell{64, 64, 0xFF43A047});
    items.push_back(mosaic);

    std::wstring error;
    const auto out = ComposeSelection(shot, sel, items, &error);
    REQUIRE(error.empty());
    REQUIRE_FALSE(out.Empty());

    // 各类型至少改变了一个像素
    CHECK(out.At(10, 20) != 0xFFFFFFFFu);   // 矩形左边
    CHECK(out.At(35, 20) != 0xFFFFFFFFu);   // 椭圆左边
    const bool arrowPixels = out.At(75, 20) != 0xFFFFFFFFu || out.At(70, 25) != 0xFFFFFFFFu;
    CHECK(arrowPixels);                     // 箭头附近
    bool penPixels = false;                 // 画笔平滑曲线在点附近经过（不一定穿过控制点）
    for (int y = 46; y <= 66 && !penPixels; ++y)
        for (int x = 8; x <= 58; ++x)
            if (out.At(x, y) != 0xFFFFFFFFu) { penPixels = true; break; }
    CHECK(penPixels);
    CHECK(out.At(65, 65) == 0xFF43A047u);   // 马赛克格

    // 文字区域（10,70 起）应有深色像素
    bool textPixels = false;
    for (int y = 70; y < 95 && !textPixels; ++y)
        for (int x = 10; x < 80; ++x)
            if (out.At(x, y) != 0xFFFFFFFFu) { textPixels = true; break; }
    CHECK(textPixels);
}
