#include "capture/OverlayWindow.h"

#include <windowsx.h>

#include <cmath>
#include <cwchar>

#include "ui/OverlayLayout.h"
#include "util/Logger.h"

namespace snaplite::capture {
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteOverlayWindow";

// 与 demo 一致的配色
const D2D1_COLOR_F kBlack{0.0f, 0.0f, 0.0f, 1.0f};
const D2D1_COLOR_F kMask{0.0f, 0.0f, 0.0f, 0.45f};                 // rgba(0,0,0,0.45)
const D2D1_COLOR_F kAccent{75.0f / 255.0f, 63.0f / 255.0f, 227.0f / 255.0f, 1.0f};   // #4B3FE3
const D2D1_COLOR_F kWhite{1.0f, 1.0f, 1.0f, 1.0f};
const D2D1_COLOR_F kPanelBg{20.0f / 255.0f, 22.0f / 255.0f, 28.0f / 255.0f, 0.8f};  // rgba(20,22,28,.8)

// 未开始框选时的顶部提示（文案与 demo 一致，中间为全角空格）
constexpr const wchar_t* kHintText = L"拖拽框选截图区域\u3000ESC 取消";

D2D1_RECT_F ToRectF(Rect r)
{
    return D2D1_RECT_F{static_cast<float>(r.x), static_cast<float>(r.y),
                       static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
}

bool Same(Rect a, Rect b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// 手柄中心：与 SelectionModel::HitTest 的规则 8 保持一致（整数坐标，保证手柄边缘清晰）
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

const wchar_t* CursorFor(Handle h)
{
    switch (h)
    {
    case Handle::TL:
    case Handle::BR: return IDC_SIZENWSE;
    case Handle::TR:
    case Handle::BL: return IDC_SIZENESW;
    case Handle::T:
    case Handle::B:  return IDC_SIZENS;
    case Handle::L:
    case Handle::R:  return IDC_SIZEWE;
    default:         return IDC_CROSS;
    }
}

} // namespace

OverlayWindow::OverlayWindow(HINSTANCE instance, Image shot, const VirtualScreen& vs,
                             std::vector<MonitorDesc> monitors)
    : instance_(instance),
      shot_(std::move(shot)),
      virtualRect_(vs.bounds),
      screen_(Rect{0, 0, vs.bounds.w, vs.bounds.h}),
      monitors_(std::move(monitors)),
      selection_(Rect{0, 0, vs.bounds.w, vs.bounds.h})
{
}

OverlayWindow::~OverlayWindow()
{
    Shutdown();
}

bool OverlayWindow::Create()
{
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &OverlayWindow::WndProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    wc.lpszClassName = kWindowClass;
    if (RegisterClassExW(&wc))
    {
        classRegistered_ = true;
    }
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册遮罩窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }

    // WS_POPUP + 置顶工具窗口，覆盖虚拟屏的物理像素矩形
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kWindowClass, L"SnapLite 截图",
                            WS_POPUP, virtualRect_.x, virtualRect_.y, virtualRect_.w, virtualRect_.h,
                            nullptr, nullptr, instance_, this);
    if (!hwnd_)
    {
        log::ErrorW(L"创建遮罩窗口失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }

    // 先截图再建窗口；窗口建好后准备 D2D 目标和截图位图，首次显示即为完整画面
    bool ok = d2d_.Initialize() && d2d_.CreateTarget(hwnd_, screen_.w, screen_.h);
    if (ok)
    {
        bitmap_ = d2d_.CreateBitmap(shot_);
        ok = bitmap_ != nullptr;
    }
    if (!ok)
    {
        log::ErrorW(L"初始化 Direct2D 或创建截图位图失败，截图会话中止");
        Shutdown();
        return false;
    }
    return true;
}

void OverlayWindow::Run()
{
    if (!hwnd_)
        return;

    ShowWindow(hwnd_, SW_SHOW);

    // 抢占前台和键盘焦点（ESC / Enter 需要焦点才能收到）
    {
        HWND foreground = GetForegroundWindow();
        const DWORD selfThread = GetCurrentThreadId();
        const DWORD fgThread = GetWindowThreadProcessId(foreground, nullptr);
        const BOOL attached = fgThread != 0 && fgThread != selfThread &&
                              AttachThreadInput(selfThread, fgThread, TRUE);
        SetForegroundWindow(hwnd_);
        BringWindowToTop(hwnd_);
        SetActiveWindow(hwnd_);
        SetFocus(hwnd_);
        if (attached)
            AttachThreadInput(selfThread, fgThread, FALSE);

        if (GetForegroundWindow() != hwnd_)
            log::WarnW(L"遮罩窗口未能取得前台，键盘事件可能收不到");
    }

    bool gotQuit = false;
    MSG msg{};
    while (!ended_)
    {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got == 0)
        {
            gotQuit = true;   // 会话期间收到 WM_QUIT：结束会话，稍后补发
            break;
        }
        if (got < 0)
        {
            log::ErrorW(L"遮罩消息循环 GetMessage 失败，错误码 " + std::to_wstring(GetLastError()));
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (!ended_)
    {
        reason_ = EndReason::Cancelled;
        ended_ = true;
    }

    // 会话结束：立即释放窗口、D2D 资源和全屏位图
    Shutdown();

    if (gotQuit)
        PostQuitMessage(0);
}

void OverlayWindow::Shutdown()
{
    if (bitmap_)
    {
        bitmap_->Release();
        bitmap_ = nullptr;
    }
    d2d_.DestroyTarget();
    shot_ = Image{};
    if (hwnd_)
    {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (classRegistered_)
    {
        UnregisterClassW(kWindowClass, instance_);
        classRegistered_ = false;
    }
    currentCursor_ = nullptr;
}

void OverlayWindow::Finish(EndReason reason)
{
    if (ended_)
        return;

    // 确认和取消都记下结束时的选区：确认时作为结果，取消时仅用于日志
    result_ = selection_.Current();
    reason_ = reason;
    ended_ = true;

    // 在消息处理函数内直接销毁窗口是允许的；调用方之后不得再访问 hwnd_
    Shutdown();
}

double OverlayWindow::ScaleFor(Rect r) const
{
    const MonitorDesc* monitor = MonitorForRect(monitors_, r);
    return monitor ? static_cast<double>(monitor->dpi) / 96.0 : 1.0;
}

// ============ 鼠标 / 键盘 ============

void OverlayWindow::OnMouseDown(Point p, bool doubleClick)
{
    lastMouse_ = p;

    // 双击选区内 → 确认
    if (doubleClick && selection_.Mode() == SelMode::Adjust && selection_.Current().Contains(p))
    {
        Finish(EndReason::Confirmed);
        return;
    }

    SetCapture(hwnd_);
    selection_.OnMouseDown(p);
    RequestPaint();
}

void OverlayWindow::OnMouseUp(Point p)
{
    lastMouse_ = p;
    selection_.OnMouseUp(p);
    if (GetCapture() == hwnd_)
        ReleaseCapture();
    RequestPaint();
}

void OverlayWindow::OnMouseMove(Point p)
{
    lastMouse_ = p;
    selection_.OnMouseMove(p);
    UpdateCursor(p);
    RequestPaint();
}

void OverlayWindow::UpdateCursor(Point p)
{
    HCURSOR cursor = nullptr;
    switch (selection_.Mode())
    {
    case SelMode::Idle:
        cursor = LoadCursorW(nullptr, IDC_CROSS);
        break;

    case SelMode::Adjust:
        if (selection_.Locked())
            cursor = LoadCursorW(nullptr, IDC_ARROW);
        else
        {
            const Handle handle = selection_.HitTest(p, SelectionModel::kHitRadius);
            cursor = LoadCursorW(nullptr, handle != Handle::None ? CursorFor(handle)
                                       : (selection_.Current().Contains(p) ? IDC_SIZEALL : IDC_CROSS));
        }
        break;

    default:
        break;   // Drag / Move / Resize：保持按下时的光标
    }

    if (cursor && cursor != currentCursor_)
    {
        currentCursor_ = cursor;
        if (hwnd_)
            SetCursor(cursor);
    }
}

// ============ 绘制 ============

void OverlayWindow::RequestPaint()
{
    // 只在画面状态变化时才请求重绘；拖动中的多次请求由系统合并
    const Rect now = selection_.Current();
    if (selection_.Mode() == drawnMode_ && Same(now, drawnRect_))
        return;

    drawnMode_ = selection_.Mode();
    drawnRect_ = now;
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void OverlayWindow::RenderFrame()
{
    if (!hwnd_)
        return;

    PAINTSTRUCT ps{};
    BeginPaint(hwnd_, &ps);
    if (d2d_.Target())
    {
        bool recreated = false;
        if (d2d_.Render([this](ID2D1HwndRenderTarget* target) { Draw(target); }, &recreated) &&
            recreated)
        {
            // 渲染目标重建后，旧位图已失效，需要重新创建并再画一次
            bitmap_ = d2d_.CreateBitmap(shot_);
            d2d_.Render([this](ID2D1HwndRenderTarget* target) { Draw(target); }, nullptr);
        }
    }
    EndPaint(hwnd_, &ps);
}

void OverlayWindow::Draw(ID2D1HwndRenderTarget* target)
{
    target->Clear(kBlack);

    // 1. 冻结截图
    if (bitmap_)
    {
        const D2D1_RECT_F full = ToRectF(screen_);
        target->DrawBitmap(bitmap_, full, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, full);
    }

    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    const Rect sel = selection_.Current();
    const bool hasSel = !sel.Empty();

    // 2. 遮罩：选区挖空
    if (ID2D1SolidColorBrush* mask = d2d_.Brush(kMask))
    {
        if (!hasSel)
        {
            target->FillRectangle(ToRectF(screen_), mask);
        }
        else
        {
            const float w = static_cast<float>(screen_.w);
            const float h = static_cast<float>(screen_.h);
            const float l = static_cast<float>(sel.x);
            const float t = static_cast<float>(sel.y);
            const float r = static_cast<float>(sel.Right());
            const float b = static_cast<float>(sel.Bottom());
            if (t > 0.0f)
                target->FillRectangle(D2D1_RECT_F{0.0f, 0.0f, w, t}, mask);
            if (b < h)
                target->FillRectangle(D2D1_RECT_F{0.0f, b, w, h}, mask);
            if (r > l)
            {
                if (l > 0.0f)
                    target->FillRectangle(D2D1_RECT_F{0.0f, t, l, b}, mask);
                if (r < w)
                    target->FillRectangle(D2D1_RECT_F{r, t, w, b}, mask);
            }
        }
    }

    if (hasSel)
    {
        // 3. 选区边框 1.5 px（向内收 0.75，保证画在选区内侧）
        if (ID2D1SolidColorBrush* accent = d2d_.Brush(kAccent))
        {
            D2D1_RECT_F border = ToRectF(sel);
            border.left += 0.75f;
            border.top += 0.75f;
            border.right -= 0.75f;
            border.bottom -= 0.75f;
            target->DrawRectangle(border, accent, 1.5f, nullptr);
        }

        // 4. 8 个手柄：白底、#4B3FE3 边、8×8 px，按选区所在显示器 DPI 缩放；锁定时不画
        if (selection_.HasSelection() && !selection_.Locked())
        {
            ID2D1SolidColorBrush* white = d2d_.Brush(kWhite);
            ID2D1SolidColorBrush* accent = d2d_.Brush(kAccent);
            if (white && accent)
            {
                const double scale = ScaleFor(sel);
                const float half = static_cast<float>(4.0 * scale);
                static const Handle handles[] = {
                    Handle::TL, Handle::T, Handle::TR, Handle::R,
                    Handle::BR, Handle::B, Handle::BL, Handle::L,
                };
                for (Handle h : handles)
                {
                    const Point c = HandleCenter(h, sel);
                    D2D1_RECT_F box{c.x - half, c.y - half, c.x + half, c.y + half};
                    target->FillRectangle(box, white);

                    // 1 px 描边压在最外一圈像素上
                    box.left += 0.5f;
                    box.top += 0.5f;
                    box.right -= 0.5f;
                    box.bottom -= 0.5f;
                    target->DrawRectangle(box, accent, 1.0f, nullptr);
                }
            }
        }

        // 5. 尺寸标签：深色半透明底、白字 12 px Consolas
        const double scale = ScaleFor(sel);
        const std::wstring text = ui::SizeLabelText(sel);
        IDWriteTextFormat* format = d2d_.TextFormat(L"Consolas", static_cast<float>(12.0 * scale));
        Size textSize{};
        if (format && ui::D2DContext::MeasureText(d2d_.WriteFactory(), format, text, textSize))
        {
            const float padX = static_cast<float>(6.0 * scale);
            const float padY = static_cast<float>(2.0 * scale);
            const Size label{ textSize.w + static_cast<int>(padX * 2.0f),
                                  textSize.h + static_cast<int>(padY * 2.0f) };
            const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
            const Rect monitorRect = monitor ? monitor->bounds : screen_;
            const Point pos = ui::SizeLabelPos(sel, label, monitorRect, 4);

            D2D1_RECT_F box{static_cast<float>(pos.x), static_cast<float>(pos.y),
                            static_cast<float>(pos.x + label.w), static_cast<float>(pos.y + label.h)};
            if (ID2D1SolidColorBrush* bg = d2d_.Brush(kPanelBg))
            {
                const D2D1_ROUNDED_RECT rounded{box, 3.0f, 3.0f};
                target->FillRoundedRectangle(rounded, bg);
            }
            if (ID2D1SolidColorBrush* fg = d2d_.Brush(kWhite))
            {
                D2D1_RECT_F textRect{box.left + padX, box.top + padY,
                                     box.left + padX + static_cast<float>(textSize.w),
                                     box.top + padY + static_cast<float>(textSize.h)};
                target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format,
                                  textRect, fg, D2D1_DRAW_TEXT_OPTIONS_NONE);
            }
        }
    }

    // 6. 未开始框选：顶部居中提示
    if (selection_.Mode() == SelMode::Idle)
    {
        const Point center{screen_.w / 2, 0};
        const double scale = ScaleFor(Rect{center.x, center.y, 1, 1});
        IDWriteTextFormat* format = d2d_.TextFormat(L"Microsoft YaHei UI",
                                                    static_cast<float>(13.0 * scale));
        Size textSize{};
        if (format && ui::D2DContext::MeasureText(d2d_.WriteFactory(), format, kHintText, textSize))
        {
            const float padX = static_cast<float>(14.0 * scale);
            const float padY = static_cast<float>(6.0 * scale);
            const float w = static_cast<float>(textSize.w) + padX * 2.0f;
            const float h = static_cast<float>(textSize.h) + padY * 2.0f;
            const float x = (static_cast<float>(screen_.w) - w) / 2.0f;
            const float y = static_cast<float>(14.0 * scale);
            const D2D1_RECT_F box{x, y, x + w, y + h};
            if (ID2D1SolidColorBrush* bg = d2d_.Brush(kPanelBg))
                target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, 4.0f, 4.0f}, bg);
            if (ID2D1SolidColorBrush* fg = d2d_.Brush(kWhite))
            {
                target->DrawTextW(kHintText, static_cast<UINT32>(wcslen(kHintText)), format,
                                  D2D1_RECT_F{x + padX, y + padY, x + padX + static_cast<float>(textSize.w),
                                              y + padY + static_cast<float>(textSize.h)},
                                  fg, D2D1_DRAW_TEXT_OPTIONS_NONE);
            }
        }
    }
}

// ============ 窗口过程 ============

LRESULT CALLBACK OverlayWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    OverlayWindow* self = reinterpret_cast<OverlayWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<OverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self)
        return self->HandleMessage(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT OverlayWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_NCCREATE:
        return DefWindowProcW(hwnd, msg, wp, lp);

    case WM_MOUSEMOVE:
        OnMouseMove(Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            UpdateCursor(lastMouse_);
            if (currentCursor_)
            {
                SetCursor(currentCursor_);
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONDOWN:
        OnMouseDown(Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, false);
        return 0;

    case WM_LBUTTONDBLCLK:
        OnMouseDown(Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, true);
        return 0;

    case WM_LBUTTONUP:
        OnMouseUp(Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_RBUTTONUP:
        // 无选区时右键 → 取消
        if (!selection_.HasSelection() && selection_.Mode() != SelMode::Drag)
            Finish(EndReason::Cancelled);
        return 0;

    case WM_CAPTURECHANGED:
        // 失去鼠标捕获（如被其他窗口抢走）：按在最后位置松开处理，避免卡在拖动状态
        if (GetCapture() != hwnd && hwnd_ == hwnd &&
            selection_.Mode() != SelMode::Idle && selection_.Mode() != SelMode::Adjust)
        {
            selection_.OnMouseUp(lastMouse_);
            RequestPaint();
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            Finish(EndReason::Cancelled);
        }
        else if (wp == VK_RETURN && selection_.HasSelection())
        {
            Finish(EndReason::Confirmed);
        }
        return 0;

    case WM_PAINT:
        RenderFrame();
        return 0;

    case WM_ERASEBKGND:
        return 1;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::capture
