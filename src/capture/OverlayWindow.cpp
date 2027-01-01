#include "capture/OverlayWindow.h"
#include "record/RecordControlBar.h"
#include "record/RecordSettingsPopover.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

#include "annotate/Exporter.h"
#include "annotate/Renderer.h"
#include "ui/OverlayLayout.h"
#include "ui/ResultPanel.h"
#include "util/ImageCodec.h"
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
// v1.0.4 录制框选的顶部提示
constexpr const wchar_t* kRecordHintText = L"拖动选择录制区域；松开后调整选区，再点击左上角「开始录制」，ESC 取消";
constexpr const wchar_t* kArmedHintText = L"可调整选区，点击左上角「开始录制」开始";
// 复制失败时的顶部提示（显示 3 秒）
constexpr const wchar_t* kCopyFailText = L"剪贴板被占用，复制失败，可以改用保存";
constexpr const wchar_t* kSaveFailText = L"无法打开保存对话框，请查看日志";
constexpr const wchar_t* kComposeFailText = L"生成截图失败，请查看日志";
constexpr const wchar_t* kTextEditFailText = L"无法创建文字输入框";
constexpr const wchar_t* kPanelFailText = L"无法打开识别结果面板，请查看日志";

constexpr int kTextEditId = 101;        // 子 EDIT 控件 ID（WM_COMMAND 区分用）

constexpr UINT_PTR kTooltipTimer = 1;   // 悬停 400 ms 后显示提示
constexpr UINT_PTR kCopyHintTimer = 2;   // 复制失败提示显示 3 秒
constexpr UINT_PTR kSaveDialogTimer = 3; // 另存为对话框避开选区的轮询（80 ms）
constexpr UINT_PTR kLivePreviewTimer = 4; // 录制选区实时预览刷新（约 30 FPS）
constexpr DWORD kWdaExcludeFromCapture = 0x00000011; // Win10 2004+ WDA_EXCLUDEFROMCAPTURE

// 动态调用 SetWindowDisplayAffinity：Win10 2004+ 生效，旧系统返回失败由调用方降级并告警
BOOL ApplyDisplayAffinity(HWND hwnd, DWORD affinity)
{
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
    using Fn = BOOL(WINAPI*)(HWND, DWORD);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto fn = user32 ? reinterpret_cast<Fn>(GetProcAddress(user32, "SetWindowDisplayAffinity")) : nullptr;
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    if (!fn)
    {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    return fn(hwnd, affinity);
}

// 识别任务回投消息（RecognizeJob::Start 的参数）
constexpr UINT kMsgJobDone = WM_APP + 101;
constexpr UINT kMsgJobProgress = WM_APP + 102;

// 结果面板阴影（与工具栏 / 属性栏一致的 4 层叠加）
const D2D1_COLOR_F kPanelShadow{0.0f, 0.0f, 0.0f, 0.07f};
constexpr int kPanelShadowLayers = 4;

// 遮罩顶部居中的深色提示条
void DrawTopHint(ui::D2DContext& d2d, ID2D1HwndRenderTarget* target, const wchar_t* text, double scale, int screenW)
{
    IDWriteTextFormat* format = d2d.TextFormat(L"Microsoft YaHei UI", static_cast<float>(13.0 * scale));
    Size textSize{};
    if (!format || !ui::D2DContext::MeasureText(d2d.WriteFactory(), format, text, textSize))
        return;

    const float padX = static_cast<float>(14.0 * scale);
    const float padY = static_cast<float>(6.0 * scale);
    const float w = static_cast<float>(textSize.w) + padX * 2.0f;
    const float h = static_cast<float>(textSize.h) + padY * 2.0f;
    const float x = (static_cast<float>(screenW) - w) / 2.0f;
    const float y = static_cast<float>(14.0 * scale);
    const D2D1_RECT_F box{x, y, x + w, y + h};
    if (ID2D1SolidColorBrush* bg = d2d.Brush(kPanelBg))
        target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, 4.0f, 4.0f}, bg);
    if (ID2D1SolidColorBrush* fg = d2d.Brush(kWhite))
    {
        target->DrawTextW(text, static_cast<UINT32>(wcslen(text)), format,
                          D2D1_RECT_F{x + padX, y + padY, x + padX + static_cast<float>(textSize.w),
                                      y + padY + static_cast<float>(textSize.h)},
                          fg, D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
}

D2D1_RECT_F ToRectF(Rect r)
{
    return D2D1_RECT_F{static_cast<float>(r.x), static_cast<float>(r.y),
                       static_cast<float>(r.Right()), static_cast<float>(r.Bottom())};
}

bool Same(Rect a, Rect b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// 框选马赛克的白色虚线外框（demo setLineDash([4,3])）；线宽 1 物理像素
void DrawDashedRect(ui::D2DContext& d2d, ID2D1RenderTarget* target, D2D1_RECT_F rect,
                    ID2D1SolidColorBrush* brush)
{
    if (!d2d.Factory())
        return;

    D2D1_STROKE_STYLE_PROPERTIES props{};
    props.startCap = D2D1_CAP_STYLE_FLAT;
    props.endCap = D2D1_CAP_STYLE_FLAT;
    props.dashCap = D2D1_CAP_STYLE_FLAT;
    props.lineJoin = D2D1_LINE_JOIN_MITER;
    props.miterLimit = 10.0f;
    props.dashStyle = D2D1_DASH_STYLE_CUSTOM;
    props.dashOffset = 0.0f;

    // 虚线长度以线宽的倍数计；线宽 1 px，所以 4 / 3 即 4 px / 3 px
    const float dashes[2] = {4.0f, 3.0f};
    ID2D1StrokeStyle* style = nullptr;
    const HRESULT hr = d2d.Factory()->CreateStrokeStyle(props, dashes, 2, &style);
    if (FAILED(hr) || !style)
    {
        log::ErrorW(L"创建马赛克虚线线型失败，HRESULT " + std::to_wstring(hr));
        return;
    }

    target->DrawRectangle(rect, brush, 1.0f, style);   // 线宽 1 物理像素
    style->Release();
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

// 工具栏按钮 → 标注工具（非标注按钮返回 Tool::None）
annotate::Tool ToolFor(ui::ToolId id)
{
    switch (id)
    {
    case ui::ToolId::Rect:    return annotate::Tool::Rect;
    case ui::ToolId::Ellipse: return annotate::Tool::Ellipse;
    case ui::ToolId::Arrow:   return annotate::Tool::Arrow;
    case ui::ToolId::Pen:     return annotate::Tool::Pen;
    case ui::ToolId::Text:    return annotate::Tool::Text;
    case ui::ToolId::Mosaic:  return annotate::Tool::Mosaic;
    default:                  return annotate::Tool::None;
    }
}

// 可直接拖拽绘制的工具；文字 / 马赛克在 3b 有各自的交互（见 BeginText / BeginDraw）
bool ToolCanDraw(annotate::Tool tool)
{
    return tool == annotate::Tool::Rect || tool == annotate::Tool::Ellipse ||
           tool == annotate::Tool::Arrow || tool == annotate::Tool::Pen;
}

} // namespace

OverlayWindow::OverlayWindow(HINSTANCE instance, Image shot, const VirtualScreen& vs,
                             std::vector<MonitorDesc> monitors,
                             util::IClipboard* clipboard, util::ISaveDialog* saveDialog,
                             settings::Settings* settings, bool recordMode)
    : instance_(instance),
      shot_(std::move(shot)),
      virtualRect_(vs.bounds),
      screen_(Rect{0, 0, vs.bounds.w, vs.bounds.h}),
      monitors_(std::move(monitors)),
      selection_(Rect{0, 0, vs.bounds.w, vs.bounds.h}),
      clipboard_(clipboard),
      saveDialog_(saveDialog),
      tools_(recordMode ? ui::RecordToolbar() : ui::DefaultToolbar()),
      settings_(settings),
      recordMode_(recordMode),
      livePreviewRequested_(recordMode)
{
    // 会话开始时从当前设置读取样式；没有设置对象时用 StyleState 默认值
    if (settings_)
        style_ = annotate::FromSettings(*settings_);
    initialStyle_ = style_;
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
                            WS_POPUP | WS_CLIPCHILDREN, virtualRect_.x, virtualRect_.y,
                            virtualRect_.w, virtualRect_.h, nullptr, nullptr, instance_, this);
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
    // 识别任务与结果面板：先请求停止并 join，再销毁面板，避免回调用到已销毁窗口
    if (job_)
    {
        job_->Cancel();
        job_.reset();
    }
    ++jobToken_;
    panel_.reset();

    // 会话结束：编辑框未提交的内容随会话丢弃；设置浮层与控制条先销毁
    settingsPopover_.reset();
    armedBar_.reset();
    DestroyEditControl();
    mosaic_.reset();

    // 先停掉定时器、释放实时预览资源与鼠标捕获，再销毁窗口（窗口销毁后 hwnd_ 不可再用）
    StopLivePreview();
    if (hwnd_)
    {
        KillTimer(hwnd_, kTooltipTimer);
        KillTimer(hwnd_, kCopyHintTimer);
        KillTimer(hwnd_, kSaveDialogTimer);
        KillTimer(hwnd_, kLivePreviewTimer);
        if (GetCapture() == hwnd_)
            ReleaseCapture();
    }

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
    hoverTool_ = -1;
    toolbarPressed_ = false;
    styleBarPressed_ = false;
    styleBarRect_ = Rect{};
    styleItems_.clear();
    tooltipVisible_ = false;
    copyHintVisible_ = false;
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

    // 文字编辑中点击编辑框外：先提交；点击编辑框本身时消息由 EDIT 自己处理，不会到这里
    if (edit_)
        CommitText();

    // 面板打开时，在遮罩上按下（拖动选区 / 重新框选）即关闭面板并取消任务；
    // 点在面板上属于子窗口消息，不会到这里
    if (panel_ && panel_->Visible())
        CloseResultPanel(true);

    // 待录制：只允许调整现有选区（内部移动 / 手柄缩放），点选区外不重置选区、不触发绘制 / 双击
    if (armed_)
    {
        const Rect sel = selection_.Current();
        if (selection_.Mode() != SelMode::Adjust || sel.Empty())
            return;
        // 设置浮层打开时，点击遮罩上的任何位置（选区内部或外部）都先收起浮层，不误触发拖动 / 缩放
        if (settingsPopover_)
        {
            settingsPopover_->Destroy();
            settingsPopover_.reset();
            return;
        }
        if (!sel.Contains(p) && selection_.HitTest(p, SelectionModel::kHitRadius) == Handle::None)
            return;
        SetCapture(hwnd_);
        selection_.OnMouseDown(p);
        RequestPaint();
        return;
    }

    // 鼠标在属性栏上：只处理属性栏点击，不影响选区和绘制
    int styleIndex = -1;
    if (PointOnStyleBar(p, &styleIndex))
    {
        styleBarPressed_ = true;
        return;
    }

    // 鼠标在工具栏上：不影响选区（分隔线、内边距同样不把按下传给选区）
    int tool = -1;
    if (ToolbarShown() && PointOnToolbar(p, &tool))
    {
        toolbarPressed_ = true;
        return;
    }

    if (selection_.Mode() == SelMode::Adjust)
    {
        const Rect sel = selection_.Current();

        // 双击选区内 → 复制；选中标注工具时按普通按下处理。
        // 录制模式的框选在松开鼠标后立即进入待录制，不再通过双击开始。
        if (doubleClick && sel.Contains(p) && activeTool_ == annotate::Tool::None)
        {
            if (recordMode_)
                return;
            DoCopy();
            return;
        }

        // 选中标注工具：只响应选区内的按下
        if (activeTool_ != annotate::Tool::None)
        {
            if (!sel.Contains(p))
                return;   // 选区外按下不响应，也不改变选区
            if (activeTool_ == annotate::Tool::Text)
            {
                BeginText(p);
            }
            else if (activeTool_ == annotate::Tool::Mosaic)
            {
                SetCapture(hwnd_);
                BeginDraw(p);
            }
            else if (ToolCanDraw(activeTool_))
            {
                SetCapture(hwnd_);
                BeginDraw(p);
            }
            return;
        }
    }

    SetCapture(hwnd_);
    selection_.OnMouseDown(p);
    RequestPaint();
}

void OverlayWindow::OnMouseUp(Point p)
{
    lastMouse_ = p;

    // 正在绘制：松开即结束，IsMeaningful 由 AnnotationStack 判定
    if (drawing_)
    {
        EndDraw();
        if (GetCapture() == hwnd_)
            ReleaseCapture();
        return;
    }

    // 在属性栏上按下后松开：同一个控件内松开才应用样式
    if (styleBarPressed_)
    {
        styleBarPressed_ = false;
        int index = -1;
        if (PointOnStyleBar(p, &index) && index >= 0 && index < static_cast<int>(styleItems_.size()))
            SetStyle(ui::ApplyStyleItem(style_, styleItems_[static_cast<size_t>(index)]));
        if (!ended_)
            SetHover(-1);
        return;
    }

    // 在工具栏上按下后松开：同一个按钮内松开才触发
    if (toolbarPressed_)
    {
        toolbarPressed_ = false;
        int tool = -1;
        if (ToolbarShown() && PointOnToolbar(p, &tool) && tool >= 0)
            TriggerTool(tool);
        if (!ended_)
            SetHover(ToolbarShown() && PointOnToolbar(p, &tool) ? tool : -1);
        return;
    }

    selection_.OnMouseUp(p);
    if (GetCapture() == hwnd_)
        ReleaseCapture();
    // 录制模式：松开鼠标形成选区后直接进入待录制（设置已在打开会话前确认）
    if (recordMode_ && !armed_ && selection_.Mode() == SelMode::Adjust &&
        !selection_.Current().Empty())
    {
        EnterRecordArmed(recordConfig_);
        return;
    }
    UpdateArmedBar();
    RequestPaint();
}

void OverlayWindow::OnMouseMove(Point p)
{
    lastMouse_ = p;

    // 绘制中：坐标钳制在选区内，鼠标移出选区也继续把终点钉在边缘
    if (drawing_)
    {
        UpdateDraw(p);
        UpdateCursor(p);
        return;
    }

    // 鼠标在属性栏上：光标为箭头，不参与选区操作
    int styleIndex = -1;
    const bool onStyleBar = PointOnStyleBar(p, &styleIndex);
    if (styleBarPressed_ || onStyleBar)
    {
        SetHover(-1);
        UpdateCursor(p);
        return;
    }

    // 鼠标在工具栏上：光标为箭头，不参与选区操作
    int tool = -1;
    const bool onToolbar = ToolbarShown() && PointOnToolbar(p, &tool);
    if (toolbarPressed_ || onToolbar)
    {
        SetHover(onToolbar ? tool : -1);
        UpdateCursor(p);
        return;
    }
    SetHover(-1);

    selection_.OnMouseMove(p);
    UpdateArmedBar();
    UpdateCursor(p);
    RequestPaint();
}

void OverlayWindow::UpdateCursor(Point p)
{
    HCURSOR cursor = nullptr;
    if (toolbarPressed_ || PointOnToolbar(p, nullptr) || styleBarPressed_ || PointOnStyleBar(p, nullptr))
    {
        // 鼠标在工具栏 / 属性栏上（或在上面按住未松开）：箭头
        cursor = LoadCursorW(nullptr, IDC_ARROW);
        if (cursor && cursor != currentCursor_)
        {
            currentCursor_ = cursor;
            if (hwnd_)
                SetCursor(cursor);
        }
        return;
    }

    if (activeTool_ != annotate::Tool::None)
    {
        // 工具选中时：选区内十字（文字为 I 形），选区外箭头
        const bool inside = selection_.Mode() == SelMode::Adjust && selection_.Current().Contains(p);
        cursor = LoadCursorW(nullptr, inside ? (activeTool_ == annotate::Tool::Text ? IDC_IBEAM : IDC_CROSS)
                                             : IDC_ARROW);
    }
    else
    {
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
    }

    if (cursor && cursor != currentCursor_)
    {
        currentCursor_ = cursor;
        if (hwnd_)
            SetCursor(cursor);
    }
}

// ============ 工具栏 ============

bool OverlayWindow::ToolbarShown() const
{
    // 拖动（Move / Resize）过程中隐藏，松开后重新定位；待录制阶段由左上角控制条接管
    return !armed_ && selection_.Mode() == SelMode::Adjust && !selection_.Current().Empty();
}

ui::ToolbarMetrics OverlayWindow::ToolbarMetricsFor(Rect sel) const
{
    return ui::ScaleMetrics(MonitorForRect(monitors_, sel) ? MonitorForRect(monitors_, sel)->dpi : 96u);
}

ui::ToolbarLayout OverlayWindow::ToolbarLayoutFor(Rect sel, const ui::ToolbarMetrics& metrics) const
{
    const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
    const Rect work = monitor ? monitor->work : screen_;
    return ui::PlaceToolbar(sel, ui::ToolbarSize(tools_, metrics), work);
}

bool OverlayWindow::PointOnToolbar(Point p, int* index) const
{
    if (index)
        *index = -1;
    if (!ToolbarShown())
        return false;
    const Rect sel = selection_.Current();
    const ui::ToolbarMetrics metrics = ToolbarMetricsFor(sel);
    const ui::ToolbarLayout layout = ToolbarLayoutFor(sel, metrics);
    if (!layout.rect.Contains(p))
        return false;
    if (index)
        *index = ui::ToolbarHitTest(layout, tools_, metrics, p);
    return true;
}

bool OverlayWindow::StyleBarShown() const
{
    // 工具选中时显示，取消选中隐藏；没有选区时工具栏本身也不显示。
    // 录制模式没有标注工具，属性栏恒不显示
    return !recordMode_ && ToolbarShown() && activeTool_ != annotate::Tool::None && !styleItems_.empty();
}

ui::StyleBarMetrics OverlayWindow::StyleMetricsFor(Rect sel) const
{
    const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
    return ui::ScaleStyleMetrics(monitor ? monitor->dpi : 96u);
}

Rect OverlayWindow::StyleBarRectFor(Rect sel, const ui::ToolbarLayout& toolbar,
                                    const ui::StyleBarMetrics& metrics) const
{
    const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
    const Rect work = monitor ? monitor->work : screen_;
    const unsigned dpi = monitor ? monitor->dpi : 96u;
    const Size bar = ui::StyleBarSize(styleItems_, metrics);
    // 6 DIP 间距换算成物理像素
    return ui::PlaceStyleBar(toolbar.rect, toolbar.place, bar, work, annotate::DipToPx(6, dpi));
}

bool OverlayWindow::PointOnStyleBar(Point p, int* index) const
{
    if (index)
        *index = -1;
    if (!StyleBarShown())
        return false;

    const Rect sel = selection_.Current();
    const ui::StyleBarMetrics metrics = StyleMetricsFor(sel);
    const ui::ToolbarLayout toolbar = ToolbarLayoutFor(sel, ToolbarMetricsFor(sel));
    const Rect rect = StyleBarRectFor(sel, toolbar, metrics);
    if (!rect.Contains(p))
        return false;
    if (index)
        *index = ui::StyleBarHitTest(rect, styleItems_, metrics, p);
    return true;
}

void OverlayWindow::SyncStyleBar()
{
    styleItems_ = ui::BuildStyleBar(activeTool_, style_);
}

void OverlayWindow::SetHover(int index)
{
    if (hoverTool_ == index)
        return;

    hoverTool_ = index;
    tooltipVisible_ = false;
    if (hwnd_)
    {
        KillTimer(hwnd_, kTooltipTimer);
        if (index >= 0)
            SetTimer(hwnd_, kTooltipTimer, 400, nullptr);
    }
    RequestPaint();
}

void OverlayWindow::TriggerTool(int index)
{
    CommitText();   // 切换工具 / 撤销 / 复制 / 保存前先提交文字

    if (index < 0 || index >= static_cast<int>(tools_.size()))
        return;

    SyncToolbar();
    const ui::ToolItem& item = tools_[static_cast<size_t>(index)];
    if (!item.enabled)
        return;   // 禁用按钮不响应

    // 识别按钮自己会先关旧面板；其余按钮（保存 / 取消 / 标注等）先关掉结果面板
    if (item.id != ui::ToolId::Ocr && item.id != ui::ToolId::Qr && panel_)
        CloseResultPanel(true);

    switch (item.id)
    {
    case ui::ToolId::Ocr:
        StartRecognition(ocr::JobKind::Ocr);
        break;
    case ui::ToolId::Qr:
        StartRecognition(ocr::JobKind::Qr);
        break;
    case ui::ToolId::Save:
        DoSave();
        break;
    case ui::ToolId::Cancel:
        Finish(EndReason::Cancelled);
        break;
    case ui::ToolId::Copy:
        DoCopy();
        break;
    case ui::ToolId::Undo:
        annotations_.Undo();
        selection_.SetLocked(!annotations_.Empty());   // 撤销到空时解锁
        SyncToolbar();
        RequestPaint(true);
        break;
    case ui::ToolId::Rect:
    case ui::ToolId::Ellipse:
    case ui::ToolId::Arrow:
    case ui::ToolId::Pen:
    case ui::ToolId::Text:
    case ui::ToolId::Mosaic:
        ToggleTool(ToolFor(item.id));
        break;
    default:
        break;
    }
}

// ============ 标注（3a） ============

void OverlayWindow::SyncToolbar()
{
    for (ui::ToolItem& item : tools_)
    {
        if (item.id == ui::ToolId::Undo)
            item.enabled = !annotations_.Empty();

        const annotate::Tool tool = ToolFor(item.id);
        if (tool != annotate::Tool::None)
            item.checked = tool == activeTool_;
    }
}

void OverlayWindow::ToggleTool(annotate::Tool tool)
{
    // 再点一次同一工具 → 取消选中，回到微调
    activeTool_ = activeTool_ == tool ? annotate::Tool::None : tool;
    SyncStyleBar();
    SyncToolbar();
    UpdateCursor(lastMouse_);
    RequestPaint(true);
}

void OverlayWindow::SetStyle(const annotate::StyleState& style)
{
    style_ = annotate::Sanitize(style);
    styleChanged_ = style_.color != initialStyle_.color || style_.thickness != initialStyle_.thickness ||
                    style_.fontSize != initialStyle_.fontSize || style_.mosaic != initialStyle_.mosaic;

    // 每次属性栏改动后写回内存设置；落盘由 CaptureSession 在会话结束时统一处理
    if (settings_)
        annotate::ToSettings(style_, *settings_);

    SyncStyleBar();
    RequestPaint(true);
}

Point OverlayWindow::ClampToSelection(Point p) const
{
    const Rect sel = selection_.Current();
    if (sel.Empty())
        return p;

    // 绘制坐标钳制在选区内（右 / 下边界取包含值，允许画到最后一像素）
    const int x = p.x < sel.x ? sel.x : (p.x > sel.Right() ? sel.Right() : p.x);
    const int y = p.y < sel.y ? sel.y : (p.y > sel.Bottom() ? sel.Bottom() : p.y);
    return Point{x, y};
}

double OverlayWindow::SelectionDpi() const
{
    const MonitorDesc* monitor = MonitorForRect(monitors_, selection_.Current());
    return monitor ? static_cast<double>(monitor->dpi) : 96.0;
}

void OverlayWindow::BeginDraw(Point p)
{
    const Rect sel = selection_.Current();
    if (sel.Empty())
        return;

    const Point q = ClampToSelection(p);
    const unsigned dpi = static_cast<unsigned>(SelectionDpi() + 0.5);

    drafting_ = annotate::Annotation{};
    drafting_.type = activeTool_;
    drafting_.color = style_.color;                                                          // 0xRRGGBB
    drafting_.lineWidth = static_cast<float>(annotate::DipToPx(annotate::kLineWidthDip[style_.thickness], dpi));
    drafting_.fontSize = static_cast<float>(annotate::DipToPx(annotate::kFontSizeDip[style_.fontSize], dpi));
    drafting_.p1 = annotate::PointF{static_cast<float>(q.x), static_cast<float>(q.y)};
    drafting_.p2 = drafting_.p1;
    if (drafting_.type == annotate::Tool::Pen)
        drafting_.points.push_back(drafting_.p1);

    // 马赛克：创建本次笔画的构造器；格大小由粗细档决定（物理像素，不随 DPI）
    if (drafting_.type == annotate::Tool::Mosaic)
    {
        const int cell = annotate::kMosaicCellPx[style_.thickness];
        mosaicMode_ = style_.mosaic;
        mosaic_ = std::make_unique<annotate::MosaicBuilder>(shot_, sel, cell);
        drafting_.cell = cell;
        if (mosaicMode_ == annotate::MosaicMode::Brush)
            mosaic_->BrushAt(drafting_.p1);
        else
            mosaic_->SetBox(drafting_.p1, drafting_.p1);
        drafting_.cells = mosaic_->Cells();
    }

    drawing_ = true;
    RequestPaint(true);
}

void OverlayWindow::UpdateDraw(Point p)
{
    if (!drawing_)
        return;

    const Point q = ClampToSelection(p);
    const annotate::PointF point{static_cast<float>(q.x), static_cast<float>(q.y)};

    if (drafting_.type == annotate::Tool::Pen)
    {
        if (drafting_.points.empty() ||
            drafting_.points.back().x != point.x || drafting_.points.back().y != point.y)
            drafting_.points.push_back(point);
    }
    else if (drafting_.type == annotate::Tool::Mosaic && mosaic_)
    {
        drafting_.p2 = point;
        if (mosaicMode_ == annotate::MosaicMode::Brush)
            mosaic_->BrushTo(point);
        else
            mosaic_->SetBox(drafting_.p1, point);   // 框选：实时重算覆盖的格
        drafting_.cells = mosaic_->Cells();         // 拖动中即时预览
    }
    else
    {
        drafting_.p2 = point;
    }
    RequestPaint(true);
}

void OverlayWindow::EndDraw()
{
    if (!drawing_)
        return;

    annotate::Annotation a = drafting_;
    drafting_ = annotate::Annotation{};
    drawing_ = false;

    // 马赛克以构造器最终结果入栈（框选矩形宽/高 <= 3 时 cells 为空，IsMeaningful 会拒绝）
    if (a.type == annotate::Tool::Mosaic && mosaic_)
    {
        a = mosaic_->Build(mosaicMode_);
        mosaic_.reset();
    }

    // 太小的标注不入栈；有标注即锁定选区
    annotations_.Push(a);
    selection_.SetLocked(!annotations_.Empty());
    SyncToolbar();
    RequestPaint(true);
}

void OverlayWindow::ShowTopHint(const wchar_t* text)
{
    hintText_ = text;
    copyHintVisible_ = true;
    if (hwnd_)
    {
        if (!SetTimer(hwnd_, kCopyHintTimer, 3000, nullptr))
            log::WarnW(L"创建顶部提示定时器失败，提示将一直显示到下次重绘");
    }
    RequestPaint(true);
}

// ============ 文字标注（3b） ============

void OverlayWindow::BeginText(Point p)
{
    if (edit_)
        CommitText();

    const Rect sel = selection_.Current();
    if (sel.Empty())
        return;

    const Point q = ClampToSelection(p);
    const unsigned dpi = static_cast<unsigned>(SelectionDpi() + 0.5);
    const float fontSize = static_cast<float>(annotate::DipToPx(annotate::kFontSizeDip[style_.fontSize], dpi));
    const double scale = ScaleFor(sel);

    const int width = (std::max)(static_cast<int>(60.0 * scale), 20);
    const int height = static_cast<int>(fontSize * 1.3f) + 4;   // 单行高度，物理像素

    // 初始宽度也不超出选区右边
    const int available = sel.Right() - q.x;
    const int initialWidth = available > 0 && width > available ? available : width;

    // 多行、无边框、白底（WM_CTLCOLOREDIT 提供颜色），Enter 换行
    HWND edit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | ES_NOHIDESEL,
        q.x, q.y, initialWidth, height, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kTextEditId)),
        instance_, nullptr);
    if (!edit)
    {
        const DWORD error = GetLastError();
        log::ErrorW(L"创建文字输入框失败，错误码 " + std::to_wstring(error));
        ShowTopHint(kTextEditFailText);
        return;
    }

    // 字号为物理像素；CreateFontW 的 height 传负值表示字符高度
    HFONT font = CreateFontW(-static_cast<int>(std::lround(fontSize)), 0, 0, 0, FW_NORMAL,
                             FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    if (!font)
    {
        const DWORD error = GetLastError();
        log::ErrorW(L"创建文字输入框字体失败，错误码 " + std::to_wstring(error));
        DestroyWindow(edit);
        ShowTopHint(kTextEditFailText);
        return;
    }

    SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

    // 子类化以拦截 ESC / Ctrl+Enter，并把 this 挂到控件上
    SetLastError(0);
    const LONG_PTR previousData =
        SetWindowLongPtrW(edit, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (previousData == 0 && GetLastError() != 0)
    {
        const DWORD error = GetLastError();
        log::ErrorW(L"文字输入框挂接实例失败，错误码 " + std::to_wstring(error));
        DeleteObject(font);
        DestroyWindow(edit);
        ShowTopHint(kTextEditFailText);
        return;
    }

    SetLastError(0);
    const LONG_PTR previous =
        SetWindowLongPtrW(edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&OverlayWindow::EditProc));
    if (previous == 0 && GetLastError() != 0)
    {
        const DWORD error = GetLastError();
        log::ErrorW(L"文字输入框子类化失败，错误码 " + std::to_wstring(error));
        DeleteObject(font);
        DestroyWindow(edit);
        ShowTopHint(kTextEditFailText);
        return;
    }

    edit_ = edit;
    editProc_ = reinterpret_cast<WNDPROC>(previous);
    editFont_ = font;
    editPos_ = annotate::PointF{static_cast<float>(q.x), static_cast<float>(q.y)};
    editFontPx_ = fontSize;
    editColor_ = style_.color;

    SetFocus(edit_);
    RequestPaint(true);
}

void OverlayWindow::CommitText()
{
    if (!edit_)
        return;

    std::wstring text;
    const int length = GetWindowTextLengthW(edit_);
    if (length > 0)
    {
        std::vector<wchar_t> buffer(static_cast<size_t>(length) + 1, L'\0');
        const int copied = GetWindowTextW(edit_, buffer.data(), length + 1);
        if (copied > 0)
            text.assign(buffer.data(), static_cast<size_t>(copied));
    }

    const annotate::PointF pos = editPos_;
    const float fontSize = editFontPx_;
    const uint32_t color = editColor_;
    DestroyEditControl();

    // EDIT 返回 CRLF；标注内部统一用 LF
    std::wstring normalized;
    normalized.reserve(text.size());
    for (wchar_t ch : text)
    {
        if (ch != L'\r')
            normalized.push_back(ch);
    }

    bool meaningful = false;
    for (wchar_t ch : normalized)
    {
        if (!std::iswspace(static_cast<wint_t>(ch)) && ch != 0x3000)
        {
            meaningful = true;
            break;
        }
    }

    if (meaningful)
    {
        annotate::Annotation a;
        a.type = annotate::Tool::Text;
        a.text = normalized;
        a.fontSize = fontSize;      // 物理像素
        a.color = color;            // 0xRRGGBB
        a.textPos = pos;
        annotations_.Push(a);
        selection_.SetLocked(!annotations_.Empty());
        SyncToolbar();
    }

    if (hwnd_)
        SetFocus(hwnd_);
    RequestPaint(true);
}

void OverlayWindow::DestroyEditControl()
{
    if (edit_)
    {
        // 还原窗口过程后再销毁，避免销毁过程中再进入子类化过程
        if (editProc_)
            SetWindowLongPtrW(edit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(editProc_));
        DestroyWindow(edit_);
        edit_ = nullptr;
    }
    if (editFont_)
    {
        DeleteObject(editFont_);
        editFont_ = nullptr;
    }
    editProc_ = nullptr;
    editPos_ = annotate::PointF{};
    editFontPx_ = 0.0f;
    editColor_ = 0;
}

void OverlayWindow::ResizeEdit()
{
    if (!edit_ || !editFont_)
        return;

    const Rect sel = selection_.Current();
    if (sel.Empty())
        return;

    std::wstring text;
    const int length = GetWindowTextLengthW(edit_);
    if (length > 0)
    {
        std::vector<wchar_t> buffer(static_cast<size_t>(length) + 1, L'\0');
        const int copied = GetWindowTextW(edit_, buffer.data(), length + 1);
        if (copied > 0)
            text.assign(buffer.data(), static_cast<size_t>(copied));
    }

    HDC dc = GetDC(edit_);
    if (!dc)
    {
        log::WarnW(L"文字输入框测量失败：无法取得设备上下文，宽度保持不变");
        return;
    }

    HGDIOBJ oldFont = SelectObject(dc, editFont_);
    int maxWidth = 0;
    int lines = 1;
    bool measured = true;
    size_t begin = 0;
    for (;;)
    {
        const size_t end = text.find(L'\n', begin);
        std::wstring line = text.substr(begin, end == std::wstring::npos ? std::wstring::npos : end - begin);
        if (!line.empty() && line.back() == L'\r')
            line.pop_back();

        SIZE size{};
        if (!GetTextExtentPoint32W(dc, line.c_str(), static_cast<int>(line.size()), &size))
            measured = false;
        else if (size.cx > maxWidth)
            maxWidth = size.cx;

        if (end == std::wstring::npos)
            break;
        begin = end + 1;
        ++lines;
    }
    if (oldFont)
        SelectObject(dc, oldFont);
    else
        log::WarnW(L"文字输入框测量失败：无法选入字体，宽度按已测得内容估算");
    ReleaseDC(edit_, dc);

    if (!measured)
        log::WarnW(L"文字输入框部分行测量失败，宽度按已测得内容估算");

    const double scale = ScaleFor(sel);
    const int padding = static_cast<int>(12.0 * scale);   // 光标与右边距，物理像素
    int width = (std::max)(static_cast<int>(60.0 * scale), maxWidth + padding);

    // 不超出选区右边
    const int available = sel.Right() - static_cast<int>(editPos_.x);
    if (available > 0 && width > available)
        width = available;
    if (width < 1)
        width = 1;

    // 行高 1.3 × 字号 + 4 px（同 demo）
    const int height = static_cast<int>(std::lround(static_cast<double>(lines) * editFontPx_ * 1.3)) + 4;

    if (!SetWindowPos(edit_, nullptr, static_cast<int>(editPos_.x), static_cast<int>(editPos_.y),
                      width, height, SWP_NOZORDER | SWP_NOACTIVATE))
        log::WarnW(L"调整文字输入框大小失败，错误码 " + std::to_wstring(GetLastError()));
}

LRESULT CALLBACK OverlayWindow::EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    OverlayWindow* self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self)
        return self->HandleEditMessage(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT OverlayWindow::HandleEditMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS | DLGC_WANTARROWS | DLGC_WANTCHARS;

    case WM_KEYDOWN:
    {
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        // ESC、Ctrl+Enter 提交；单独 Enter 换行；Ctrl+Z 交给编辑框
        if (wp == VK_ESCAPE || (ctrl && wp == VK_RETURN))
        {
            CommitText();
            return 0;
        }
        break;
    }

    case WM_CHAR:
        // 吞掉 ESC 与 Ctrl+Enter 产生的字符，避免提示音
        if (wp == 27 || ((wp == L'\r' || wp == L'\n') && (GetKeyState(VK_CONTROL) & 0x8000) != 0))
            return 0;
        break;

    default:
        break;
    }

    if (editProc_)
        return CallWindowProcW(editProc_, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void OverlayWindow::DoCopy()
{
    CommitText();   // 复制前提交正在编辑的文字，让它进入导出

    if (selection_.Mode() != SelMode::Adjust)
        return;

    const Rect sel = selection_.Current();
    std::wstring error;
    const Image img = annotate::ComposeSelection(shot_, sel, annotations_.Items(), &error);
    if (img.Empty())
    {
        log::ErrorW(L"复制前生成截图失败：" + error);
        ShowTopHint(kComposeFailText);
        return;
    }

    util::IClipboard& clipboard = clipboard_ ? *clipboard_ : util::SystemClipboard();

    if (util::SetImage(clipboard, hwnd_, img, {}, &error))
    {
        log::InfoW(L"已复制到剪贴板：" + ui::SizeLabelText(sel));
        Finish(EndReason::Copied);
        return;
    }

    // 失败：不退出，在遮罩顶部提示 3 秒
    log::WarnW(L"复制到剪贴板失败：" + error);
    ShowTopHint(kCopyFailText);
}

void OverlayWindow::DoSave()
{
    CommitText();   // 保存前提交正在编辑的文字

    if (selection_.Mode() != SelMode::Adjust)
        return;

    SYSTEMTIME now{};
    GetLocalTime(&now);

    std::wstring path;
    util::ImageFormat format = util::ImageFormat::Png;
    util::ISaveDialog& dialog = saveDialog_ ? *saveDialog_ : util::SystemSaveDialog();
    // 遮罩保持置顶、选区保持可见；对话框以遮罩为 owner，系统保证 owned 窗口显示在遮罩之上
    dialogPlaceAttempts_ = 0;
    dialogPlaceMoves_ = 0;
    SetTimer(hwnd_, kSaveDialogTimer, 80, nullptr);
    const bool chosen = dialog.Show(hwnd_, util::DefaultSaveName(now), path, format);
    KillTimer(hwnd_, kSaveDialogTimer);
    SetForegroundWindow(hwnd_);
    if (!chosen)
    {
        if (dialog.LastFailed())
        {
            // 打不开：顶部提示 3 秒，不再毫无反应
            ShowTopHint(kSaveFailText);
        }
        return;   // 用户取消：回到工具栏
    }

    const Rect sel = selection_.Current();
    std::wstring error;
    const Image img = annotate::ComposeSelection(shot_, sel, annotations_.Items(), &error);
    if (img.Empty())
    {
        log::ErrorW(L"保存前生成截图失败：" + error);
        MessageBoxW(hwnd_, (L"保存失败：" + error).c_str(), L"SnapLite",
                    MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
        return;   // 回到工具栏
    }

    if (util::SaveImageFile(img, format, path, &error))
    {
        savedPath_ = path;
        log::InfoW(L"已保存：" + path);
        Finish(EndReason::Saved);
        return;
    }

    // 保存失败：弹出错误提示，回到工具栏
    log::ErrorW(L"保存截图失败：" + error);
    MessageBoxW(hwnd_, (L"保存失败：" + error).c_str(), L"SnapLite", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

void OverlayWindow::EnterRecordArmed(const record::RecordOptions& options)
{
    recordConfig_ = options;
    livePreviewRequested_ = true;
    armed_ = true;
    selection_.SetLocked(false);     // 待录制允许移动 / 手柄缩放选区
    activeTool_ = annotate::Tool::None;
    drawing_ = false;
    drafting_ = annotate::Annotation{};
    mosaic_.reset();
    DestroyEditControl();
    if (panel_ && panel_->Visible())
        CloseResultPanel(true);
    hoverTool_ = -1;
    tooltipVisible_ = false;
    toolbarPressed_ = false;
    styleBarPressed_ = false;
    SyncStyleBar();

    const Rect sel = selection_.Current();
    unsigned dpi = 96;
    if (const MonitorDesc* monitor = MonitorForRect(monitors_, sel))
        dpi = monitor->dpi;
    settingsPopover_.reset();
    armedBar_ = std::make_unique<record::RecordControlBar>();
    // 开始录制回调（原先为内联 lambda 直接 Finish）：先做最终校验，不通过则展开浮层并定位到出错字段
    if (!armedBar_->CreateReady(instance_, hwnd_, sel, dpi,
                                [this] {
                                    if (!record::ValidateRecordTarget(recordConfig_.dir,
                                                                      recordConfig_.fileName).empty())
                                    {
                                        if (!settingsPopover_ || !settingsPopover_->IsWindow())
                                            ToggleSettingsPopover();
                                        if (settingsPopover_)
                                            settingsPopover_->FocusFirstError();
                                        return;
                                    }
                                    if (settingsPopover_)
                                    {
                                        settingsPopover_->Destroy();
                                        settingsPopover_.reset();
                                    }
                                    Finish(EndReason::Record);
                                },
                                [this] { Finish(EndReason::Cancelled); },
                                [this] { ToggleSettingsPopover(); }))
    {
        log::ErrorW(L"创建待录制控制条失败，取消本次录制");
        armedBar_.reset();
        armed_ = false;
        Finish(EndReason::Cancelled);
        return;
    }
    ShowTopHint(kArmedHintText);
    RequestPaint(true);
}

void OverlayWindow::UpdateArmedBar()
{
    if (!armed_ || !armedBar_)
        return;
    const Rect sel = selection_.Current();
    if (sel.Empty())
        return;
    unsigned dpi = 96;
    if (const MonitorDesc* monitor = MonitorForRect(monitors_, sel))
        dpi = monitor->dpi;
    armedBar_->MoveTo(sel, dpi);
    if (settingsPopover_ && settingsPopover_->IsWindow())
        settingsPopover_->MoveNear(armedBar_->ScreenRect(), dpi);
}

void OverlayWindow::ToggleSettingsPopover()
{
    if (settingsPopover_ && settingsPopover_->IsWindow())
    {
        settingsPopover_->Destroy();
        settingsPopover_.reset();
        return;
    }
    if (!armed_ || !armedBar_)
        return;
    const Rect sel = selection_.Current();
    unsigned dpi = 96;
    if (const MonitorDesc* monitor = MonitorForRect(monitors_, sel))
        dpi = monitor->dpi;
    settingsPopover_ = std::make_unique<record::RecordSettingsPopover>();
    if (!settingsPopover_->Create(instance_, hwnd_, armedBar_->ScreenRect(), dpi, recordConfig_))
    {
        log::ErrorW(L"创建录制设置浮层失败");
        settingsPopover_.reset();
    }
}

void OverlayWindow::StartRecognition(ocr::JobKind kind)
{
    CommitText();   // 正在编辑的文字先提交，避免识别时界面状态不一致

    if (selection_.Mode() != SelMode::Adjust)
        return;
    const Rect sel = selection_.Current();
    if (sel.Empty())
        return;

    // 再点识别 / 二维码：关闭旧面板、取消旧任务，token 递增使旧结果失效
    CloseResultPanel(true);
    const unsigned token = ++jobToken_;

    const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
    const double scale = ScaleFor(sel);

    panel_ = std::make_unique<ui::ResultPanelView>();
    panel_->SetClipboard(clipboard_);
    panel_->SetOnNotice([this](const wchar_t* text) { ShowTopHint(text); });
    panel_->SetOnMoved([this](Rect oldRect, Rect newRect) {
        // 只重绘新旧面板周围的阴影，避免拖动时整屏刷新
        const int pad = static_cast<int>(std::lround(16.0 * ScaleFor(newRect)));
        RECT oldBox{oldRect.x - pad, oldRect.y - pad, oldRect.Right() + pad, oldRect.Bottom() + pad};
        RECT newBox{newRect.x - pad, newRect.y - pad, newRect.Right() + pad, newRect.Bottom() + pad};
        if (hwnd_)
        {
            InvalidateRect(hwnd_, &oldBox, FALSE);
            InvalidateRect(hwnd_, &newBox, FALSE);
        }
    });

    std::wstring error;
    if (!panel_->Create(hwnd_, instance_, scale, &error))
    {
        // 失败可见：面板建不出来时用遮罩顶部提示，不静默启动识别
        log::ErrorW(L"创建识别结果面板失败：" + error);
        panel_.reset();
        ShowTopHint(kPanelFailText);
        return;
    }
    panel_->SetMaxHeight(monitor ? monitor->work.h : screen_.h);
    panel_->ShowBusy(kind == ocr::JobKind::Qr ? ui::ResultPanelView::Kind::Qr
                                             : ui::ResultPanelView::Kind::Text,
                     L"");
    PlacePanel(true);
    InvalidatePanelShadow();

    // 识别输入一律是原图选区（不含标注）
    const Image input = Crop(shot_, sel);
    if (input.Empty())
    {
        log::ErrorW(L"识别失败：选区裁剪结果为空");
        panel_->ShowError(kind == ocr::JobKind::Qr ? ui::ResultPanelView::Kind::Qr
                                                   : ui::ResultPanelView::Kind::Text,
                          L"选区内容为空，无法识别");
        PlacePanel(false);
        return;
    }

    const settings::Settings current = settings_ ? *settings_ : settings::Settings{};

    job_ = std::make_unique<ocr::RecognizeJob>();
    job_->Start(hwnd_, kMsgJobDone, kMsgJobProgress, token, kind, input, current, nullptr);

    log::InfoW(kind == ocr::JobKind::Ocr ? L"开始识别文字" : L"开始识别二维码");
}

void OverlayWindow::CloseResultPanel(bool cancelJob)
{
    if (job_)
    {
        if (cancelJob)
            job_->Cancel();
        job_.reset();   // 析构时 join，避免线程还在写成员
    }
    ++jobToken_;        // 之后完成的结果一律丢弃

    if (panel_)
    {
        panel_.reset();   // 销毁子窗口与系统控件
        if (hwnd_)
            InvalidateRect(hwnd_, nullptr, FALSE);   // 擦掉面板背后的阴影
    }
}

void OverlayWindow::PlacePanel(bool force)
{
    if (!panel_ || !panel_->Visible())
        return;

    const Size size = panel_->PixelSize();
    Rect rect{};
    if (!force && panel_->Moved())
    {
        // 拖动过：保持左上角，只按新内容调整高度
        const Rect current = panel_->Rect();
        rect = Rect{current.x, current.y, size.w, size.h};
    }
    else
    {
        const Rect sel = selection_.Current();
        const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
        const Rect work = monitor ? monitor->work : screen_;
        const unsigned dpi = monitor ? monitor->dpi : 96u;
        const int gap = static_cast<int>(std::lround(8.0 * dpi / 96.0));
        rect = ui::PlaceResultPanel(sel, size, work, gap);
    }
    panel_->Place(rect);
}

void OverlayWindow::OnJobResult(std::unique_ptr<ocr::JobResult> result)
{
    if (!result)
        return;
    if (result->token != jobToken_ || !panel_)
    {
        log::InfoW(L"丢弃过期的识别结果（token " + std::to_wstring(result->token) + L"）");
        return;
    }

    if (result->kind == ocr::JobKind::Ocr)
    {
        if (!result->ocr.ok && result->ocr.error == L"已取消")
            return;   // 用户已取消：不弹错误
        if (result->ocr.ok)
            panel_->ShowText(result->ocr);
        else
            panel_->ShowError(ui::ResultPanelView::Kind::Text, result->ocr.error);
    }
    else
    {
        // 二维码任务没有单独的 ok 标志：error 非空才是失败
        if (!result->ocr.error.empty())
        {
            if (result->ocr.error == L"已取消")
                return;
            panel_->ShowError(ui::ResultPanelView::Kind::Qr, result->ocr.error);
        }
        else
        {
            panel_->ShowQr(result->qr);
        }
    }

    PlacePanel(false);
    InvalidatePanelShadow();
}

void OverlayWindow::InvalidatePanelShadow()
{
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void OverlayWindow::DrawPanelShadow(ID2D1HwndRenderTarget* target)
{
    if (!panel_ || !panel_->Visible())
        return;

    const Rect rect = panel_->Rect();
    if (rect.Empty())
        return;

    const float scale = static_cast<float>(ScaleFor(rect));
    const float radius = 6.0f * scale;   // 圆角半径（物理像素），不是直径
    ID2D1SolidColorBrush* shadow = d2d_.Brush(kPanelShadow);
    if (!shadow)
        return;

    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for (int i = kPanelShadowLayers; i >= 1; --i)
    {
        // grow / drop 均为物理像素
        const float grow = 3.0f * scale * static_cast<float>(i);
        const float drop = 1.5f * scale * static_cast<float>(i);
        const D2D1_RECT_F box{static_cast<float>(rect.x) - grow,
                              static_cast<float>(rect.y) - grow + drop,
                              static_cast<float>(rect.Right()) + grow,
                              static_cast<float>(rect.Bottom()) + grow + drop};
        target->FillRoundedRectangle(D2D1_ROUNDED_RECT{box, radius + grow, radius + grow}, shadow);
    }
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
}

void OverlayWindow::OnTimer(UINT_PTR id)
{
    if (id == kTooltipTimer)
    {
        KillTimer(hwnd_, kTooltipTimer);
        if (hoverTool_ >= 0 && ToolbarShown())
        {
            tooltipVisible_ = true;
            RequestPaint();
        }
    }
    else if (id == kCopyHintTimer)
    {
        KillTimer(hwnd_, kCopyHintTimer);
        copyHintVisible_ = false;
        RequestPaint();
    }
    else if (id == kSaveDialogTimer)
    {
        PlaceSaveDialogAwayFromSelection();
    }
    else if (id == kLivePreviewTimer)
    {
        if (!LivePreviewWanted())
        {
            SyncLivePreview();
            return;
        }
        if (UpdateLivePreviewBitmap())
            RequestPaint(true);
    }
}

// ============ 录制选区实时预览（v1.0.5 引入，v1.0.6 修正源矩形） ============

bool OverlayWindow::LivePreviewWanted() const
{
    if (!livePreviewRequested_ || !hwnd_)
        return false;
    if (selection_.Mode() == SelMode::Idle)
        return false;
    const Rect sel = selection_.Current();
    return !sel.Empty() && sel.w >= 2 && sel.h >= 2;
}

void OverlayWindow::SyncLivePreview()
{
    const bool want = LivePreviewWanted();
    if (want && !livePreviewActive_)
        StartLivePreview();
    else if (!want && livePreviewActive_)
        StopLivePreview();
}

void OverlayWindow::StartLivePreview()
{
    if (livePreviewActive_ || !hwnd_)
        return;
    livePreviewActive_ = true;
    // 把遮罩排除出屏幕捕获，BitBlt 选区内得到的才是底层实时桌面（而不是遮罩上的冻结截图）
    if (!ApplyDisplayAffinity(hwnd_, kWdaExcludeFromCapture) && !liveWdaWarned_)
    {
        liveWdaWarned_ = true;
        log::WarnW(L"遮罩实时预览捕获排除不可用（需要 Windows 10 2004+），选区可能停在冻结画面，错误码 " +
                   std::to_wstring(GetLastError()));
    }
    if (hwnd_)
        SetTimer(hwnd_, kLivePreviewTimer, 33, nullptr);
    UpdateLivePreviewBitmap();
    log::InfoW(L"录制选区实时预览已开启：选区内改为抓取实时桌面（30 FPS）");
}

void OverlayWindow::StopLivePreview()
{
    if (!livePreviewActive_)
        return;
    livePreviewActive_ = false;
    if (hwnd_)
    {
        KillTimer(hwnd_, kLivePreviewTimer);
        // 恢复默认捕获属性（遮罩本身仅是 UI，取消设置后不再需要排除）
        ApplyDisplayAffinity(hwnd_, 0);
    }
    ReleaseLivePreviewResources();
    log::InfoW(L"录制选区实时预览已停止，恢复冻结截图");
}

void OverlayWindow::ReleaseLivePreviewResources()
{
    if (liveBitmap_)
    {
        liveBitmap_->Release();
        liveBitmap_ = nullptr;
    }
    liveBitmapW_ = liveBitmapH_ = 0;
    if (liveMemDc_)
    {
        if (liveOldBitmap_)
            SelectObject(liveMemDc_, liveOldBitmap_);
        if (liveDib_)
            DeleteObject(liveDib_);
        DeleteDC(liveMemDc_);
        liveMemDc_ = nullptr;
    }
    if (liveScreenDc_)
    {
        ReleaseDC(nullptr, liveScreenDc_);
        liveScreenDc_ = nullptr;
    }
    liveDib_ = nullptr;
    liveOldBitmap_ = nullptr;
    liveBits_ = nullptr;
    liveDibW_ = liveDibH_ = 0;
}

bool OverlayWindow::UpdateLivePreviewBitmap()
{
    if (!hwnd_ || !d2d_.Target())
        return false;
    const Rect sel = selection_.Current();
    if (sel.Empty() || sel.w < 2 || sel.h < 2)
        return false;
    const int w = sel.w;
    const int h = sel.h;

    if (!liveScreenDc_)
    {
        liveScreenDc_ = GetDC(nullptr);
        if (!liveScreenDc_)
            return false;
    }
    if (!liveMemDc_)
    {
        liveMemDc_ = CreateCompatibleDC(liveScreenDc_);
        if (!liveMemDc_)
            return false;
    }
    if (!liveDib_ || liveDibW_ != w || liveDibH_ != h)
    {
        if (liveOldBitmap_)
        {
            SelectObject(liveMemDc_, liveOldBitmap_);
            liveOldBitmap_ = nullptr;
        }
        if (liveDib_)
        {
            DeleteObject(liveDib_);
            liveDib_ = nullptr;
        }
        liveBits_ = nullptr;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;      // 负高度：顶行在前
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        liveDib_ = CreateDIBSection(liveScreenDc_, &bmi, DIB_RGB_COLORS, &liveBits_, nullptr, 0);
        if (!liveDib_ || !liveBits_)
        {
            liveDib_ = nullptr;
            liveBits_ = nullptr;
            return false;
        }
        liveOldBitmap_ = SelectObject(liveMemDc_, liveDib_);
        liveDibW_ = w;
        liveDibH_ = h;
    }

    // 选区为截图局部坐标；BitBlt 源用虚拟屏绝对坐标（多显示器负坐标需偏移）
    const int absX = sel.x + virtualRect_.x;
    const int absY = sel.y + virtualRect_.y;
    if (!BitBlt(liveMemDc_, 0, 0, w, h, liveScreenDc_, absX, absY, SRCCOPY | CAPTUREBLT))
    {
        if (!liveCaptureWarned_)
        {
            liveCaptureWarned_ = true;
            log::WarnW(L"选区实时预览抓取屏幕失败，错误码 " + std::to_wstring(GetLastError()));
        }
        return false;
    }

    // GDI 抓屏 alpha 为 0；D2D 位图为预乘 alpha，必须补 0xFF 才不透明
    auto* px = static_cast<uint8_t*>(liveBits_);
    const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    for (size_t i = 3; i < bytes; i += 4)
        px[i] = 0xFF;

    ID2D1HwndRenderTarget* target = d2d_.Target();
    if (!liveBitmap_ || liveBitmapW_ != w || liveBitmapH_ != h)
    {
        if (liveBitmap_)
        {
            liveBitmap_->Release();
            liveBitmap_ = nullptr;
        }
        D2D1_BITMAP_PROPERTIES props{};
        props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        props.dpiX = 96.0f;
        props.dpiY = 96.0f;
        const HRESULT hr = target->CreateBitmap(
            D2D1_SIZE_U{static_cast<UINT32>(w), static_cast<UINT32>(h)}, liveBits_,
            static_cast<UINT32>(w * 4), props, &liveBitmap_);
        if (FAILED(hr) || !liveBitmap_)
        {
            liveBitmap_ = nullptr;
            liveBitmapW_ = liveBitmapH_ = 0;
            return false;
        }
        liveBitmapW_ = w;
        liveBitmapH_ = h;
    }
    else
    {
        const D2D1_RECT_U dst{0, 0, static_cast<UINT32>(w), static_cast<UINT32>(h)};
        if (FAILED(liveBitmap_->CopyFromMemory(&dst, liveBits_, static_cast<UINT32>(w * 4))))
        {
            liveBitmap_->Release();
            liveBitmap_ = nullptr;
            liveBitmapW_ = liveBitmapH_ = 0;
            return false;
        }
    }
    return true;
}

namespace {

// 另存为窗口候选：可见、尺寸合理且在屏幕内（排除最小化/-32000 的隐藏窗口）
bool IsOnScreenDialogWindow(HWND h, DWORD* pid, wchar_t* cls, int clsCount, RECT* out)
{
    if (!IsWindowVisible(h))
        return false;
    if (pid)
        GetWindowThreadProcessId(h, pid);
    if (cls && clsCount > 0)
        GetClassNameW(h, cls, clsCount);
    if (!out || !GetWindowRect(h, out))
        return false;
    const int dw = out->right - out->left;
    const int dh = out->bottom - out->top;
    return dw >= 200 && dh >= 150 && out->left > -10000 && out->top > -10000;
}

} // namespace

void OverlayWindow::PlaceSaveDialogAwayFromSelection()
{
    if (!hwnd_)
        return;
    ++dialogPlaceAttempts_;

    // 找当前活动的另存为窗口：优先本进程标准对话框（#32770，且矩形在屏幕内）；
    // 部分桌面外观工具（如 WacOS 外壳）会把 IFileSaveDialog 显示在独立进程的 ArquivosJanela 窗口里，
    // 此时本进程 #32770 停在屏幕外 (-32000)，用屏幕内的 ArquivosJanela 作为备用目标。
    struct FindCtx
    {
        DWORD pid = 0;
        HWND dialog = nullptr;
        bool desktopShellDialog = false;
    } ctx;
    ctx.pid = GetCurrentProcessId();
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<FindCtx*>(lp);
            DWORD pid = 0;
            wchar_t cls[64]{};
            RECT r{};
            if (!IsOnScreenDialogWindow(h, &pid, cls, 64, &r) || pid != c->pid ||
                std::wcscmp(cls, L"#32770") != 0)
                return TRUE;
            c->dialog = h;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.dialog)
    {
        EnumWindows(
            [](HWND h, LPARAM lp) -> BOOL {
                auto* c = reinterpret_cast<FindCtx*>(lp);
                wchar_t cls[64]{};
                RECT r{};
                if (!IsOnScreenDialogWindow(h, nullptr, cls, 64, &r) ||
                    std::wcscmp(cls, L"ArquivosJanela") != 0)
                    return TRUE;
                c->dialog = h;
                c->desktopShellDialog = true;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&ctx));
    }

    bool done = false;
    if (ctx.dialog)
    {
        RECT dr{};
        if (GetWindowRect(ctx.dialog, &dr))
        {
            const int dw = dr.right - dr.left;
            const int dh = dr.bottom - dr.top;
            if (dw >= 200 && dh >= 150)
            {
                const Rect selLocal = selection_.Current();
                const Rect sel{virtualRect_.x + selLocal.x, virtualRect_.y + selLocal.y, selLocal.w, selLocal.h};
                const Rect dlg{dr.left, dr.top, dw, dh};
                const auto overlap = [](const Rect& a, const Rect& b) -> long long {
                    const int l = (std::max)(a.x, b.x);
                    const int t = (std::max)(a.y, b.y);
                    const int r = (std::min)(a.Right(), b.Right());
                    const int bo = (std::min)(a.Bottom(), b.Bottom());
                    return (r > l && bo > t) ? static_cast<long long>(r - l) * (bo - t) : 0;
                };
                if (overlap(dlg, sel) == 0)
                {
                    done = true;
                }
                else if (dialogPlaceMoves_ < 3 && sel.w > 0 && sel.h > 0)
                {
                    RECT selRect{sel.x, sel.y, sel.Right(), sel.Bottom()};
                    HMONITOR mon = MonitorFromRect(&selRect, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(mi);
                    Rect work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
                    if (mon && GetMonitorInfoW(mon, &mi))
                        work = Rect{mi.rcWork.left, mi.rcWork.top,
                                    mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top};
                    const Point target = ui::DialogAvoidSelection(sel, Size{dw, dh}, work, 8);
                    if (dr.left == target.x && dr.top == target.y)
                    {
                        done = true;
                    }
                    else
                    {
                    SetWindowPos(ctx.dialog, nullptr, target.x, target.y, 0, 0,
                                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                    if (ctx.desktopShellDialog)
                    {
                        // 同步挪动该外壳的窗口阴影，避免阴影残留在原位置
                        const int delta[2] = {target.x - dr.left, target.y - dr.top};
                        EnumWindows(
                            [](HWND h, LPARAM lp) -> BOOL {
                                auto* d = reinterpret_cast<const int*>(lp);
                                if (!IsWindowVisible(h))
                                    return TRUE;
                                wchar_t cls[64]{};
                                if (GetClassNameW(h, cls, 64) <= 0 || std::wcscmp(cls, L"ArquivosSombra") != 0)
                                    return TRUE;
                                RECT sr{};
                                if (GetWindowRect(h, &sr))
                                    SetWindowPos(h, nullptr, sr.left + d[0], sr.top + d[1], 0, 0,
                                                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                                return TRUE;
                            },
                            reinterpret_cast<LPARAM>(delta));
                    }
                    ++dialogPlaceMoves_;
                    log::InfoW(L"另存为对话框已避开选区（避免遮挡选区）");
                    if (dialogPlaceMoves_ >= 3)
                        done = true;
                    }
                }
            }
        }
    }

    if (done || dialogPlaceAttempts_ >= 25)
        KillTimer(hwnd_, kSaveDialogTimer);
}

// ============ 绘制 ============

void OverlayWindow::RequestPaint(bool force)
{
    // 录制选区实时预览随选区状态启停（点录制图标 / 录制模式框选 / 取消设置）
    SyncLivePreview();

    // 只在画面状态变化时才请求重绘；拖动中的多次请求由系统合并
    const Rect now = selection_.Current();
    if (!force && selection_.Mode() == drawnMode_ && Same(now, drawnRect_) &&
        hoverTool_ == drawnHover_ && tooltipVisible_ == drawnTooltip_ && copyHintVisible_ == drawnHint_ &&
        activeTool_ == drawnTool_ && annotations_.Size() == drawnAnnoCount_)
        return;

    drawnMode_ = selection_.Mode();
    drawnRect_ = now;
    drawnHover_ = hoverTool_;
    drawnTooltip_ = tooltipVisible_;
    drawnHint_ = copyHintVisible_;
    drawnTool_ = activeTool_;
    drawnAnnoCount_ = annotations_.Size();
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
            if (liveBitmap_)
            {
                liveBitmap_->Release();
                liveBitmap_ = nullptr;
                liveBitmapW_ = liveBitmapH_ = 0;
            }
            if (livePreviewActive_)
                UpdateLivePreviewBitmap();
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

    // 2.5 录制选区实时预览：覆盖冻结截图，让选区内的视频 / 桌面继续正常播放。
    // liveBitmap_ 本身就是按当前选区裁剪的位图，源矩形必须是 (0,0,sel.w,sel.h)，
    // 不能把选区在屏幕上的局部坐标当作源矩形，否则会出现放大 / 偏移。
    if (hasSel && livePreviewActive_ && liveBitmap_ &&
        liveBitmapW_ == sel.w && liveBitmapH_ == sel.h)
    {
        const D2D1_RECT_F src{0.0f, 0.0f, static_cast<float>(sel.w), static_cast<float>(sel.h)};
        target->DrawBitmap(liveBitmap_, ToRectF(sel), 1.0f,
                           D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
    }

    if (hasSel)
    {
        // 3. 标注：裁剪到选区，按截图坐标 1:1 绘制（当前标注与正在拖拽的标注都画）。
        // 待录制阶段（armed_）绘制图形无效，不绘制，避免让人误以为会录入视频
        if (!armed_)
        {
            target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            target->PushAxisAlignedClip(ToRectF(sel), D2D1_ANTIALIAS_MODE_ALIASED);
            annotate::DrawAll(target, d2d_, annotations_.Items());
            if (drawing_)
            {
                annotate::DrawAnnotation(target, d2d_, drafting_);

                // 框选马赛克拖动中：额外画白色虚线外框，松开后不保留
                if (drafting_.type == annotate::Tool::Mosaic && mosaicMode_ == annotate::MosaicMode::Box)
                {
                    if (ID2D1SolidColorBrush* white = d2d_.Brush(kWhite))
                    {
                        const float l = drafting_.p1.x < drafting_.p2.x ? drafting_.p1.x : drafting_.p2.x;
                        const float t = drafting_.p1.y < drafting_.p2.y ? drafting_.p1.y : drafting_.p2.y;
                        const float r = drafting_.p1.x < drafting_.p2.x ? drafting_.p2.x : drafting_.p1.x;
                        const float b = drafting_.p1.y < drafting_.p2.y ? drafting_.p2.y : drafting_.p1.y;
                        DrawDashedRect(d2d_, target, D2D1_RECT_F{l, t, r, b}, white);
                    }
                }
            }
            target->PopAxisAlignedClip();
            target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        }

        // 4. 选区边框 1.5 px（向内收 0.75，保证画在选区内侧）
        if (ID2D1SolidColorBrush* accent = d2d_.Brush(kAccent))
        {
            D2D1_RECT_F border = ToRectF(sel);
            border.left += 0.75f;
            border.top += 0.75f;
            border.right -= 0.75f;
            border.bottom -= 0.75f;
            target->DrawRectangle(border, accent, 1.5f, nullptr);
        }

        // 5. 8 个手柄：白底、#4B3FE3 边、8×8 px，按选区所在显示器 DPI 缩放；锁定时不画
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

        // 6. 尺寸标签：深色半透明底、白字 12 px Consolas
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

    // 7. 工具栏：Adjust 状态显示；尺寸和位置按选区所在显示器计算
    if (ToolbarShown())
    {
        const MonitorDesc* monitor = MonitorForRect(monitors_, sel);
        const ui::ToolbarMetrics metrics = ToolbarMetricsFor(sel);
        const ui::ToolbarLayout layout = ToolbarLayoutFor(sel, metrics);
        const double scale = ScaleFor(sel);

        // 圆角、斜线和图标需要抗锯齿
        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        toolbarView_.Draw(d2d_, target, tools_, metrics, layout.rect, scale, hoverTool_);

        // 悬停提示：整条标签限制在所在显示器内
        if (tooltipVisible_ && hoverTool_ >= 0 && hoverTool_ < static_cast<int>(tools_.size()))
        {
            toolbarView_.DrawTooltip(d2d_, target, tools_[static_cast<size_t>(hoverTool_)].tooltip, tools_,
                                     metrics, layout.rect, hoverTool_, scale,
                                     monitor ? monitor->bounds : screen_);
        }
        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    }

    // 7b. 属性栏：工具选中时贴在工具栏上方 / 下方（demo showBars）
    if (StyleBarShown())
    {
        const ui::StyleBarMetrics metrics = StyleMetricsFor(sel);
        const ui::ToolbarLayout toolbar = ToolbarLayoutFor(sel, ToolbarMetricsFor(sel));
        styleBarRect_ = StyleBarRectFor(sel, toolbar, metrics);

        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        styleBarView_.Draw(d2d_, target, styleItems_, metrics, styleBarRect_, ScaleFor(sel));
        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    }

    // 8. 提示条：未开始框选时的操作提示；复制失败的提示（3 秒）
    const Point center{screen_.w / 2, 0};
    if (selection_.Mode() == SelMode::Idle)
        DrawTopHint(d2d_, target, recordMode_ ? kRecordHintText : kHintText,
                    ScaleFor(Rect{center.x, center.y, 1, 1}), screen_.w);
    else if (copyHintVisible_)
        DrawTopHint(d2d_, target, hintText_ ? hintText_ : kCopyFailText, ScaleFor(Rect{center.x, center.y, 1, 1}), screen_.w);

    // 9. 结果面板阴影：面板是子窗口，由自己绘制；遮罩只画它背后的阴影
    DrawPanelShadow(target);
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

    case WM_TIMER:
        OnTimer(static_cast<UINT_PTR>(wp));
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
        // 失去鼠标捕获（如被其他窗口抢走）：按在最后位置松开处理，避免卡在拖动 / 绘制状态
        if (GetCapture() != hwnd && hwnd_ == hwnd)
        {
            if (drawing_)
            {
                EndDraw();
                return 0;
            }
            if (selection_.Mode() != SelMode::Idle && selection_.Mode() != SelMode::Adjust)
            {
                selection_.OnMouseUp(lastMouse_);
                RequestPaint();
            }
        }
        return 0;

    case WM_KEYDOWN:
        // 文字编辑中：ESC 只提交、不退出会话，其余快捷键暂停（编辑框自己处理 Enter / Ctrl+C / Ctrl+Z）
        if (edit_)
        {
            if (wp == VK_ESCAPE)
                CommitText();
            return 0;
        }
        // 待录制阶段：ESC 取消；其余快捷键忽略，只能点击左上角「开始录制」开始
        if (armed_)
        {
            if (wp == VK_ESCAPE)
                Finish(EndReason::Cancelled);
            return 0;
        }
        if (wp == VK_ESCAPE)
        {
            // 面板打开时 ESC 只关面板，不退出截图会话
            if (panel_ && panel_->Visible())
                CloseResultPanel(true);
            else
                Finish(EndReason::Cancelled);
        }
        else if (!recordMode_ && selection_.Mode() == SelMode::Adjust)
        {
            // Enter / Ctrl+C：复制；Ctrl+S：另存为。其余按键不响应
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl && wp == 'Z')
            {
                // 撤销：撤销到空时解锁选区
                annotations_.Undo();
                selection_.SetLocked(!annotations_.Empty());
                SyncToolbar();
                RequestPaint(true);
            }
            else if (wp == VK_RETURN)
                DoCopy();
            else if (ctrl && wp == 'C')
                DoCopy();
            else if (ctrl && wp == 'S')
                DoSave();
        }
        return 0;

    case WM_COMMAND:
        // 文字输入框内容变化：宽度随内容增长
        if (LOWORD(wp) == kTextEditId && HIWORD(wp) == EN_CHANGE && edit_)
        {
            ResizeEdit();
            return 0;
        }
        break;

    case kMsgJobDone:
    {
        // 接收方负责 delete：指针转成 unique_ptr，异常路径也不会泄漏
        std::unique_ptr<ocr::JobResult> result(reinterpret_cast<ocr::JobResult*>(lp));
        OnJobResult(std::move(result));
        return 0;
    }

    case kMsgJobProgress:
    {
        std::unique_ptr<ocr::Progress> progress(reinterpret_cast<ocr::Progress*>(lp));
        // WPARAM 为任务 token：过期任务的进度直接丢弃
        if (progress && static_cast<unsigned>(wp) == jobToken_ && panel_)
            panel_->ShowProgress(*progress);
        return 0;
    }

    case ui::kResultPanelDoneMessage:
        // 面板里复制 / 打开浏览器成功：结束会话（相当于 ESC），托盘提示由 App 显示
        doneNotice_ = wp == 1 ? L"文字已复制" : wp == 2 ? L"内容已复制" : L"已在浏览器打开";
        log::InfoW(L"结果面板操作完成：" + doneNotice_);
        Finish(EndReason::PanelDone);
        return 0;

    case ui::kResultPanelCloseMessage:
        // 面板里的关闭 × / ESC 关面板：由遮罩统一取消任务并销毁面板
        CloseResultPanel(true);
        return 0;

    case WM_MOUSEWHEEL:
        // 滚轮默认发给焦点窗口；鼠标在面板上时转给面板（二维码列表滚动）
        if (panel_ && panel_->Visible())
        {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};   // 屏幕坐标
            ScreenToClient(hwnd, &pt);
            if (panel_->Rect().Contains(Point{pt.x, pt.y}))
            {
                SendMessageW(panel_->Hwnd(), WM_MOUSEWHEEL, wp, lp);
                return 0;
            }
        }
        break;

    case WM_CTLCOLOREDIT:
    {
        // 文字颜色 = 当前样式颜色（0xRRGGBB）；背景白色（接口允许白底）
        HDC dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, RGB(static_cast<BYTE>((editColor_ >> 16) & 0xFF),
                             static_cast<BYTE>((editColor_ >> 8) & 0xFF),
                             static_cast<BYTE>(editColor_ & 0xFF)));
        SetBkColor(dc, RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }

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
