#pragma once
#include <cstdint>

namespace snaplite::record {

// 在 BGRA32 缓冲区（stride 为每行字节数）的 (cx, cy) 处叠加绘制一个半径 radius、
// 不透明度 alpha（0..1）的圆环高亮。cx/cy/radius 越界部分自动裁剪，不访问越界内存。
void DrawPointerRing(uint8_t* bgra, int w, int h, int stride, int cx, int cy, int radius, float alpha);

} // namespace snaplite::record
