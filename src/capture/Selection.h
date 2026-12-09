#pragma once

#include "capture/Geometry.h"

namespace snaplite::capture {

// 选区状态机（与 demo 一致）
//   Idle ──按下──▶ Drag ──松开(≥kMinSize)──▶ Adjust ◀──────┐
//     ▲             │                            ├ 拖手柄 → Resize ─┤
//     └──松开(<kMinSize)                             ├ 拖内部 → Move ────┤
//                                                    └ 拖外部 → Drag ────┘
enum class SelMode { Idle, Drag, Adjust, Move, Resize };
enum class Handle  { None, TL, T, TR, R, BR, B, BL, L };

class SelectionModel {
public:
    explicit SelectionModel(Rect bounds);          // bounds = 截图范围 {0,0,W,H}
    void OnMouseDown(Point p);
    void OnMouseMove(Point p);
    void OnMouseUp(Point p);
    void Reset();                                   // 回到 Idle，无选区，解除锁定

    SelMode Mode() const;
    bool HasSelection() const;                      // Adjust 及其子状态下为 true
    Rect Current() const;                           // Drag 中返回实时矩形；无选区返回 Empty
    Handle HitTest(Point p, int radius) const;      // 手柄中心 ±radius（含）；Idle/锁定时返回 None
    void SetLocked(bool locked);                    // 有标注时由上层设为 true（阶段 3 使用）
    bool Locked() const;
    static constexpr int kMinSize = 2;

    // OnMouseDown 判定手柄命中用的半径（像素），与 demo 的 hitHandle 一致
    static constexpr int kHitRadius = 7;

private:
    Rect bounds_;
    SelMode mode_ = SelMode::Idle;
    Rect sel_;          // 当前选区；Drag 中为实时矩形
    Rect before_;       // Move / Resize 开始时的选区
    Point start_;       // 按下点
    Handle handle_ = Handle::None;
    bool locked_ = false;
};

} // namespace snaplite::capture
