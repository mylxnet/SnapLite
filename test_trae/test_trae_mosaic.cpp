// 阶段 3a 测试 —— MosaicBuilder 与 CellColor（T-MOS）
// 依据：doc/tasks/stage3_interfaces.md 第 4 节
// 覆盖：网格对齐（含负坐标向下取整）、纯色图格色等于原色、BrushAt 半径内格数、
//       同点两次不重复、BrushTo 快速长距离不断线、SetBox 3×3→Build(Box) 为空、
//       clip 外的格不加入、CellColor 越界部分不计

#include <doctest/doctest.h>

#include <cmath>
#include <unordered_set>

#include "capture/Image.h"
#include "capture/Geometry.h"
#include "annotate/Mosaic.h"

using namespace snaplite::capture;
using namespace snaplite::annotate;

namespace {
// 辅助：创建纯色图，A=0xFF
Image MakeSolid(int w, int h, uint8_t R, uint8_t G, uint8_t B) {
    Image img = Image::Create(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = B; p[1] = G; p[2] = R; p[3] = 0xFF;
        }
    }
    return img;
}

// 辅助：把格坐标 (gx, gy) 拼成唯一 key
int64_t Key(int x, int y) { return (int64_t)x * 1000000LL + y; }
} // namespace

// ============ CellColor ============

TEST_CASE("T-MOS-01 CellColor —— 纯色图格色等于原色，Alpha=0xFF" * doctest::test_suite("Mosaic::CellColor"))
{
    Image img = MakeSolid(100, 100, 0xE5, 0x39, 0x35);  // 红色 R=0xE5
    // 在 (20, 20) 处，cell=8，取格左上角 (16, 16)
    uint32_t c = CellColor(img, 16, 16, 8);
    // 应为 0xFFE53935
    CHECK(c == 0xFFE53935);
    // Alpha 必须是 0xFF
    CHECK((c >> 24) == 0xFF);
}

TEST_CASE("T-MOS-02 CellColor —— 越界部分不计（部分格在图外）" * doctest::test_suite("Mosaic::CellColor"))
{
    // 10×10 小图，cell=8，取格左上角 (8, 0) → 格覆盖 x=[8,16), 但图只有 x=[0,10)
    Image img = MakeSolid(10, 10, 0x43, 0xA0, 0x47);
    uint32_t c = CellColor(img, 8, 0, 8);
    // 有效像素只有 x=[8,10)，y=[0,8)；取样是每隔 2 像素，肯定都在图内（y=0~7 都在）
    // 平均色仍应为原色
    CHECK(c == 0xFF43A047);
}

TEST_CASE("T-MOS-03 CellColor —— 完全越界返回值不崩溃" * doctest::test_suite("Mosaic::CellColor"))
{
    Image img = MakeSolid(10, 10, 0xE5, 0x39, 0x35);
    // x=100, y=100, cell=8 → 完全不在 [0,10)×[0,10)
    uint32_t c = CellColor(img, 100, 100, 8);
    // 接口只说"越界部分不计"，完全越界时实现可返回 0 或 0xFF000000 等；
    // 只要不崩溃、Alpha=0xFF 即可接受（实现若返回 0 也 OK）
    // 如果返回非 0，Alpha 必须是 0xFF
    if (c != 0) CHECK((c >> 24) == 0xFF);
}

// ============ 网格对齐 ============

TEST_CASE("T-MOS-04 网格对齐 —— 正常坐标" * doctest::test_suite("Mosaic::grid-align"))
{
    // 点 (17, 25)，cell=8
    // gx = floor(17/8)*8 = floor(2.125)*8 = 16
    // gy = floor(25/8)*8 = floor(3.125)*8 = 24
    // 用 BrushAt 然后查 Cells() 中是否有 (16, 24)
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 8);
    b.BrushAt({17.f, 25.f});

    const auto& cells = b.Cells();
    // 至少有中心格 (16, 24)
    bool found = false;
    for (const auto& cell : cells) {
        if (cell.x == 16 && cell.y == 24) found = true;
    }
    CHECK(found);
}

TEST_CASE("T-MOS-05 网格对齐 —— 负坐标向下取整" * doctest::test_suite("Mosaic::grid-align"))
{
    // 点 (-1, -1)，cell=8
    // gx = floor(-1/8)*8 = floor(-0.125)*8 = -1*8 = -8（向下取整！不是 0）
    // 验证实现用的是 floor 而不是向零截断
    Image img = MakeSolid(200, 200, 0xFF, 0, 0);
    // 注意 clip 包含负坐标区域
    Rect clip{-50, -50, 100, 100};
    MosaicBuilder b(img, clip, 8);
    b.BrushAt({-1.f, -1.f});

    const auto& cells = b.Cells();
    bool found = false;
    for (const auto& cell : cells) {
        if (cell.x == -8 && cell.y == -8) found = true;
    }
    CHECK(found);
}

// ============ BrushAt ============

TEST_CASE("T-MOS-06 BrushAt —— 同点两次不重复" * doctest::test_suite("Mosaic::BrushAt"))
{
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 12);
    b.BrushAt({50.f, 50.f});
    size_t n1 = b.Cells().size();
    b.BrushAt({50.f, 50.f});
    size_t n2 = b.Cells().size();
    CHECK(n1 == n2);
    // 逐格去重验证
    std::unordered_set<int64_t> seen;
    for (const auto& c : b.Cells()) {
        int64_t k = Key(c.x, c.y);
        CHECK(seen.find(k) == seen.end());
        seen.insert(k);
    }
}

TEST_CASE("T-MOS-07 BrushAt —— cell=12 圆心在格心 → 5 个格" * doctest::test_suite("Mosaic::BrushAt"))
{
    // cell=12，半径=12*1.3=15.6
    // 圆心正好在格心 → 中心格心距离 0
    // 上下左右邻格心距离 12 < 15.6 → 加入
    // 对角线格心距离 sqrt(12²+12²)≈16.97 > 15.6 → 不加入
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 12);
    // 圆心 (50, 50)，cell=12 → 最近格心 (48+6, 48+6) = (54, 54)
    // 不对，BrushAt 的实现应该是：先找包含 p 的格 (gx, gy)，其格心 (gx+cell/2, gy+cell/2)
    // 然后检查周围格的格心是否在圆内
    // 其实圆心就是 p 本身，半径 r = cell*1.3
    // 检查每个格：格心在圆内就加入
    // 所以我们设 p=(54, 54)，正好是格 (48, 48) 的格心
    b.BrushAt({54.f, 54.f});

    const auto& cells = b.Cells();
    CHECK(cells.size() >= 5);  // 中心 + 4 方向

    // 验证四个方向格都在
    std::unordered_set<int64_t> keys;
    for (const auto& c : cells) keys.insert(Key(c.x, c.y));
    CHECK(keys.count(Key(48, 48)));    // 中心
    CHECK(keys.count(Key(36, 48)));    // 左
    CHECK(keys.count(Key(60, 48)));    // 右
    CHECK(keys.count(Key(48, 36)));    // 上
    CHECK(keys.count(Key(48, 60)));    // 下
}

TEST_CASE("T-MOS-08 BrushAt —— clip 外的格不加入" * doctest::test_suite("Mosaic::BrushAt"))
{
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    // clip 只有左边一小条 {0, 0, 20, 100}
    Rect clip{0, 0, 20, 100};
    MosaicBuilder b(img, clip, 8);
    // 在 (50, 50) 处 BrushAt，大部分格都在 clip 外
    b.BrushAt({50.f, 50.f});

    const auto& cells = b.Cells();
    for (const auto& c : cells) {
        // 每个格都应与 clip 相交
        bool intersects = (c.x + 8 > clip.x && c.x < clip.Right() &&
                           c.y + 8 > clip.y && c.y < clip.Bottom());
        CHECK(intersects);
    }
}

// ============ BrushTo ============

TEST_CASE("T-MOS-09 BrushTo —— 长距离快速拖动不断线（相邻格连通）" * doctest::test_suite("Mosaic::BrushTo"))
{
    Image img = MakeSolid(200, 50, 0xFF, 0, 0);
    Rect clip{0, 0, 200, 50};
    MosaicBuilder b(img, clip, 8);

    // 从 (0, 25) 快速拖到 (199, 25)，水平 200 像素
    b.BrushAt({0.f, 25.f});  // 先设起点
    b.BrushTo({199.f, 25.f});

    const auto& cells = b.Cells();
    std::unordered_set<int64_t> keys;
    for (const auto& c : cells) keys.insert(Key(c.x, c.y));

    // 从左到右应能按 cell 步进（约 cell/2 步长插值）
    // 期望每隔 ~4px 一个 BrushAt，相邻 BrushAt 的 Brush 范围有重叠
    // 所以格应该从 x=-8 到 x=192 左右连续覆盖
    int minX = 1000000, maxX = -1000000;
    for (const auto& c : cells) {
        if (c.x < minX) minX = c.x;
        if (c.x > maxX) maxX = c.x;
    }
    CHECK(minX <= 0);
    CHECK(maxX >= 192);
    // 相邻 x 坐标差值不应超过 cell（=8）太多
    // 把 x 排序检查
    std::vector<int> xs;
    for (const auto& c : cells) if (c.y == 24 || c.y == 16 || c.y == 32) xs.push_back(c.x);
    std::sort(xs.begin(), xs.end());
    for (size_t i = 1; i < xs.size(); ++i) {
        CHECK(xs[i] - xs[i-1] <= 16);  // 不应该有大间隔
    }
}

TEST_CASE("T-MOS-10 BrushTo —— 短距离只加少量格" * doctest::test_suite("Mosaic::BrushTo"))
{
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 8);
    b.BrushAt({50.f, 50.f});
    size_t before = b.Cells().size();
    b.BrushTo({52.f, 50.f});  // 只移动 2px
    size_t after = b.Cells().size();
    // 最多加很少格，不会暴增
    CHECK(after <= before + 5);
}

// ============ SetBox / Build ============

TEST_CASE("T-MOS-11 SetBox —— 清空后重建（矩形覆盖的格）" * doctest::test_suite("Mosaic::SetBox"))
{
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 8);
    // 先 BrushAt 加点
    b.BrushAt({10.f, 10.f});
    CHECK_FALSE(b.Cells().empty());
    // SetBox 后应该清空再填矩形覆盖的格
    b.SetBox({8.f, 8.f}, {32.f, 32.f});  // 覆盖约 3x3 的格 (8..32 对齐到 8 倍数: 8,16,24,32)
    const auto& cells = b.Cells();
    CHECK_FALSE(cells.empty());
    // 所有格都应在 [8, 32] 覆盖范围内
    for (const auto& c : cells) {
        CHECK(c.x >= 0);   // floor(8/8)*8 = 8, floor(32/8)*8 = 32
        CHECK(c.y >= 0);
        CHECK(c.x < 40);
        CHECK(c.y < 40);
    }
}

TEST_CASE("T-MOS-12 Build(Box) —— SetBox 3×3 → 矩形宽或高 <= 3 时 cells 为空" * doctest::test_suite("Mosaic::Build"))
{
    // 3x3 像素的框：点 (0,0) 到 (3,3)，对齐到 cell=8 → 覆盖格只有 (0,0) 一个
    // 但 Build(Box) 规则是"矩形宽或高 <=3 时 cells 为空"
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 8);
    b.SetBox({0.f, 0.f}, {3.f, 3.f});  // 宽=3, 高=3 → 应该 Build 为空
    Annotation a = b.Build(MosaicMode::Box);
    CHECK(a.type == Tool::Mosaic);
    CHECK(a.cell == 8);
    CHECK(a.cells.empty());
}

TEST_CASE("T-MOS-13 Build(Brush) —— 正常返回" * doctest::test_suite("Mosaic::Build"))
{
    Image img = MakeSolid(100, 100, 0xFF, 0, 0);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 12);
    b.BrushAt({50.f, 50.f});
    Annotation a = b.Build(MosaicMode::Brush);
    CHECK(a.type == Tool::Mosaic);
    CHECK(a.cell == 12);
    CHECK_FALSE(a.cells.empty());
    // cells 数应等于 BrushAt 后的 Cells() 数
    CHECK(a.cells.size() == b.Cells().size());
}

// ============ 同格颜色一致 ============

TEST_CASE("T-MOS-14 同一格多次 BrushAt —— CellColor 缓存，颜色不变" * doctest::test_suite("Mosaic::color-cache"))
{
    Image img = MakeSolid(100, 100, 0x43, 0xA0, 0x47);
    Rect clip{0, 0, 100, 100};
    MosaicBuilder b(img, clip, 8);
    b.BrushAt({5.f, 5.f});   // 覆盖格 (0,0)
    b.BrushAt({9.f, 9.f});   // 也覆盖 (0,0)
    Annotation a = b.Build(MosaicMode::Brush);

    // 找格 (0,0) 的颜色，应该都是 0xFF43A047
    for (const auto& c : a.cells) {
        if (c.x == 0 && c.y == 0) {
            CHECK(c.bgra == 0xFF43A047);
        }
    }
}
