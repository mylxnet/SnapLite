#include "capture/Selection.h"

namespace snaplite::capture {
namespace {

int ClampInt(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

bool TouchesLeft(Handle h)   { return h == Handle::TL || h == Handle::L  || h == Handle::BL; }
bool TouchesRight(Handle h)  { return h == Handle::TR || h == Handle::R  || h == Handle::BR; }
bool TouchesTop(Handle h)    { return h == Handle::TL || h == Handle::T  || h == Handle::TR; }
bool TouchesBottom(Handle h) { return h == Handle::BL || h == Handle::B  || h == Handle::BR; }

// 手柄中心：四角为矩形四角（右下角取 Right()-1, Bottom()-1），四边为边的中点
Point HandleCenter(Handle h, Rect r)
{
    switch (h)
    {
    case Handle::TL: return {r.x, r.y};
    case Handle::T:  return {r.x + r.w / 2, r.y};
    case Handle::TR: return {r.Right() - 1, r.y};
    case Handle::R:  return {r.Right() - 1, r.y + r.h / 2};
    case Handle::BR: return {r.Right() - 1, r.Bottom() - 1};
    case Handle::B:  return {r.x + r.w / 2, r.Bottom() - 1};
    case Handle::BL: return {r.x, r.Bottom() - 1};
    case Handle::L:  return {r.x, r.y + r.h / 2};
    default:         return {};
    }
}

bool Near(Point p, Point c, int radius)
{
    const int dx = p.x > c.x ? p.x - c.x : c.x - p.x;
    const int dy = p.y > c.y ? p.y - c.y : c.y - p.y;
    return dx <= radius && dy <= radius;
}

} // namespace

SelectionModel::SelectionModel(Rect bounds)
    : bounds_(bounds)
{
}

SelMode SelectionModel::Mode() const
{
    return mode_;
}

bool SelectionModel::Locked() const
{
    return locked_;
}

void SelectionModel::SetLocked(bool locked)
{
    locked_ = locked;
}

void SelectionModel::Reset()
{
    mode_ = SelMode::Idle;
    sel_ = Rect{};
    before_ = Rect{};
    handle_ = Handle::None;
    locked_ = false;
}

bool SelectionModel::HasSelection() const
{
    return mode_ == SelMode::Adjust || mode_ == SelMode::Move || mode_ == SelMode::Resize;
}

Rect SelectionModel::Current() const
{
    if (mode_ == SelMode::Idle)
        return Rect{};
    return sel_;
}

Handle SelectionModel::HitTest(Point p, int radius) const
{
    if (mode_ == SelMode::Idle || locked_)
        return Handle::None;

    // 角优先于边：选区很小时角和边的手柄可能重叠
    static const Handle order[] = {
        Handle::TL, Handle::TR, Handle::BR, Handle::BL,
        Handle::T, Handle::R, Handle::B, Handle::L,
    };
    for (Handle h : order)
    {
        if (Near(p, HandleCenter(h, sel_), radius))
            return h;
    }
    return Handle::None;
}

void SelectionModel::OnMouseDown(Point p)
{
    start_ = p;

    // 锁定时：手柄、选区内、选区外按下都不改变选区，状态保持不变
    if (locked_)
        return;

    if (mode_ == SelMode::Idle)
    {
        mode_ = SelMode::Drag;
        sel_ = Rect{p.x, p.y, 0, 0};
        return;
    }

    if (mode_ != SelMode::Adjust)
        return;

    handle_ = HitTest(p, kHitRadius);
    if (handle_ != Handle::None)
    {
        before_ = sel_;
        mode_ = SelMode::Resize;
        return;
    }

    if (sel_.Contains(p))
    {
        before_ = sel_;
        mode_ = SelMode::Move;
        return;
    }

    // 选区外：丢弃旧选区，重新框选
    mode_ = SelMode::Drag;
    sel_ = Rect{p.x, p.y, 0, 0};
}

void SelectionModel::OnMouseMove(Point p)
{
    switch (mode_)
    {
    case SelMode::Drag:
        sel_ = Clamp(Normalize(start_, p), bounds_);
        break;

    case SelMode::Move:
    {
        // 保持宽高，整体钳制在 bounds 内
        sel_ = before_;
        sel_.x = ClampInt(before_.x + (p.x - start_.x), bounds_.x, bounds_.Right() - before_.w);
        sel_.y = ClampInt(before_.y + (p.y - start_.y), bounds_.y, bounds_.Bottom() - before_.h);
        break;
    }

    case SelMode::Resize:
    {
        // 被拖的边跟随鼠标，钳制在 bounds 内；越过对边时由 Normalize 翻转
        int l = before_.x;
        int t = before_.y;
        int r = before_.Right();
        int b = before_.Bottom();
        if (TouchesLeft(handle_))   l = p.x;
        if (TouchesRight(handle_))  r = p.x;
        if (TouchesTop(handle_))    t = p.y;
        if (TouchesBottom(handle_)) b = p.y;

        l = ClampInt(l, bounds_.x, bounds_.Right());
        r = ClampInt(r, bounds_.x, bounds_.Right());
        t = ClampInt(t, bounds_.y, bounds_.Bottom());
        b = ClampInt(b, bounds_.y, bounds_.Bottom());
        sel_ = Normalize(Point{l, t}, Point{r, b});
        break;
    }

    default:
        break;
    }
}

void SelectionModel::OnMouseUp(Point /*p*/)
{
    switch (mode_)
    {
    case SelMode::Drag:
        // 宽或高小于 kMinSize：回到 Idle，无选区
        if (sel_.w < kMinSize || sel_.h < kMinSize)
        {
            mode_ = SelMode::Idle;
            sel_ = Rect{};
        }
        else
        {
            mode_ = SelMode::Adjust;
        }
        break;

    case SelMode::Resize:
        // 松开后太小：恢复为拖动前的选区
        if (sel_.w < kMinSize || sel_.h < kMinSize)
            sel_ = before_;
        mode_ = SelMode::Adjust;
        break;

    case SelMode::Move:
        mode_ = SelMode::Adjust;
        break;

    default:
        break;
    }

    handle_ = Handle::None;
}

} // namespace snaplite::capture
