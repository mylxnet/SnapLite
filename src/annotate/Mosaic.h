#pragma once

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "annotate/Annotation.h"
#include "capture/Geometry.h"
#include "capture/Image.h"

namespace snaplite::annotate {

// 马赛克数据（PROJECT 6.1 / demo brushAt / boxCells）；纯逻辑，不含图形 API
class MosaicBuilder {
public:
    // shot = 冻结截图；clip = 选区（截图坐标）；cell = 格边长（物理像素）
    MosaicBuilder(const capture::Image& shot, capture::Rect clip, int cell);

    void BrushAt(PointF p);                  // 半径 cell*1.3，格心在圆内的格加入
    void BrushTo(PointF p);                  // 从上一点到 p 按 cell/2 步长插值 BrushAt
    void SetBox(PointF a, PointF b);         // 清空后用矩形覆盖的格重建（框选模式拖动时反复调用）

    const std::vector<MosaicCell>& Cells() const;
    Annotation Build(MosaicMode mode) const; // type=Mosaic，cell，cells；框选且矩形宽或高 <=3 时 cells 为空

private:
    void AddCell(int x, int y);              // 网格坐标；完全在 clip 外或重复时忽略
    uint32_t ColorOf(int x, int y);          // 带 (x,y) 缓存

    const capture::Image& shot_;
    capture::Rect clip_;
    int cell_ = 1;

    std::vector<MosaicCell> cells_;
    std::map<std::pair<int, int>, bool> present_;       // 按 (x,y) 去重
    std::map<std::pair<int, int>, uint32_t> colors_;    // (x,y) → 0xAARRGGBB

    // 框选模式最近一次的矩形（截图坐标，物理像素）
    bool hasBox_ = false;
    float boxLeft_ = 0, boxTop_ = 0, boxRight_ = 0, boxBottom_ = 0;

    // BrushTo 的上一个点
    bool hasLast_ = false;
    PointF last_{};
};

// 格内每隔 2 像素取样求平均，Alpha=0xFF；越界部分不计；返回 0xAARRGGBB
uint32_t CellColor(const capture::Image& shot, int x, int y, int cell);

} // namespace snaplite::annotate
