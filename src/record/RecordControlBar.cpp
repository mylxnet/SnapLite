#include "record/RecordControlBar.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <utility>

#include "ui/Toolbar.h"
#include "util/Logger.h"
#include "util/Strings.h"
#include "version.h"

namespace snaplite::record {
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteRecordBar";

enum : int
{
    kIdState = 1,
    kIdTimer,
    kIdPause,
    kIdStop,
    kIdDiscard,
    kIdSignature,
    kIdProgress,
};

// 控件尺寸按 DPI 缩放后的 button 单位推导，避免额外引入 D2D / 布局依赖
struct BarDims
{
    int height, stateW, timerW, buttonW, signW, gap, pad, fontH;
};

BarDims Dims(unsigned dpi)
{
    const ui::ToolbarMetrics m = ui::ScaleMetrics(dpi ? dpi : 96u);
    const int u = m.button;
    return BarDims{
        u + 2 * m.padding,        // height
        u / 2,                    // stateW（红点 / 暂停点）
        u * 3,                    // timerW（HH:MM:SS）
        u * 2,                    // buttonW
        u * 6,                    // signW（by Mr lin · SnapLite v1.0.3）
        m.gap,
        m.padding,
        (std::max)(u / 3, 10),   // fontH
    };
}

HWND MakeChild(HWND parent, const wchar_t* cls, const wchar_t* text,
               DWORD style, int x, int y, int w, int h, int id, HFONT font)
{
    HWND child = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                                 x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 nullptr, nullptr);
    if (child && font)
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return child;
}

} // namespace

RecordControlBar::~RecordControlBar()
{
    Destroy();
}

bool RecordControlBar::Create(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                              std::function<void()> onPause, std::function<void()> onStop,
                              std::function<void()> onDiscard)
{
    Destroy();
    instance_ = inst;
    onPause_ = std::move(onPause);
    onStop_ = std::move(onStop);
    onDiscard_ = std::move(onDiscard);

    const BarDims d = Dims(dpi);
    const int width = 2 * d.pad + d.stateW + d.timerW + 3 * d.buttonW + d.signW + 6 * d.gap;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &RecordControlBar::WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kWindowClass;
    if (RegisterClassExW(&wc))
        classRegistered_ = true;
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册录制控制条窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }

    // 扩展样式不含 WS_EX_LAYERED 的强制依赖：SetLayeredWindowAttributes 失败只影响观感
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE,
                            kWindowClass, L"SnapLite 录制", WS_POPUP | WS_CLIPCHILDREN,
                            0, 0, width, d.height, owner, nullptr, inst, this);
    if (!hwnd_)
    {
        log::ErrorW(L"创建录制控制条失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    SetLayeredWindowAttributes(hwnd_, 0, 245, LWA_ALPHA);

    // 反自录：Win10 2004+ 支持 WDA_EXCLUDEFROMCAPTURE；不可用时只记警告并依赖「选区外定位」。
#if defined(WDA_EXCLUDEFROMCAPTURE)
    affinityOk_ = SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) != FALSE;
#else
    affinityOk_ = false;
#endif
    if (!affinityOk_)
        log::WarnW(L"控制条防自录不可用（需要 Windows 10 2004+），已定位到选区外，请勿移入选区");

    HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    int x = d.pad;
    state_ = MakeChild(hwnd_, L"STATIC", L"●", SS_CENTER | SS_CENTERIMAGE,
                        x, d.pad, d.stateW, d.height - 2 * d.pad, kIdState, font);
    x += d.stateW + d.gap;
    timer_ = MakeChild(hwnd_, L"STATIC", L"00:00:00", SS_CENTER | SS_CENTERIMAGE,
                       x, d.pad, d.timerW, d.height - 2 * d.pad, kIdTimer, font);
    x += d.timerW + d.gap;
    pause_ = MakeChild(hwnd_, L"BUTTON", L"暂停", BS_PUSHBUTTON,
                       x, d.pad, d.buttonW, d.height - 2 * d.pad, kIdPause, font);
    x += d.buttonW + d.gap;
    stop_ = MakeChild(hwnd_, L"BUTTON", L"停止并生成", BS_PUSHBUTTON,
                      x, d.pad, d.buttonW, d.height - 2 * d.pad, kIdStop, font);
    x += d.buttonW + d.gap;
    discard_ = MakeChild(hwnd_, L"BUTTON", L"放弃", BS_PUSHBUTTON,
                         x, d.pad, d.buttonW, d.height - 2 * d.pad, kIdDiscard, font);
    x += d.buttonW + d.gap;
    const std::wstring signText = affinityOk_
        ? L"by Mr lin · SnapLite v" + strings::ToWide(SNAPLITE_VERSION)
        : L"控制条不入画不可用，请勿移入选区";
    signature_ = MakeChild(hwnd_, L"STATIC", signText.c_str(), SS_CENTER | SS_CENTERIMAGE,
                           x, d.pad, d.signW, d.height - 2 * d.pad, kIdSignature, font);
    // 进度条：只在收尾阶段显示，平时隐藏，避免多占一行
    progress_ = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | PBS_MARQUEE | PBS_SMOOTH,
                                0, d.height - 3, width, 3, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdProgress)), nullptr, nullptr);

    Place(selection, dpi);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    log::InfoW(L"录制控制条已显示（防自录：" + std::wstring(affinityOk_ ? L"生效" : L"不可用") + L"）");
    return true;
}

void RecordControlBar::Place(const capture::Rect& selection, unsigned dpi)
{
    if (!hwnd_)
        return;
    const BarDims d = Dims(dpi);
    const int width = 2 * d.pad + d.stateW + d.timerW + 3 * d.buttonW + d.signW + 6 * d.gap;
    const int offX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int offY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const capture::Rect work{0, 0, GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)};

    // 与截图工具栏同一套定位规则（选区下方外侧 → 上方外侧 → 内侧右下），结果在局部坐标系，
    // 最后加上虚拟屏原点换算成屏幕绝对坐标；这样多显示器负坐标下也不会错位。
    const ui::ToolbarLayout layout = ui::PlaceToolbar(selection, capture::Size{width, d.height},
                                                      work, d.gap * 2);
    SetWindowPos(hwnd_, HWND_TOPMOST, layout.rect.x + offX, layout.rect.y + offY,
                 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void RecordControlBar::Destroy()
{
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
    state_ = timer_ = pause_ = stop_ = discard_ = signature_ = progress_ = nullptr;
    affinityOk_ = false;
    onPause_ = onStop_ = onDiscard_ = nullptr;
}

void RecordControlBar::UpdateElapsed(const std::wstring& text)
{
    if (timer_ && !text.empty())
        SetWindowTextW(timer_, text.c_str());
}

void RecordControlBar::SetPaused(bool paused)
{
    if (pause_)
        SetWindowTextW(pause_, paused ? L"继续" : L"暂停");
    if (state_)
        SetWindowTextW(state_, paused ? L"●" : L"●");     // 颜色由 WM_CTLCOLORSTATIC 区分
    paused_ = paused;
}

void RecordControlBar::SetProgress(int percent)
{
    if (!progress_)
        return;
    ShowWindow(progress_, SW_SHOW);
    if (percent < 0)
    {
        SendMessageW(progress_, PBM_SETMARQUEE, TRUE, 0);   // 不确定态：Finalize 无可测百分比
    }
    else
    {
        SendMessageW(progress_, PBM_SETMARQUEE, FALSE, 0);
        SendMessageW(progress_, PBM_SETPOS, std::clamp(percent, 0, 100), 0);
    }
}

LRESULT CALLBACK RecordControlBar::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* self = reinterpret_cast<RecordControlBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->hwnd_ == hwnd)
        return self->HandleMessage(hwnd, msg, wp, lp);
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT RecordControlBar::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case kIdPause:
            if (onPause_) onPause_();
            break;
        case kIdStop:
            if (onStop_) onStop_();
            break;
        case kIdDiscard:
            if (onDiscard_) onDiscard_();
            break;
        default:
            break;
        }
        return 0;

    case WM_CTLCOLORSTATIC:
        // 录制中红点、暂停时黄点；其余静态文本用默认配色
        if (reinterpret_cast<HWND>(lp) == state_)
        {
            SetTextColor(reinterpret_cast<HDC>(wp), paused_ ? RGB(230, 170, 30) : RGB(229, 57, 53));
            SetBkMode(reinterpret_cast<HDC>(wp), TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetStockObject(HOLLOW_BRUSH));
        }
        break;

    case WM_NCHITTEST:
    {
        // 空白处按住可拖动；子控件区域保持 HTCLIENT 以便点击按钮
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        if (ChildWindowFromPoint(hwnd, pt) == hwnd)
            return HTCAPTION;
        return HTCLIENT;
    }

    case WM_CLOSE:
        return 0;                   // 只能由「停止并生成 / 放弃」结束，避免窗口被关掉后停不下来

    case WM_ERASEBKGND:
        return 1;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::record
