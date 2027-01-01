#include "record/RecordControlBar.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "record/RecordOverlayLayout.h"
#include "util/Logger.h"

namespace snaplite::record {
namespace {

constexpr const wchar_t* kBarClass = L"SnapLiteRecordBar";
constexpr const wchar_t* kBorderClass = L"SnapLiteRecordBorder";
constexpr COLORREF kColorKey = RGB(255, 0, 255);
// v1.0.7 视觉标准化：录制功能统一蓝紫色体系（基准色 #4B3FE3，与截图选区强调色一致）
namespace record_colors {
    constexpr COLORREF kBase        = RGB(75, 63, 227);    // 基准色
    constexpr COLORREF kBaseLight   = RGB(138, 92, 246);   // 暂停态背景（浅紫变体）
    constexpr COLORREF kBaseLightHover   = RGB(156, 116, 247);  // 暂停态悬停：kBaseLight 浅化约 15%
    constexpr COLORREF kBaseLightPressed = RGB(117, 78, 209);   // 暂停态按下：kBaseLight 深化约 15%
    constexpr COLORREF kPrimaryFill       = RGB(255, 255, 255);
    constexpr COLORREF kPrimaryFillHover  = RGB(237, 235, 252);
    constexpr COLORREF kPrimaryFillPressed= RGB(219, 214, 250);
    constexpr COLORREF kPrimaryText       = RGB(75, 63, 227);
    constexpr COLORREF kPrimaryTextPaused = RGB(109, 74, 199);
    constexpr COLORREF kSecondaryFill        = RGB(124, 112, 237);
    constexpr COLORREF kSecondaryFillHover   = RGB(146, 136, 242);
    constexpr COLORREF kSecondaryFillPressed = RGB(98, 84, 219);
    constexpr COLORREF kSecondaryBorder      = RGB(196, 190, 250);
    constexpr COLORREF kSeparator   = RGB(196, 190, 250);
    constexpr COLORREF kDotActive   = RGB(255, 255, 255);
    constexpr COLORREF kDotDim      = RGB(214, 209, 250);
    constexpr COLORREF kProgressTrack = RGB(219, 214, 250);
    constexpr COLORREF kProgressFill  = RGB(255, 255, 255);
    constexpr COLORREF kReadyDot      = RGB(75, 63, 227);   // 待录制圆点（原红色圆点）
}
// 标准化规则：录制相关按钮的悬停态 = 基准色浅化约 15%，按下态 = 基准色深化约 15%；
// 新增录制相关按钮时请遵循此规则，不要另起炉灶定义新的交互色阶。
constexpr UINT_PTR kAnimTimer = 1;
// MinGW 默认 _WIN32_WINNT 不暴露 WDA_EXCLUDEFROMCAPTURE，直接使用 Win10 2004+ 的枚举值
constexpr DWORD kWdaExcludeFromCapture = 0x00000011;

int S(int value, unsigned dpi)
{
    return static_cast<int>(std::lround(static_cast<double>(value) * dpi / 96.0));
}

// 动态取 user32!SetWindowDisplayAffinity，避免旧 MinGW 头文件 / 低 _WIN32_WINNT 未声明该 API
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
BOOL ApplyCaptureExclusion(HWND hwnd)
{
    using Fn = BOOL(WINAPI*)(HWND, DWORD);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto fn = user32 ? reinterpret_cast<Fn>(GetProcAddress(user32, "SetWindowDisplayAffinity")) : nullptr;
    if (!fn)
    {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    return fn(hwnd, kWdaExcludeFromCapture);
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

int TextWidth(HDC dc, HFONT font, const wchar_t* text)
{
    if (!dc || !font || !text)
        return 0;
    HGDIOBJ old = SelectObject(dc, font);
    SIZE sz{};
    GetTextExtentPoint32W(dc, text, static_cast<int>(std::wcslen(text)), &sz);
    SelectObject(dc, old);
    return sz.cx;
}

} // namespace

RecordControlBar::~RecordControlBar()
{
    Destroy();
}

bool RecordControlBar::Create(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                              std::function<void()> onPause, std::function<void()> onStop,
                              std::function<void()> onDiscard, bool audioLevelEnabled)
{
    Destroy();
    instance_ = inst;
    onPause_ = std::move(onPause);
    onStop_ = std::move(onStop);
    onDiscard_ = std::move(onDiscard);
    audioLevelEnabled_ = audioLevelEnabled;
    audioLevel_.store(0.0f);
    BuildMetrics(dpi ? dpi : 96u);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &RecordControlBar::WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kBarClass;
    if (RegisterClassExW(&wc))
        classRegistered_ = true;
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册录制控制条窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }

    WNDCLASSEXW bc{};
    bc.cbSize = sizeof(bc);
    bc.lpfnWndProc = &RecordControlBar::BorderProc;
    bc.hInstance = inst;
    bc.hCursor = nullptr;
    bc.lpszClassName = kBorderClass;
    if (RegisterClassExW(&bc))
        borderClassRegistered_ = true;
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册录制边框窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }

    const int offX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int offY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const capture::Rect work{offX, offY, GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const capture::Rect absSel{selection.x + offX, selection.y + offY, selection.w, selection.h};
    const int gap = S(6, dpi_);
    const capture::Rect barRect = PlaceBarTopLeft(absSel, capture::Size{width_, height_}, work, gap);

    // 边框窗口先建、控制条后建，保证控制条在置顶带里压在边框之上
    border_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                              kBorderClass, L"", WS_POPUP, absSel.x, absSel.y, absSel.w, absSel.h,
                              owner, nullptr, inst, this);
    if (!border_)
    {
        log::ErrorW(L"创建录制边框窗口失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }
    SetWindowLongPtrW(border_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    SetLayeredWindowAttributes(border_, kColorKey, 255, LWA_COLORKEY);

    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kBarClass,
                            L"SnapLite 录制", WS_POPUP, barRect.x, barRect.y, width_, height_,
                            owner, nullptr, inst, this);
    if (!hwnd_)
    {
        log::ErrorW(L"创建录制控制条失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (HRGN rgn = CreateRoundRectRgn(0, 0, width_ + 1, height_ + 1, S(12, dpi_), S(12, dpi_)))
    {
        if (!SetWindowRgn(hwnd_, rgn, TRUE))
            DeleteObject(rgn);
    }

    // 先显示再设置防自录；失败时记录错误码便于定位（旧系统不支持）
    ShowWindow(border_, SW_SHOWNOACTIVATE);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetLastError(0);
    const bool borderAffinity = ApplyCaptureExclusion(border_) != FALSE;
    const DWORD borderErr = borderAffinity ? 0 : GetLastError();
    SetLastError(0);
    const bool barAffinity = ApplyCaptureExclusion(hwnd_) != FALSE;
    const DWORD barErr = barAffinity ? 0 : GetLastError();
    affinityOk_ = borderAffinity && barAffinity;
    if (!affinityOk_)
    {
        log::WarnW(L"录制边框 / 控制条防自录不可用（需要 Windows 10 2004+）：边框错误码 " +
                   std::to_wstring(borderErr) + L"，控制条错误码 " + std::to_wstring(barErr));
    }
    timerId_ = SetTimer(hwnd_, kAnimTimer, 100, nullptr);
    log::InfoW(L"录制边框与左上角控制条已显示（防自录：" +
               std::wstring(affinityOk_ ? L"生效" : L"不可用") + L"）");
    return true;
}

capture::Rect RecordControlBar::BarRectFor(const capture::Rect& selection, unsigned dpi) const
{
    const int offX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int offY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const capture::Rect work{offX, offY, GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const capture::Rect absSel{selection.x + offX, selection.y + offY, selection.w, selection.h};
    return PlaceBarTopLeft(absSel, capture::Size{width_, height_}, work, S(6, dpi ? dpi : 96u));
}

bool RecordControlBar::CreateReady(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                                   std::function<void()> onStart, std::function<void()> onCancel,
                                   std::function<void()> onToggleSettings)
{
    Destroy();
    instance_ = inst;
    readyMode_ = true;
    audioLevelEnabled_ = false;
    onStart_ = std::move(onStart);
    onCancel_ = std::move(onCancel);
    onToggleSettings_ = std::move(onToggleSettings);
    BuildMetrics(dpi ? dpi : 96u);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &RecordControlBar::WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kBarClass;
    if (RegisterClassExW(&wc))
        classRegistered_ = true;
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册待录制控制条窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }

    const capture::Rect barRect = BarRectFor(selection, dpi_);
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kBarClass,
                            L"SnapLite 待录制", WS_POPUP, barRect.x, barRect.y, width_, height_,
                            owner, nullptr, inst, this);
    if (!hwnd_)
    {
        log::ErrorW(L"创建待录制控制条失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (HRGN rgn = CreateRoundRectRgn(0, 0, width_ + 1, height_ + 1, S(12, dpi_), S(12, dpi_)))
    {
        if (!SetWindowRgn(hwnd_, rgn, TRUE))
            DeleteObject(rgn);
    }
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetLastError(0);
    const bool aff = ApplyCaptureExclusion(hwnd_) != FALSE;
    affinityOk_ = aff;
    log::InfoW(L"待录制控制条已显示（左上角「待录制 / 开始录制 / 取消」）");
    return true;
}

void RecordControlBar::MoveTo(const capture::Rect& selection, unsigned dpi)
{
    if (!hwnd_)
        return;
    unsigned newDpi = dpi ? dpi : 96u;
    bool metricsChanged = false;
    if (newDpi != dpi_)
    {
        DeleteFonts();
        BuildMetrics(newDpi);
        if (HRGN rgn = CreateRoundRectRgn(0, 0, width_ + 1, height_ + 1, S(12, dpi_), S(12, dpi_)))
        {
            if (!SetWindowRgn(hwnd_, rgn, TRUE))
                DeleteObject(rgn);
        }
        metricsChanged = true;
    }
    const capture::Rect barRect = BarRectFor(selection, dpi_);
    SetWindowPos(hwnd_, nullptr, barRect.x, barRect.y, width_, height_,
                 SWP_NOZORDER | SWP_NOACTIVATE | (metricsChanged ? 0u : SWP_NOSIZE));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

capture::Rect RecordControlBar::ScreenRect() const
{
    if (!hwnd_)
        return capture::Rect{};
    RECT rc{};
    if (!GetWindowRect(hwnd_, &rc))
        return capture::Rect{};
    // GetWindowRect 返回屏幕绝对坐标（物理像素），与 BarRectFor / PlaceBarTopLeft 的坐标系一致
    return capture::Rect{rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top};
}

void RecordControlBar::Destroy()
{
    if (timerId_ && hwnd_)
        KillTimer(hwnd_, timerId_);
    timerId_ = 0;
    if (hwnd_)
    {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (border_)
    {
        DestroyWindow(border_);
        border_ = nullptr;
    }
    if (classRegistered_ && instance_)
    {
        UnregisterClassW(kBarClass, instance_);
        classRegistered_ = false;
    }
    if (borderClassRegistered_ && instance_)
    {
        UnregisterClassW(kBorderClass, instance_);
        borderClassRegistered_ = false;
    }
    if (uiFont_)
    {
        DeleteObject(uiFont_);
        uiFont_ = nullptr;
    }
    if (timerFont_)
    {
        DeleteObject(timerFont_);
        timerFont_ = nullptr;
    }
    if (btnFont_)
    {
        DeleteObject(btnFont_);
        btnFont_ = nullptr;
    }
    affinityOk_ = false;
    readyMode_ = false;
    paused_ = false;
    finalizing_ = false;
    progress_ = 0;
    dotPhase_ = false;
    trackingMouse_ = false;
    hover_ = -1;
    pressed_ = -1;
    elapsed_ = L"00:00:00";
    audioLevelEnabled_ = false;
    audioLevel_.store(0.0f);
    vuW_ = 0;
    vuX_ = 0;
    onPause_ = onStop_ = onDiscard_ = nullptr;
    onStart_ = onCancel_ = nullptr;
    onToggleSettings_ = nullptr;
    gearW_ = 0;
    gearRc_ = RECT{0, 0, 0, 0};
}

void RecordControlBar::DeleteFonts()
{
    if (uiFont_)
    {
        DeleteObject(uiFont_);
        uiFont_ = nullptr;
    }
    if (timerFont_)
    {
        DeleteObject(timerFont_);
        timerFont_ = nullptr;
    }
    if (btnFont_)
    {
        DeleteObject(btnFont_);
        btnFont_ = nullptr;
    }
}

void RecordControlBar::BuildMetrics(unsigned dpi)
{
    dpi_ = dpi ? dpi : 96u;
    uiFont_ = CreateFontW(-S(12, dpi_), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    timerFont_ = CreateFontW(-S(12, dpi_), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
    btnFont_ = CreateFontW(-S(11, dpi_), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    HDC dc = GetDC(nullptr);
    if (readyMode_)
    {
        vuX_ = 0;
        vuW_ = 0;
        stateW_ = TextWidth(dc, uiFont_, L"待录制") + S(2, dpi_);
        timerW_ = 0;
        pauseW_ = TextWidth(dc, btnFont_, L"开始录制") + 2 * S(8, dpi_);
        stopW_ = TextWidth(dc, btnFont_, L"取消") + 2 * S(8, dpi_);
        discardW_ = 0;
        ReleaseDC(nullptr, dc);
        padX_ = S(10, dpi_);
        gap_ = S(6, dpi_);
        height_ = S(34, dpi_);
        dotSize_ = S(8, dpi_);
        dotGap_ = S(6, dpi_);
        sepGap_ = S(8, dpi_);
        sepW_ = (std::max)(1, S(1, dpi_));
        btnH_ = S(24, dpi_);
        btnPad_ = S(8, dpi_);
        int x = padX_;
        dotX_ = x;
        x += dotSize_ + dotGap_;
        stateX_ = x;
        x += stateW_ + gap_;
        // 齿轮按钮：方形，略小于控制条高度；布局为 ● 待录制 | [齿轮] | 分隔 | 开始录制 | 取消
        gearW_ = height_ - 2 * S(5, dpi_);
        const int y = (height_ - btnH_) / 2;
        const int gy = (height_ - gearW_) / 2;
        gearRc_ = RECT{x, gy, x + gearW_, gy + gearW_};
        x += gearW_ + gap_;
        sepX_ = x;
        x += sepW_ + sepGap_;
        pauseRc_ = RECT{x, y, x + pauseW_, y + btnH_};
        x += pauseW_ + gap_;
        stopRc_ = RECT{x, y, x + stopW_, y + btnH_};
        x += stopW_;
        discardRc_ = RECT{0, 0, 0, 0};
        width_ = x + padX_;
        return;
    }
    gearW_ = 0;
    gearRc_ = RECT{0, 0, 0, 0};
    stateW_ = std::max({TextWidth(dc, uiFont_, L"正在录制"),
                        TextWidth(dc, uiFont_, L"已暂停"),
                        TextWidth(dc, uiFont_, L"正在生成视频")}) + S(2, dpi_);
    timerW_ = TextWidth(dc, timerFont_, L"00:00:00") + S(2, dpi_);
    const int pauseText = std::max(TextWidth(dc, btnFont_, L"暂停"), TextWidth(dc, btnFont_, L"继续"));
    const int stopText = TextWidth(dc, btnFont_, L"停止并生成");
    const int discardText = TextWidth(dc, btnFont_, L"放弃");
    ReleaseDC(nullptr, dc);

    padX_ = S(10, dpi_);
    gap_ = S(6, dpi_);
    height_ = S(34, dpi_);
    dotSize_ = S(8, dpi_);
    dotGap_ = S(6, dpi_);
    sepGap_ = S(8, dpi_);
    sepW_ = (std::max)(1, S(1, dpi_));
    btnH_ = S(24, dpi_);
    btnPad_ = S(8, dpi_);
    pauseW_ = pauseText + 2 * btnPad_;
    stopW_ = stopText + 2 * btnPad_;
    discardW_ = discardText + 2 * btnPad_;

    int x = padX_;
    dotX_ = x;
    x += dotSize_ + dotGap_;
    stateX_ = x;
    x += stateW_ + gap_;
    timerX_ = x;
    x += timerW_;
    // 电平条：声音开启时插在计时与分隔符之间；关闭时宽度为 0，不留空位
    if (audioLevelEnabled_)
    {
        const int barW = (std::max)(2, S(3, dpi_));
        const int barGap = (std::max)(1, S(2, dpi_));
        vuX_ = x + S(6, dpi_);
        vuW_ = 5 * barW + 4 * barGap;
        x = vuX_ + vuW_;
    }
    else
    {
        vuX_ = 0;
        vuW_ = 0;
    }
    x += sepGap_;
    sepX_ = x;
    x += sepW_ + sepGap_;
    const int y = (height_ - btnH_) / 2;
    pauseRc_ = RECT{x, y, x + pauseW_, y + btnH_};
    x += pauseW_ + gap_;
    stopRc_ = RECT{x, y, x + stopW_, y + btnH_};
    x += stopW_ + gap_;
    discardRc_ = RECT{x, y, x + discardW_, y + btnH_};
    x += discardW_;
    width_ = x + padX_;
}

void RecordControlBar::Trigger(int id)
{
    if (readyMode_)
    {
        if (id == 0 && onStart_)
            onStart_();
        else if (id == 1 && onCancel_)
            onCancel_();
        else if (id == 2 && onToggleSettings_)
            onToggleSettings_();
        return;
    }
    if (id == 0 && onPause_)
        onPause_();
    else if (id == 1 && onStop_)
        onStop_();
    else if (id == 2 && onDiscard_)
        onDiscard_();
}

int RecordControlBar::HitButton(int x, int y) const
{
    if (finalizing_ && !readyMode_)
        return -1;
    POINT pt{x, y};
    if (PtInRect(&pauseRc_, pt))
        return 0;
    if (PtInRect(&stopRc_, pt))
        return 1;
    if (readyMode_)
    {
        // 待录制分支独立 id 空间：0=开始录制、1=取消、2=齿轮（与录制中 0/1/2 互不冲突）
        if (PtInRect(&gearRc_, pt))
            return 2;
        return -1;
    }
    if (PtInRect(&discardRc_, pt))
        return 2;
    return -1;
}

void RecordControlBar::DrawButton(HDC dc, const RECT& rc, const wchar_t* text, int id)
{
    const bool hover = hover_ == id && pressed_ != id;
    const bool pressed = pressed_ == id;
    const bool primary = readyMode_ ? (id == 0) : (id == 1);   // 待录制「录制」/ 录制中「停止并生成」白底突出
    const bool amber = !readyMode_ && paused_ && !finalizing_;
    COLORREF fill = 0, border = 0, textColor = 0;
    if (primary)
    {
        fill = pressed ? record_colors::kPrimaryFillPressed
                       : (hover ? record_colors::kPrimaryFillHover : record_colors::kPrimaryFill);
        border = record_colors::kPrimaryFill;
        textColor = amber ? record_colors::kPrimaryTextPaused : record_colors::kPrimaryText;
    }
    else if (amber)
    {
        fill = pressed ? record_colors::kBaseLightPressed
                       : (hover ? record_colors::kBaseLightHover : record_colors::kBaseLight);
        border = record_colors::kSecondaryBorder;
        textColor = record_colors::kPrimaryFill;
    }
    else
    {
        fill = pressed ? record_colors::kSecondaryFillPressed
                       : (hover ? record_colors::kSecondaryFillHover : record_colors::kSecondaryFill);
        border = record_colors::kSecondaryBorder;
        textColor = record_colors::kPrimaryFill;
    }

    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, S(8, dpi_), S(8, dpi_));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);

    SelectObject(dc, btnFont_);
    SetTextColor(dc, textColor);
    RECT tr = rc;
    DrawTextW(dc, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

void RecordControlBar::DrawGearIcon(HDC dc, const RECT& rc)
{
    const bool hover = hover_ == 2 && pressed_ != 2;
    const bool pressed = pressed_ == 2;
    const COLORREF fill = pressed ? record_colors::kSecondaryFillPressed
                                  : (hover ? record_colors::kSecondaryFillHover : record_colors::kSecondaryFill);
    const COLORREF border = record_colors::kSecondaryBorder;
    const COLORREF iconColor = pressed ? record_colors::kPrimaryText : record_colors::kPrimaryFill;

    HBRUSH bg = CreateSolidBrush(fill);
    HPEN borderPen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBrush = SelectObject(dc, bg);
    HGDIOBJ oldPen = SelectObject(dc, borderPen);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, S(6, dpi_), S(6, dpi_));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(bg);
    DeleteObject(borderPen);

    // 三条横线图标（替代原齿轮造型，24px 小尺寸下边缘更清晰、不糊）
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    const int cx = (rc.left + rc.right) / 2;
    const int cy = (rc.top + rc.bottom) / 2;
    const int halfLineW = (std::min)(w, h) / 2 - S(5, dpi_);   // 线条半宽，留出内边距
    const int lineThick = (std::max)(1, S(2, dpi_));           // 线条粗细
    const int lineGap = (std::max)(2, S(5, dpi_));             // 三条线之间的垂直间距
    if (halfLineW > 1)
    {
        HBRUSH iconBrush = CreateSolidBrush(iconColor);
        for (int i = -1; i <= 1; ++i)
        {
            const int y = cy + i * lineGap;
            RECT lineRc{cx - halfLineW, y - lineThick / 2, cx + halfLineW, y - lineThick / 2 + lineThick};
            FillRect(dc, &lineRc, iconBrush);
        }
        DeleteObject(iconBrush);
    }
}

void RecordControlBar::PaintBar(HDC dc)
{
    RECT rc{0, 0, width_, height_};
    const bool amber = paused_ && !finalizing_;
    HBRUSH bg = CreateSolidBrush(amber ? record_colors::kBaseLight : record_colors::kBase);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);

    if (readyMode_)
    {
        HBRUSH dotBrush = CreateSolidBrush(record_colors::kReadyDot);
        HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        HGDIOBJ oldBrush = SelectObject(dc, dotBrush);
        const int cy = height_ / 2;
        Ellipse(dc, dotX_, cy - dotSize_ / 2, dotX_ + dotSize_, cy + dotSize_ / 2);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(dotBrush);

        SelectObject(dc, uiFont_);
        SetTextColor(dc, record_colors::kPrimaryFill);
        RECT sr{stateX_, 0, stateX_ + stateW_, height_};
        DrawTextW(dc, L"待录制", -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        DrawGearIcon(dc, gearRc_);

        RECT sp{sepX_, height_ / 4, sepX_ + sepW_, height_ - height_ / 4};
        HBRUSH spBrush = CreateSolidBrush(record_colors::kSeparator);
        FillRect(dc, &sp, spBrush);
        DeleteObject(spBrush);

        DrawButton(dc, pauseRc_, L"开始录制", 0);
        DrawButton(dc, stopRc_, L"取消", 1);
        return;
    }

    // 录制中红点闪烁（明暗交替）；暂停 / 收尾时保持常亮
    const COLORREF dotColor = (amber || finalizing_ || dotPhase_) ? record_colors::kDotActive
                                                                  : record_colors::kDotDim;
    HBRUSH dotBrush = CreateSolidBrush(dotColor);
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    HGDIOBJ oldBrush = SelectObject(dc, dotBrush);
    const int cy = height_ / 2;
    Ellipse(dc, dotX_, cy - dotSize_ / 2, dotX_ + dotSize_, cy + dotSize_ / 2);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(dotBrush);

    SelectObject(dc, uiFont_);
    SetTextColor(dc, record_colors::kPrimaryFill);
    RECT sr{stateX_, 0, stateX_ + stateW_, height_};
    const wchar_t* stateText = finalizing_ ? L"正在生成视频" : (paused_ ? L"已暂停" : L"正在录制");
    DrawTextW(dc, stateText, -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(dc, timerFont_);
    RECT tr{timerX_, 0, timerX_ + timerW_, height_};
    DrawTextW(dc, elapsed_.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (audioLevelEnabled_ && vuW_ > 0)
    {
        // 5 根细竖条：高度随归一化电平跳动，每根加基于 GetTickCount 的相位偏移避免完全同步
        const int barW = (std::max)(2, S(3, dpi_));
        const int barGap = (std::max)(1, S(2, dpi_));
        const int maxH = S(14, dpi_);
        const int baseH = (std::max)(3, S(3, dpi_));
        const float level = std::clamp(audioLevel_.load(), 0.0f, 1.0f);
        const double t = static_cast<double>(GetTickCount());
        const int bottom = height_ / 2 + maxH / 2;
        HBRUSH barBrush = CreateSolidBrush(record_colors::kProgressTrack);
        HBRUSH hotBrush = CreateSolidBrush(record_colors::kProgressFill);
        for (int i = 0; i < 5; ++i)
        {
            // 每根条的相位不同（sin 相位差），高度在自身的 0.55~1.0 区间内波动
            const double phase = t / 90.0 + i * 1.7;
            const double wobble = 0.55 + 0.45 * ((std::sin(phase) + 1.0) * 0.5);
            int h = baseH + static_cast<int>(level * static_cast<float>(maxH - baseH) * wobble);
            h = std::clamp(h, baseH, maxH);
            const int left = vuX_ + i * (barW + barGap);
            RECT br{left, bottom - h, left + barW, bottom};
            FillRect(dc, &br, h * 5 >= maxH * 4 ? hotBrush : barBrush);
        }
        DeleteObject(barBrush);
        DeleteObject(hotBrush);
    }

    RECT sp{sepX_, height_ / 4, sepX_ + sepW_, height_ - height_ / 4};
    HBRUSH spBrush = CreateSolidBrush(record_colors::kSeparator);
    FillRect(dc, &sp, spBrush);
    DeleteObject(spBrush);

    if (!finalizing_)
    {
        DrawButton(dc, pauseRc_, paused_ ? L"继续" : L"暂停", 0);
        DrawButton(dc, stopRc_, L"停止并生成", 1);
        DrawButton(dc, discardRc_, L"放弃", 2);
    }

    if (finalizing_)
    {
        const int ph = (std::max)(2, S(3, dpi_));
        HBRUSH pb = CreateSolidBrush(record_colors::kProgressFill);
        RECT pr{0, height_ - ph, 0, height_};
        if (progress_ < 0)
        {
            // 不确定态：一条占 35% 宽的白条按时间循环平移动画
            const double t = static_cast<double>(GetTickCount() % 1200) / 1200.0;
            const int bw = (std::max)(1, static_cast<int>(width_ * 0.35));
            const int left = static_cast<int>(t * (width_ + bw)) - bw;
            pr.left = (std::max)(0, left);
            pr.right = (std::min)(width_, left + bw);
        }
        else
        {
            pr.left = 0;
            pr.right = width_ * std::clamp(progress_, 0, 100) / 100;
        }
        if (pr.right > pr.left)
            FillRect(dc, &pr, pb);
        DeleteObject(pb);
    }
}

void RecordControlBar::PaintBorder(HWND hwnd, HDC dc)
{
    RECT rc{};
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0)
        return;

    HBRUSH key = CreateSolidBrush(kColorKey);
    FillRect(dc, &rc, key);
    DeleteObject(key);

    const int minDim = (std::min)(static_cast<int>(rc.right), static_cast<int>(rc.bottom));
    const int maxThick = (std::max)(1, minDim / 4);
    const int white = (std::min)(maxThick, (std::max)(1, S(1, dpi_)));
    const int red = (std::min)(maxThick, (std::max)(2, S(2, dpi_)));
    HBRUSH whiteBrush = CreateSolidBrush(record_colors::kProgressFill);
    HBRUSH redBrush = CreateSolidBrush(record_colors::kBase);
    auto frame = [&](int inset, int thick, HBRUSH brush) {
        if (thick <= 0)
            return;
        RECT top{inset, inset, rc.right - inset, inset + thick};
        RECT bottom{inset, rc.bottom - inset - thick, rc.right - inset, rc.bottom - inset};
        RECT left{inset, inset + thick, inset + thick, rc.bottom - inset - thick};
        RECT right{rc.right - inset - thick, inset + thick, rc.right - inset, rc.bottom - inset - thick};
        FillRect(dc, &top, brush);
        FillRect(dc, &bottom, brush);
        FillRect(dc, &left, brush);
        FillRect(dc, &right, brush);
    };
    frame(0, white, whiteBrush);
    frame(white, (std::min)(red, maxThick - white), redBrush);
    DeleteObject(whiteBrush);
    DeleteObject(redBrush);
}

void RecordControlBar::UpdateElapsed(const std::wstring& text)
{
    if (readyMode_ || text.empty() || text == elapsed_)
        return;
    elapsed_ = text;
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void RecordControlBar::SetPaused(bool paused)
{
    if (readyMode_ || paused_ == paused)
        return;
    paused_ = paused;
    if (paused_)
        dotPhase_ = false;
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void RecordControlBar::SetProgress(int percent)
{
    if (readyMode_)
        return;
    finalizing_ = true;
    progress_ = percent;
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void RecordControlBar::SetAudioLevel(float level01)
{
    audioLevel_.store(std::clamp(level01, 0.0f, 1.0f));
    // 仅录制中窗口需要重绘；待录制状态或窗口尚未创建时只更新缓存值
    if (hwnd_ && !readyMode_)
        InvalidateRect(hwnd_, nullptr, FALSE);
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

LRESULT CALLBACK RecordControlBar::BorderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* self = reinterpret_cast<RecordControlBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->border_ == hwnd)
        return self->HandleBorderMessage(hwnd, msg, wp, lp);
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT RecordControlBar::HandleBorderMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        PaintBorder(hwnd, dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT RecordControlBar::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        PaintBar(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wp == kAnimTimer)
        {
            if (finalizing_)
            {
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (!paused_)
            {
                const bool phase = ((GetTickCount() / 600) % 2) != 0;
                if (phase != dotPhase_)
                {
                    dotPhase_ = phase;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
    {
        const int hit = HitButton(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (hit != hover_)
        {
            hover_ = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (!trackingMouse_)
        {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            trackingMouse_ = true;
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        trackingMouse_ = false;
        if (hover_ != -1 || pressed_ != -1)
        {
            hover_ = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            SetCursor(LoadCursorW(nullptr, HitButton(pt.x, pt.y) >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
    {
        const int hit = HitButton(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (hit >= 0)
        {
            pressed_ = hit;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP:
    {
        const int hit = HitButton(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        const int pressed = pressed_;
        pressed_ = -1;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        InvalidateRect(hwnd, nullptr, FALSE);
        if (pressed >= 0 && hit == pressed)
            Trigger(pressed);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (pressed_ != -1)
        {
            pressed_ = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_CLOSE:
        return 0;                   // 只能由「停止并生成 / 放弃」结束，避免窗口被关掉后停不下来
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::record
