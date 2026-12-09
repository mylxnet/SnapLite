#include "annotate/Mosaic.h"

#include <algorithm>
#include <cmath>

namespace snaplite::annotate {
namespace {

// 向下取整的整数除法：负坐标也落到整数倍网格上（demo 的 floor 行为）
int FloorDiv(int value, int divisor)
{
    int q = value / divisor;
    const int r = value % divisor;
    if (r != 0 && ((r < 0) != (divisor < 0)))
        --q;
    return q;
}

} // namespace

uint32_t CellColor(const capture::Image& shot, int x, int y, int cell)
{
    if (cell <= 0)
        cell = 1;

    uint64_t sumR = 0, sumG = 0, sumB = 0;
    int n = 0;
    // 每隔 2 像素取样；完全落在截图外的样点不计
    for (int j = y; j < y + cell; j += 2)
    {
        for (int i = x; i < x + cell; i += 2)
        {
            if (i < 0 || j < 0 || i >= shot.width || j >= shot.height)
                continue;
            const uint8_t* p = shot.pixels.data() + static_cast<size_t>(j) * shot.stride +
                               static_cast<size_t>(i) * 4;
            sumB += p[0];
            sumG += p[1];
            sumR += p[2];
            ++n;
        }
    }

    if (n == 0)
        return 0xFF000000u;   // 完全在截图外：黑（与 demo 的 rgb(0,0,0) 一致）

    const uint32_t r = static_cast<uint32_t>(sumR / n);
    const uint32_t g = static_cast<uint32_t>(sumG / n);
    const uint32_t b = static_cast<uint32_t>(sumB / n);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

MosaicBuilder::MosaicBuilder(const capture::Image& shot, capture::Rect clip, int cell)
    : shot_(shot), clip_(clip), cell_(cell > 0 ? cell : 1)
{
}

void MosaicBuilder::AddCell(int x, int y)
{
    // 格与 clip 完全不相交时不加入；边界相接仍算相交
    if (x + cell_ <= clip_.x || x >= clip_.Right() || y + cell_ <= clip_.y || y >= clip_.Bottom())
        return;

    const auto key = std::make_pair(x, y);
    if (present_.find(key) != present_.end())
        return;
    present_[key] = true;

    cells_.push_back(MosaicCell{x, y, ColorOf(x, y)});
}

uint32_t MosaicBuilder::ColorOf(int x, int y)
{
    const auto key = std::make_pair(x, y);
    auto it = colors_.find(key);
    if (it != colors_.end())
        return it->second;
    const uint32_t color = CellColor(shot_, x, y, cell_);
    colors_[key] = color;
    return color;
}

void MosaicBuilder::BrushAt(PointF p)
{
    const float cell = static_cast<float>(cell_);
    const float radius = cell * 1.3f;   // 笔刷半径（物理像素）

    const int startX = FloorDiv(static_cast<int>(std::floor(p.x - radius)), cell_) * cell_;
    const int startY = FloorDiv(static_cast<int>(std::floor(p.y - radius)), cell_) * cell_;
    const float endX = p.x + radius;
    const float endY = p.y + radius;

    for (int gy = startY; static_cast<float>(gy) <= endY; gy += cell_)
    {
        for (int gx = startX; static_cast<float>(gx) <= endX; gx += cell_)
        {
            const float cx = static_cast<float>(gx) + cell / 2.0f;   // 格心
            const float cy = static_cast<float>(gy) + cell / 2.0f;
            const float dx = cx - p.x;
            const float dy = cy - p.y;
            if (std::sqrt(dx * dx + dy * dy) <= radius)
                AddCell(gx, gy);
        }
    }

    last_ = p;
    hasLast_ = true;
}

void MosaicBuilder::BrushTo(PointF p)
{
    if (!hasLast_)
    {
        // 没有起点时按单点处理，避免从原点拉出一条意外的线
        BrushAt(p);
        return;
    }

    const PointF from = last_;                 // BrushAt 会更新 last_，先保存起点
    const float dx = p.x - from.x;
    const float dy = p.y - from.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    const float step = static_cast<float>(cell_) / 2.0f;   // 步长（物理像素）
    const int n = std::max(1, static_cast<int>(std::ceil(dist / step)));
    for (int i = 1; i <= n; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        BrushAt(PointF{from.x + dx * t, from.y + dy * t});
    }
}

void MosaicBuilder::SetBox(PointF a, PointF b)
{
    cells_.clear();
    present_.clear();

    boxLeft_ = a.x < b.x ? a.x : b.x;
    boxTop_ = a.y < b.y ? a.y : b.y;
    boxRight_ = a.x < b.x ? b.x : a.x;
    boxBottom_ = a.y < b.y ? b.y : a.y;
    hasBox_ = true;

    // 宽或高 <= 3 px 视为无效：保留矩形信息，但不出格
    if (boxRight_ - boxLeft_ <= 3.0f || boxBottom_ - boxTop_ <= 3.0f)
        return;

    const int startX = FloorDiv(static_cast<int>(std::floor(boxLeft_)), cell_) * cell_;
    const int startY = FloorDiv(static_cast<int>(std::floor(boxTop_)), cell_) * cell_;
    for (int gy = startY; static_cast<float>(gy) < boxBottom_; gy += cell_)
        for (int gx = startX; static_cast<float>(gx) < boxRight_; gx += cell_)
            AddCell(gx, gy);
}

const std::vector<MosaicCell>& MosaicBuilder::Cells() const
{
    return cells_;
}

Annotation MosaicBuilder::Build(MosaicMode mode) const
{
    Annotation a;
    a.type = Tool::Mosaic;
    a.cell = cell_;
    a.cells = cells_;

    // 框选模式：矩形宽或高 <= 3 时视为无效
    if (mode == MosaicMode::Box)
    {
        if (!hasBox_ || boxRight_ - boxLeft_ <= 3.0f || boxBottom_ - boxTop_ <= 3.0f)
            a.cells.clear();
    }
    return a;
}

} // namespace snaplite::annotate
