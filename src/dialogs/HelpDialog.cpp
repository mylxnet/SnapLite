#include "dialogs/HelpDialog.h"

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "app/DialogPolicy.h"
#include "settings/HotkeyEdit.h"
#include "util/Logger.h"
#include "util/Strings.h"
#include "version.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace snaplite::dialogs {
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteHelpDialog";
constexpr int kIdClose = 3001;
constexpr COLORREF kSignatureColor = RGB(0x8A, 0x91, 0x9C);  // #8A919C

HWND g_helpWindow = nullptr;

struct HelpState
{
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    UINT dpi = 96;
    HFONT font = nullptr;       // 正文 9 pt
    HFONT fontBold = nullptr;   // 左列 9 pt 粗体
    HWND close = nullptr;
    HWND signature = nullptr;
    HWND divider = nullptr;
    std::vector<HWND> lefts;
    std::vector<HWND> rights;
    std::vector<HWND> rows;     // 所有行静态文本，便于销毁 / 套字体
    WNDPROC closeProc = nullptr;
    bool positioned = false;
};

std::unique_ptr<HelpState> g_helpState;

HelpState* StateOf(HWND hwnd)
{
    return reinterpret_cast<HelpState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

int Scale(const HelpState* st, int dip)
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
    // 负值 = 字符高度；9 pt 按显示器 DPI 换算成物理像素
    return CreateFontW(-MulDiv(pointSize, static_cast<int>(dpi), 72), 0, 0, 0, weight,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
}

std::wstring SignatureText()
{
    return std::wstring(L"v") + strings::ToWide(SNAPLITE_VERSION) + L" by Mr lin";
}

void ApplyFonts(HelpState* st)
{
    if (st->font)
    {
        for (HWND control : st->rows)
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
        SendMessageW(st->signature, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
        SendMessageW(st->close, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
    }
    if (st->fontBold)
    {
        for (HWND control : st->lefts)
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontBold), TRUE);
    }
}

void RecreateFonts(HelpState* st)
{
    if (st->font)
        DeleteObject(st->font);
    if (st->fontBold)
        DeleteObject(st->fontBold);
    st->font = CreateUiFont(st->dpi, 9, FW_NORMAL);
    st->fontBold = CreateUiFont(st->dpi, 9, FW_BOLD);
    if (!st->font || !st->fontBold)
        log::ErrorW(L"创建帮助窗口字体失败");
    ApplyFonts(st);
}

int MeasureTextHeight(HDC dc, HFONT font, const std::wstring& text, int width)
{
    if (!dc || !font || width <= 0)
        return 0;
    HGDIOBJ old = SelectObject(dc, font);
    RECT rect{0, 0, width, 0};
    // DT_WORDBREAK：中英文都按可用宽度换行；DT_NOPREFIX 让 & 不被当作快捷键前缀
    DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    return rect.bottom - rect.top;
}

void DestroyRows(HelpState* st)
{
    for (HWND control : st->rows)
        DestroyWindow(control);
    st->rows.clear();
    st->lefts.clear();
    st->rights.clear();
}

void BuildRows(HelpState* st, const app::HotkeyDef& hotkey)
{
    DestroyRows(st);

    for (const auto& row : HelpRows(hotkey))
    {
        HWND left = CreateWindowExW(0, L"STATIC", row.first.c_str(),
                                    WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                    0, 0, 10, 10, st->hwnd, nullptr, st->instance, nullptr);
        HWND right = CreateWindowExW(0, L"STATIC", row.second.c_str(),
                                     WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                     0, 0, 10, 10, st->hwnd, nullptr, st->instance, nullptr);
        if (!left || !right)
        {
            log::ErrorW(L"创建帮助行失败");
            if (left) DestroyWindow(left);
            if (right) DestroyWindow(right);
            continue;
        }
        st->lefts.push_back(left);
        st->rights.push_back(right);
        st->rows.push_back(left);
        st->rows.push_back(right);
    }
    ApplyFonts(st);
}

void Layout(HelpState* st)
{
    if (!st->hwnd)
        return;

    const int margin = Scale(st, 20);
    const int leftWidth = Scale(st, 150);
    const int gap = Scale(st, 12);
    const int rowGap = Scale(st, 12);
    const int clientWidth = Scale(st, 480);
    const int rightWidth = clientWidth - 2 * margin - leftWidth - gap;
    const int lineHeight = Scale(st, 18);

    HDC dc = GetDC(st->hwnd);
    int y = margin;
    for (size_t i = 0; i < st->lefts.size(); ++i)
    {
        const std::wstring leftText = [&] {
            wchar_t buffer[512]{};
            GetWindowTextW(st->lefts[i], buffer, 512);
            return std::wstring(buffer);
        }();
        const std::wstring rightText = [&] {
            wchar_t buffer[1024]{};
            GetWindowTextW(st->rights[i], buffer, 1024);
            return std::wstring(buffer);
        }();

        int leftHeight = MeasureTextHeight(dc, st->fontBold, leftText, leftWidth);
        int rightHeight = MeasureTextHeight(dc, st->font, rightText, rightWidth);
        if (leftHeight <= 0) leftHeight = lineHeight;
        if (rightHeight <= 0) rightHeight = lineHeight;
        const int rowHeight = leftHeight > rightHeight ? leftHeight : rightHeight;

        MoveWindow(st->lefts[i], margin, y, leftWidth, rowHeight, TRUE);
        MoveWindow(st->rights[i], margin + leftWidth + gap, y, rightWidth, rowHeight, TRUE);

        y += rowHeight + rowGap;
    }
    if (dc)
        ReleaseDC(st->hwnd, dc);

    y += Scale(st, 2);
    MoveWindow(st->divider, margin, y, clientWidth - 2 * margin, 1, TRUE);
    y += Scale(st, 10);

    const int buttonWidth = Scale(st, 78);
    const int buttonHeight = Scale(st, 30);
    MoveWindow(st->signature, margin, y + (buttonHeight - lineHeight) / 2,
               Scale(st, 180), lineHeight, TRUE);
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
        log::ErrorW(L"帮助窗口定位失败，错误码 " + std::to_wstring(GetLastError()));
    st->positioned = true;
}

LRESULT CALLBACK CloseButtonProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* st = reinterpret_cast<HelpState*>(GetWindowLongPtrW(GetParent(hwnd), GWLP_USERDATA));
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        PostMessageW(GetParent(hwnd), WM_CLOSE, 0, 0);
        return 0;
    }
    return CallWindowProcW(st ? st->closeProc : nullptr, hwnd, msg, wp, lp);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    HelpState* st = StateOf(hwnd);

    switch (msg)
    {
    case WM_CREATE:
    {
        st = reinterpret_cast<HelpState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        st->hwnd = hwnd;
        st->dpi = GetDpiForHwnd(hwnd);

        const HICON icon = LoadIconW(st->instance, MAKEINTRESOURCEW(1));
        if (icon)
        {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        }

        st->font = CreateUiFont(st->dpi, 9, FW_NORMAL);
        st->fontBold = CreateUiFont(st->dpi, 9, FW_BOLD);
        st->signature = CreateWindowExW(0, L"STATIC", SignatureText().c_str(),
                                        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                        0, 0, 10, 10, hwnd, nullptr, st->instance, nullptr);
        st->divider = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
                                      0, 0, 10, 1, hwnd, nullptr, st->instance, nullptr);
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
        if (!st->font || !st->fontBold)
            log::ErrorW(L"创建帮助窗口字体失败");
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
        SetTextColor(dc, control == st->signature ? kSignatureColor : GetSysColor(COLOR_WINDOWTEXT));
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
        Layout(st);
        {
            const RECT* suggested = reinterpret_cast<const RECT*>(lp);
            RECT current{};
            GetWindowRect(hwnd, &current);
            if (!SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                              current.right - current.left, current.bottom - current.top,
                              SWP_NOZORDER | SWP_NOACTIVATE))
                log::ErrorW(L"DPI 变化后调整帮助窗口位置失败，错误码 " +
                            std::to_wstring(GetLastError()));
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_NCDESTROY:
        if (st)
        {
            DestroyRows(st);
            if (st->font) DeleteObject(st->font);
            if (st->fontBold) DeleteObject(st->fontBold);
            st->font = nullptr;
            st->fontBold = nullptr;
            st->hwnd = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        if (g_helpWindow == hwnd)
        {
            g_helpWindow = nullptr;
            app::UnregisterDialog(hwnd);
            g_helpState.reset();   // 窗口已销毁，状态随窗口释放
        }
        break;

    default:
        break;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

std::vector<std::pair<std::wstring, std::wstring>> HelpRows(const app::HotkeyDef& hotkey)
{
    return {
        {settings::HotkeyDisplay(hotkey), L"开始截图"},
        {L"拖拽", L"框选截图区域"},
        {L"拖手柄 / 拖选区", L"调整大小 / 移动（加标注前）"},
        {L"工具栏", L"标注、马赛克、撤销、识别文字、二维码、保存、取消、复制"},
        {L"双击选区 / Enter", L"复制图片并退出（选中标注工具时双击不复制）"},
        {L"Ctrl+C", L"复制图片并退出"},
        {L"Ctrl+S", L"另存为"},
        {L"Ctrl+Z", L"撤销"},
        {L"ESC", L"关闭结果面板；再按一次退出截图"},
        {L"结果面板「复制」/「在浏览器打开」", L"完成后退出截图"},
        // 2026-12-09 新增，放在末尾以保持原有顺序
        {L"双击程序 / 双击托盘图标", L"开始截图"},
    };
}

void ShowHelpDialog(HINSTANCE inst, const app::HotkeyDef& hotkey)
{
    if (g_helpWindow && IsWindow(g_helpWindow))
    {
        if (HelpState* existing = StateOf(g_helpWindow))
        {
            BuildRows(existing, hotkey);
            Layout(existing);
        }
        SetForegroundWindow(g_helpWindow);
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
        log::ErrorW(L"注册帮助窗口类失败");
        MessageBoxW(nullptr, L"打开帮助失败：无法注册窗口类，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        return;
    }

    auto state = std::make_unique<HelpState>();
    state->instance = inst;
    HelpState* statePtr = state.get();
    g_helpState = std::move(state);

    HWND hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, kWindowClass, L"帮助手册",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                                0, 0, 480, 460, nullptr, nullptr, inst, statePtr);
    if (!hwnd)
    {
        log::ErrorW(L"创建帮助窗口失败");
        MessageBoxW(nullptr, L"打开帮助失败：窗口创建失败，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        g_helpState.reset();
        return;
    }

    g_helpWindow = hwnd;
    app::RegisterDialog(app::DialogKind::Help, hwnd);
    BuildRows(statePtr, hotkey);
    Layout(statePtr);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    if (statePtr->close)
        SetFocus(statePtr->close);
}

} // namespace snaplite::dialogs
