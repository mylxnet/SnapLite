#include "dialogs/AboutDialog.h"

#include <windows.h>

#include <memory>
#include <string>

#include "app/DialogPolicy.h"
#include "util/Logger.h"
#include "util/Strings.h"
#include "version.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace snaplite::dialogs {
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteAboutDialog";
constexpr int kIdClose = 4001;
constexpr COLORREF kSecondaryColor = RGB(0x5B, 0x62, 0x70);   // #5B6270 版本 / 技术栈

struct AboutState
{
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    UINT dpi = 96;
    HFONT font = nullptr;       // 9 pt
    HFONT fontTitle = nullptr;  // 12 pt 粗体
    HWND icon = nullptr;
    HWND title = nullptr;
    HWND version = nullptr;
    HWND stack = nullptr;
    HWND close = nullptr;
    WNDPROC closeProc = nullptr;
    HICON loadedIcon = nullptr;
    bool positioned = false;
};

std::unique_ptr<AboutState> g_aboutState;
HWND g_aboutWindow = nullptr;

AboutState* StateOf(HWND hwnd)
{
    return reinterpret_cast<AboutState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

int Scale(const AboutState* st, int dip)
{
    return MulDiv(dip, static_cast<int>(st->dpi), 96);
}

UINT GetDpiForHwnd(HWND hwnd)
{
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
    static const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    if (getDpiForWindow)
    {
        const UINT dpi = hwnd ? getDpiForWindow(hwnd) : 0;
        if (dpi != 0)
            return dpi;
    }

    HDC dc = GetDC(nullptr);
    const int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc)
        ReleaseDC(nullptr, dc);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

void AdjustRectForDpi(RECT* rect, DWORD style, DWORD exStyle, UINT dpi)
{
    using AdjustForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
    static const auto adjustForDpi = reinterpret_cast<AdjustForDpiFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    if (adjustForDpi)
    {
        adjustForDpi(rect, style, FALSE, exStyle, dpi);
        return;
    }
    AdjustWindowRectEx(rect, style, FALSE, exStyle);
}

HFONT CreateUiFont(UINT dpi, int pointSize, int weight)
{
    // 负值 = 字符高度；pointSize 单位 pt，按显示器 DPI 换算成物理像素
    return CreateFontW(-MulDiv(pointSize, static_cast<int>(dpi), 72), 0, 0, 0, weight,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
}

void ApplyFonts(AboutState* st)
{
    if (st->font)
    {
        SendMessageW(st->version, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
        SendMessageW(st->stack, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
        SendMessageW(st->close, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
    }
    if (st->fontTitle)
        SendMessageW(st->title, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontTitle), TRUE);
}

void RecreateFonts(AboutState* st)
{
    if (st->font)
        DeleteObject(st->font);
    if (st->fontTitle)
        DeleteObject(st->fontTitle);
    st->font = CreateUiFont(st->dpi, 9, FW_NORMAL);
    st->fontTitle = CreateUiFont(st->dpi, 12, FW_BOLD);
    if (!st->font || !st->fontTitle)
        log::ErrorW(L"创建关于窗口字体失败");
    ApplyFonts(st);
}

void LoadAppIcon(AboutState* st)
{
    // 56 DIP 换算成当前 DPI 的物理像素；LoadImage 选最接近的图标尺寸
    const int size = Scale(st, 56);
    HICON icon = reinterpret_cast<HICON>(LoadImageW(st->instance, MAKEINTRESOURCEW(1),
                                                    IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
    if (!icon)
    {
        log::ErrorW(L"关于窗口加载应用图标失败");
        return;
    }
    if (st->loadedIcon)
        DestroyIcon(st->loadedIcon);
    st->loadedIcon = icon;
    SendMessageW(st->icon, STM_SETICON, reinterpret_cast<WPARAM>(icon), 0);
}

void Layout(AboutState* st)
{
    if (!st->hwnd)
        return;

    const int margin = Scale(st, 20);
    const int clientWidth = Scale(st, 360);
    const int iconSize = Scale(st, 56);
    const int lineHeight = Scale(st, 18);

    int y = margin;
    MoveWindow(st->icon, (clientWidth - iconSize) / 2, y, iconSize, iconSize, TRUE);
    y += iconSize + Scale(st, 10);

    const int titleHeight = Scale(st, 26);
    MoveWindow(st->title, margin, y, clientWidth - 2 * margin, titleHeight, TRUE);
    y += titleHeight + Scale(st, 4);

    MoveWindow(st->version, margin, y, clientWidth - 2 * margin, lineHeight, TRUE);
    y += lineHeight + Scale(st, 10);

    const int stackHeight = Scale(st, 60);   // 三行，行高约 20 DIP
    MoveWindow(st->stack, margin, y, clientWidth - 2 * margin, stackHeight, TRUE);
    y += stackHeight + Scale(st, 12);

    const int buttonWidth = Scale(st, 78);
    const int buttonHeight = Scale(st, 30);
    MoveWindow(st->close, clientWidth - margin - buttonWidth, y, buttonWidth, buttonHeight, TRUE);
    y += buttonHeight + margin;

    RECT rect{0, 0, clientWidth, y};
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(st->hwnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(st->hwnd, GWL_EXSTYLE));
    AdjustRectForDpi(&rect, style, exStyle, st->dpi);
    const int windowWidth = rect.right - rect.left;
    const int windowHeight = rect.bottom - rect.top;

    int x = 0;
    int yPos = 0;
    if (st->positioned)
    {
        RECT current{};
        GetWindowRect(st->hwnd, &current);
        x = current.left;
        yPos = current.top;
    }
    else
    {
        RECT work{};
        if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0))
        {
            log::WarnW(L"读取工作区失败，按主屏尺寸居中");
            work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        }
        x = work.left + ((work.right - work.left) - windowWidth) / 2;
        yPos = work.top + ((work.bottom - work.top) - windowHeight) / 2;
    }

    if (!SetWindowPos(st->hwnd, nullptr, x, yPos, windowWidth, windowHeight,
                      SWP_NOZORDER | SWP_NOACTIVATE))
        log::ErrorW(L"关于窗口定位失败，错误码 " + std::to_wstring(GetLastError()));
    st->positioned = true;
}

LRESULT CALLBACK CloseButtonProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<AboutState*>(GetWindowLongPtrW(GetParent(hwnd), GWLP_USERDATA));
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        PostMessageW(GetParent(hwnd), WM_CLOSE, 0, 0);
        return 0;
    }
    return CallWindowProcW(st ? st->closeProc : nullptr, hwnd, msg, wp, lp);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    AboutState* st = StateOf(hwnd);

    switch (msg)
    {
    case WM_CREATE:
    {
        st = reinterpret_cast<AboutState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        st->hwnd = hwnd;
        st->dpi = GetDpiForHwnd(hwnd);

        st->font = CreateUiFont(st->dpi, 9, FW_NORMAL);
        st->fontTitle = CreateUiFont(st->dpi, 12, FW_BOLD);
        if (!st->font || !st->fontTitle)
            log::ErrorW(L"创建关于窗口字体失败");

        st->icon = CreateWindowExW(0, L"STATIC", L"",
                                   WS_CHILD | WS_VISIBLE | SS_ICON | SS_CENTERIMAGE,
                                   0, 0, 10, 10, hwnd, nullptr, st->instance, nullptr);
        st->title = CreateWindowExW(0, L"STATIC", L"SnapLite",
                                    WS_CHILD | WS_VISIBLE | SS_CENTER | SS_NOPREFIX,
                                    0, 0, 10, 10, hwnd, nullptr, st->instance, nullptr);
        st->version = CreateWindowExW(0, L"STATIC", AboutVersionLine().c_str(),
                                      WS_CHILD | WS_VISIBLE | SS_CENTER | SS_NOPREFIX,
                                      0, 0, 10, 10, hwnd, nullptr, st->instance, nullptr);
        st->stack = CreateWindowExW(0, L"STATIC",
                                    L"C++20 · Win32 · Direct2D\r\nTesseract 5 · ZXing-cpp\r\nMIT License",
                                    WS_CHILD | WS_VISIBLE | SS_CENTER | SS_NOPREFIX,
                                    0, 0, 10, 10, hwnd, nullptr, st->instance, nullptr);
        st->close = CreateWindowExW(0, L"BUTTON", L"关闭",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                    0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(kIdClose),
                                    st->instance, nullptr);
        if (st->close)
        {
            st->closeProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(st->close, GWLP_WNDPROC,
                                  reinterpret_cast<LONG_PTR>(&CloseButtonProc)));
        }

        ApplyFonts(st);
        LoadAppIcon(st);
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wp) == kIdClose)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        break;

    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wp);
        HWND control = reinterpret_cast<HWND>(lp);
        SetBkMode(dc, TRANSPARENT);
        const bool secondary = control == st->version || control == st->stack;
        SetTextColor(dc, secondary ? kSecondaryColor : GetSysColor(COLOR_WINDOWTEXT));
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        break;

    case WM_DPICHANGED:
        if (!st)
            break;
        st->dpi = LOWORD(wp);   // 低 16 位 = 新 DPI
        RecreateFonts(st);
        LoadAppIcon(st);
        Layout(st);
        {
            const RECT* suggested = reinterpret_cast<const RECT*>(lp);
            RECT current{};
            GetWindowRect(hwnd, &current);
            if (!SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                              current.right - current.left, current.bottom - current.top,
                              SWP_NOZORDER | SWP_NOACTIVATE))
                log::ErrorW(L"DPI 变化后调整关于窗口位置失败，错误码 " +
                            std::to_wstring(GetLastError()));
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_NCDESTROY:
        if (st)
        {
            if (st->font) DeleteObject(st->font);
            if (st->fontTitle) DeleteObject(st->fontTitle);
            st->font = nullptr;
            st->fontTitle = nullptr;
            if (st->loadedIcon)
            {
                DestroyIcon(st->loadedIcon);
                st->loadedIcon = nullptr;
            }
            st->hwnd = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        if (g_aboutWindow == hwnd)
        {
            g_aboutWindow = nullptr;
            app::UnregisterDialog(hwnd);
            g_aboutState.reset();
        }
        break;

    default:
        break;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

std::wstring AboutVersionLine()
{
    return std::wstring(L"v") + strings::ToWide(SNAPLITE_VERSION) + L" by Mr lin";
}

void ShowAboutDialog(HINSTANCE inst)
{
    if (g_aboutWindow && IsWindow(g_aboutWindow))
    {
        SetForegroundWindow(g_aboutWindow);
        return;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册关于窗口类失败");
        MessageBoxW(nullptr, L"打开关于失败：无法注册窗口类，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        return;
    }

    auto state = std::make_unique<AboutState>();
    state->instance = inst;
    AboutState* statePtr = state.get();
    g_aboutState = std::move(state);

    HWND hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, kWindowClass, L"关于",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                                0, 0, 360, 380, nullptr, nullptr, inst, statePtr);
    if (!hwnd)
    {
        log::ErrorW(L"创建关于窗口失败");
        MessageBoxW(nullptr, L"打开关于失败：窗口创建失败，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        g_aboutState.reset();
        return;
    }

    g_aboutWindow = hwnd;
    app::RegisterDialog(app::DialogKind::About, hwnd);
    Layout(statePtr);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    if (statePtr->close)
        SetFocus(statePtr->close);
}

} // namespace snaplite::dialogs
