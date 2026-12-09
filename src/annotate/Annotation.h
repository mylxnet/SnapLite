#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "annotate/Style.h"

namespace snaplite::annotate {

struct PointF { float x = 0, y = 0; };

// 马赛克格：左上角为截图坐标，对齐到 cell 的整数倍；bgra 为 0xAARRGGBB（Alpha 恒为 0xFF）
struct MosaicCell { int x, y; uint32_t bgra; };

struct Annotation {
    Tool type = Tool::None;
    uint32_t color = 0;            // 0xRRGGBB
    float lineWidth = 0;           // 物理像素
    PointF p1, p2;                 // Rect / Ellipse / Arrow：起点、终点（Rect/Ellipse 用 Normalize 后的外接矩形）
    std::vector<PointF> points;    // Pen：原始点
    std::wstring text; float fontSize = 0; PointF textPos;   // Text：左上角，fontSize 为物理像素
    int cell = 0; std::vector<MosaicCell> cells;             // Mosaic：格边长（物理像素）与格列表
};

// Rect/Ellipse：外接矩形宽或高 > 3；Arrow：长度 > 3；Pen：点数 > 2；Text：去掉空白后非空；Mosaic：cells 非空
bool IsMeaningful(const Annotation& a);

} // namespace snaplite::annotate
