#pragma once

#include <cstdint>

#include "settings/Settings.h"

namespace snaplite::annotate {

// 标注工具与样式（纯逻辑，不含窗口 / D2D / GDI 调用）
enum class Tool { None, Rect, Ellipse, Arrow, Pen, Text, Mosaic };
enum class MosaicMode { Brush, Box };

// 与 demo、PROJECT 4.2 一致；颜色为 0xRRGGBB
constexpr uint32_t kPalette[6] = {0xE53935, 0xFBC02D, 0x43A047, 0x1E88E5, 0x212121, 0xFFFFFF};
constexpr int kLineWidthDip[3] = {2, 4, 8};      // 细 / 中 / 粗，DIP
constexpr int kFontSizeDip[3]  = {14, 20, 28};   // 小 / 中 / 大，DIP
constexpr int kMosaicCellPx[3] = {8, 12, 18};    // 马赛克格边长，物理像素，不随 DPI

// 对应 Settings 的 annotateColor / annotateThickness / annotateFontSize / mosaicMode
struct StyleState {
    uint32_t color = 0xE53935;      // 必须是 kPalette 之一，否则回退 0xE53935；0xRRGGBB
    int thickness = 1;              // 0..2，越界回退 1
    int fontSize = 1;               // 0..2，越界回退 1
    MosaicMode mosaic = MosaicMode::Brush;
};

// 颜色 / 档位越界时回退默认值（与 PROJECT 4.1 的读取规则一致）
StyleState Sanitize(StyleState s);

// DIP → 物理像素：px = round(dip * dpi / 96)；dpi == 0 按 96 处理
int DipToPx(int dip, unsigned dpi);

// 设置 ↔ 样式（3b 样式记忆）；均经过 Sanitize / 取值校验
StyleState FromSettings(const settings::Settings& s);   // 经 Sanitize
void ToSettings(const StyleState& style, settings::Settings& s);   // mosaicMode 写 L"brush" / L"box"

} // namespace snaplite::annotate
