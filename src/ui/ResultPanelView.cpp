#include "ui/ResultPanelView.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "ui/ResultPanel.h"
#include "util/Clipboard.h"
#include "util/Logger.h"
#include "util/UrlPolicy.h"

namespace snaplite::ui {
namespace {

constexpr const wchar_t* kPanelClass = L"SnapLiteResultPanel";
constexpr const wchar_t* kListClass = L"SnapLiteResultPanelList";

// DIP 尺寸（demo .pn）
constexpr double kPanelWidthDip = 320.0;
constexpr double kTitleHeightDip = 34.0;
constexpr double kPadDip = 12.0;
constexpr double kPadTopDip = 10.0;
constexpr double kEditHeightDip = 150.0;
constexpr double kButtonHeightDip = 28.0;
constexpr double kButtonGapDip = 8.0;
constexpr double kBottomPadDip = 12.0;
constexpr double kRadiusDip = 6.0;
constexpr double kCloseSizeDip = 26.0;
constexpr double kItemGapDip = 8.0;

// 与 demo 一致的配色（0xRRGGBB）
constexpr COLORREF kTitleBg = RGB(0xF6, 0xF7, 0xF9);
constexpr COLORREF kTitleLine = RGB(0xEC, 0xEE, 0xF1);
constexpr COLORREF kInk = RGB(0x1F, 0x23, 0x29);
constexpr COLORREF kGray = RGB(0x5B, 0x62, 0x70);
constexpr COLORREF kAccent = RGB(0x4B, 0x3F, 0xE3);
constexpr COLORREF kDanger = RGB(0xC6, 0x28, 0x28);
constexpr COLORREF kEditBorder = RGB(0xD6, 0xD9, 0xDE);
constexpr COLORREF kItemBorder = RGB(0xEC, 0xEE, 0xF1);
constexpr COLORREF kButtonBorder = RGB(0xC9, 0xCD, 0xD4);

// 控件 ID
constexpr int kFooterCloseId = 1001;
constexpr int kFooterCopyId = 1002;
constexpr int kFooterErrorCloseId = 1003;
constexpr int kListId = 1100;
constexpr int kQrButtonBase = 2000;   // 偶数 = 复制，奇数 = 在浏览器打开

constexpr UINT_PTR kSpinTimer = 1;

bool IsPrimaryButton(int id)
{
    if (id == kFooterCopyId)
        return true;
    return id >= kQrButtonBase && ((id - kQrButtonBase) % 2) == 0;
}

// 白色画刷（系统库存对象，不需要释放）
HBRUSH WhiteBrush()
{
    return static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
}

void FillSolid(HDC dc, const RECT& rc, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    if (!brush)
    {
        log::ErrorW(L"结果面板画刷创建失败，颜色 0x" + std::to_wstring(color));
        return;
    }
    FillRect(dc, &rc, brush);
    DeleteObject(brush);
}

// 圆角矩形描边（不填充）；radius 为圆角半径（物理像素）
void StrokeRoundRect(HDC dc, const RECT& rc, int radius, COLORREF color, int widthPx)
{
    HPEN pen = CreatePen(PS_SOLID, widthPx < 1 ? 1 : widthPx, color);
    if (!pen)
    {
        log::ErrorW(L"结果面板画笔创建失败，颜色 0x" + std::to_wstring(color));
        return;
    }
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

} // namespace

ResultPanelView::~ResultPanelView()
{
    Destroy();
}

int ResultPanelView::D(double dip) const
{
    return static_cast<int>(std::lround(dip * scale_));
}

bool ResultPanelView::Create(HWND parent, HINSTANCE instance, double scale, std::wstring* error)
{
    parent_ = parent;
    instance_ = instance;
    scale_ = scale > 0.0 ? scale : 1.0;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &ResultPanelView::WndProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPanelClass;
    if (RegisterClassExW(&wc))
    {
        classRegistered_ = true;
    }
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        if (error)
            *error = L"注册结果面板窗口类失败";
        log::ErrorW(L"注册结果面板窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }

    // 列表容器：二维码条目较多时提供纵向滚动
    WNDCLASSEXW lc{};
    lc.cbSize = sizeof(lc);
    lc.lpfnWndProc = &ResultPanelView::ContainerProc;
    lc.hInstance = instance_;
    lc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    lc.lpszClassName = kListClass;
    if (!RegisterClassExW(&lc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        if (error)
            *error = L"注册结果面板列表类失败";
        log::ErrorW(L"注册结果面板列表类失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }

    // 子窗口：父窗口绘制时不覆盖它（WS_CLIPCHILDREN 由父窗口设置）
    hwnd_ = CreateWindowExW(0, kPanelClass, L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                            0, 0, 0, 0, parent_, nullptr, instance_, this);
    if (!hwnd_)
    {
        if (error)
            *error = L"创建结果面板窗口失败";
        log::ErrorW(L"创建结果面板窗口失败，错误码 " + std::to_wstring(GetLastError()));
        return false;
    }

    // 字号均为字符高度（物理像素），CreateFontW 用负值表示
    fontTitle_ = CreateFontW(-D(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    fontText_ = CreateFontW(-D(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    fontSmall_ = CreateFontW(-D(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    fontMono_ = CreateFontW(-D(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            FIXED_PITCH | FF_MODERN, L"Consolas");
    fontButton_ = CreateFontW(-D(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    if (!fontTitle_ || !fontText_ || !fontSmall_ || !fontMono_ || !fontButton_)
    {
        if (error)
            *error = L"创建结果面板字体失败";
        log::ErrorW(L"创建结果面板字体失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }
    return true;
}

void ResultPanelView::Destroy()
{
    if (hwnd_)
        KillTimer(hwnd_, kSpinTimer);
    DestroyChildren();   // 先销毁子控件，再销毁面板窗口
    if (hwnd_)
    {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (classRegistered_)
    {
        UnregisterClassW(kPanelClass, instance_);
        classRegistered_ = false;
    }
    if (instance_)
        UnregisterClassW(kListClass, instance_);

    HFONT* fonts[] = {&fontTitle_, &fontText_, &fontSmall_, &fontMono_, &fontButton_};
    for (HFONT* font : fonts)
    {
        if (*font)
        {
            DeleteObject(*font);
            *font = nullptr;
        }
    }
    visible_ = false;
    state_ = State::Hidden;
}

void ResultPanelView::DestroyChildren()
{
    if (edit_)
    {
        DestroyWindow(edit_);
        edit_ = nullptr;
    }
    for (int i = 0; i < footerCount_; ++i)
    {
        if (footer_[i])
        {
            DestroyWindow(footer_[i]);
            footer_[i] = nullptr;
        }
    }
    footerCount_ = 0;
    if (container_)
    {
        DestroyWindow(container_);   // 容器销毁时一并销毁里面的 EDIT / 按钮
        container_ = nullptr;
    }
    rowEdits_.clear();
    rowCopy_.clear();
    rowOpen_.clear();
    rowRects_.clear();
    rowEditRects_.clear();
    rowButtonRects_.clear();
    rowTextHeights_.clear();
    contentHeight_ = 0;
    scrollY_ = 0;
    editProc_ = nullptr;
}

void ResultPanelView::Hide()
{
    visible_ = false;
    state_ = State::Hidden;
    if (hwnd_)
    {
        KillTimer(hwnd_, kSpinTimer);
        ShowWindow(hwnd_, SW_HIDE);
    }
    DestroyChildren();
}

void ResultPanelView::ShowBusy(Kind kind, const std::wstring& message)
{
    kind_ = kind;
    state_ = State::Busy;
    busyText_ = message.empty() ? L"识别中…" : message;
    progressText_.clear();
    text_.clear();
    error_.clear();
    rows_.clear();
    moved_ = false;
    visible_ = true;
    BuildChildren();
    if (hwnd_)
    {
        if (!SetTimer(hwnd_, kSpinTimer, 80, nullptr))
            log::WarnW(L"创建结果面板转圈定时器失败，识别中不再转动");
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void ResultPanelView::ShowProgress(const ocr::Progress& progress)
{
    progressText_ = progress.message;
    if (state_ == State::Busy && hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void ResultPanelView::ShowText(const ocr::OcrResult& result)
{
    kind_ = Kind::Text;
    progressText_.clear();
    if (result.ok)
    {
        text_ = result.text;
        error_.clear();
        state_ = text_.empty() ? State::TextEmpty : State::Text;
    }
    else
    {
        text_.clear();
        error_ = result.error;
        state_ = State::TextError;
    }
    visible_ = true;
    if (hwnd_)
        KillTimer(hwnd_, kSpinTimer);
    BuildChildren();
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void ResultPanelView::ShowQr(const std::vector<qr::QrItem>& items)
{
    kind_ = Kind::Qr;
    progressText_.clear();
    error_.clear();
    text_.clear();
    rows_.clear();
    rows_.reserve(items.size());
    for (const qr::QrItem& item : items)
        rows_.push_back(QrRow{item.text, util::IsOpenableUrl(item.text)});

    state_ = rows_.empty() ? State::QrEmpty : State::QrList;
    visible_ = true;
    if (hwnd_)
        KillTimer(hwnd_, kSpinTimer);
    BuildChildren();
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

void ResultPanelView::ShowError(Kind kind, const std::wstring& error)
{
    kind_ = kind;
    progressText_.clear();
    text_.clear();
    rows_.clear();
    error_ = error;
    state_ = State::TextError;
    visible_ = true;
    if (hwnd_)
        KillTimer(hwnd_, kSpinTimer);
    BuildChildren();
    if (hwnd_)
        InvalidateRect(hwnd_, nullptr, FALSE);
}

int ResultPanelView::MeasureWrapped(HWND reference, HFONT font, const std::wstring& text,
                                    int width, int maxHeight) const
{
    if (width <= 0 || text.empty())
        return 0;

    HDC dc = GetDC(reference ? reference : hwnd_);
    if (!dc)
    {
        log::WarnW(L"结果面板文字测量失败：无法取得设备上下文");
        return D(20.0);
    }
    HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;
    RECT rc{0, 0, width, maxHeight > 0 ? maxHeight : 0};
    const int height = DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rc,
                                 DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    if (old)
        SelectObject(dc, old);
    ReleaseDC(reference ? reference : hwnd_, dc);
    return height > 0 ? height : D(20.0);
}

capture::Size ResultPanelView::CalculateSize() const
{
    const int w = D(kPanelWidthDip);
    const int title = D(kTitleHeightDip);

    switch (state_)
    {
    case State::Busy:
    {
        // 18 上边距 + 20 转圈行 + 6 间距 + 20 进度行（始终预留）+ 16 下边距
        return capture::Size{w, title + D(18) + D(20) + D(6) + D(20) + D(16)};
    }
    case State::Text:
    case State::TextEmpty:
    {
        // 标题 + 10 + EDIT 150 + 10 + 按钮 28 + 12
        return capture::Size{w, title + D(kPadTopDip) + D(kEditHeightDip) + D(10) +
                                    D(kButtonHeightDip) + D(kBottomPadDip)};
    }
    case State::TextError:
    case State::QrError:
    {
        const int textW = w - 2 * D(kPadDip);
        const int errorH = (std::max)(D(40.0), MeasureWrapped(hwnd_, fontText_, error_, textW, 0));
        return capture::Size{w, title + D(12) + errorH + D(12) + D(kButtonHeightDip) + D(kBottomPadDip)};
    }
    case State::QrEmpty:
        return capture::Size{w, title + D(18) + D(20) + D(18)};
    case State::QrList:
    {
        const int itemW = w - 2 * D(kPadDip);
        const int textW = (std::max)(D(40.0), itemW - 2 * D(10));
        int total = 0;
        for (const QrRow& row : rows_)
        {
            const int textH = (std::max)(D(20.0), MeasureWrapped(hwnd_, fontMono_, row.text, textW, 0) + D(2.0));
            // 上下各 8，文本后 8，按钮 28
            total += D(8) + textH + D(8) + D(kButtonHeightDip) + D(8) + D(kItemGapDip);
        }
        if (!rows_.empty())
            total -= D(kItemGapDip);
        int h = title + D(kPadTopDip) + total + D(kBottomPadDip);
        if (maxHeight_ > 0 && h > maxHeight_)
        {
            // 面板超过工作区高度：截断，内容区出现滚动条
            h = (std::max)(maxHeight_, title + D(kPadTopDip) + D(40) + D(kBottomPadDip));
        }
        return capture::Size{w, h};
    }
    case State::Hidden:
        break;
    }
    return capture::Size{w, title + D(80)};
}

capture::Size ResultPanelView::PixelSize() const
{
    return CalculateSize();
}

HWND ResultPanelView::CreateChildButton(HWND parent, int id, const std::wstring& text, HFONT font)
{
    HWND hw = CreateWindowExW(0, L"BUTTON", text.c_str(),
                              WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                              0, 0, 0, 0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                              instance_, nullptr);
    if (!hw)
    {
        log::ErrorW(L"创建结果面板按钮失败，错误码 " + std::to_wstring(GetLastError()));
        return nullptr;
    }
    SendMessageW(hw, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return hw;
}

std::wstring ResultPanelView::EditText(HWND edit) const
{
    if (!edit)
        return L"";
    const int length = GetWindowTextLengthW(edit);
    if (length <= 0)
        return L"";
    std::vector<wchar_t> buffer(static_cast<size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(edit, buffer.data(), length + 1);
    if (copied <= 0)
        return L"";

    // EDIT 返回 CRLF；复制到剪贴板时统一成 LF（同 TextCleanup）
    std::wstring out;
    out.reserve(static_cast<size_t>(copied));
    for (int i = 0; i < copied; ++i)
    {
        if (buffer[static_cast<size_t>(i)] != L'\r')
            out.push_back(buffer[static_cast<size_t>(i)]);
    }
    return out;
}

std::wstring ResultPanelView::ToCrlf(const std::wstring& text)
{
    std::wstring out;
    out.reserve(text.size() + 8);
    for (wchar_t ch : text)
    {
        if (ch == L'\r')
            continue;
        if (ch == L'\n')
            out.push_back(L'\r');
        out.push_back(ch);
    }
    return out;
}

void ResultPanelView::BuildChildren()
{
    DestroyChildren();
    if (!hwnd_)
        return;

    if (state_ == State::Text || state_ == State::TextEmpty)
    {
        const std::wstring content = state_ == State::Text ? text_ : L"(未识别到文字)";
        edit_ = CreateWindowExW(0, L"EDIT", ToCrlf(content).c_str(),
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_WANTRETURN |
                                    ES_AUTOVSCROLL | ES_NOHIDESEL | WS_TABSTOP,
                                0, 0, 0, 0, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kFooterCloseId + 100)),
                                instance_, nullptr);
        if (!edit_)
        {
            log::ErrorW(L"创建结果面板文字框失败，错误码 " + std::to_wstring(GetLastError()));
        }
        else
        {
            SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(fontText_), TRUE);
            // 文本上限 0x7FFFFFFE 个字符（EDIT 允许的最大值，避免长文被默认上限截断）
            SendMessageW(edit_, EM_SETLIMITTEXT, static_cast<WPARAM>(0x7FFFFFFE), 0);
            editProc_ = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(edit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&ResultPanelView::EditProc)));
            SetWindowLongPtrW(edit_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        }

        footer_[0] = CreateChildButton(hwnd_, kFooterCloseId, L"关闭", fontButton_);
        footer_[1] = CreateChildButton(hwnd_, kFooterCopyId, L"复制", fontButton_);
        footerCount_ = footer_[0] && footer_[1] ? 2 : 0;
    }
    else if (state_ == State::TextError || state_ == State::QrError)
    {
        footer_[0] = CreateChildButton(hwnd_, kFooterErrorCloseId, L"关闭", fontButton_);
        footerCount_ = footer_[0] ? 1 : 0;
    }
    else if (state_ == State::QrList)
    {
        container_ = CreateWindowExW(0, kListClass, L"",
                                     WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_VSCROLL,
                                     0, 0, 0, 0, hwnd_,
                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(kListId)), instance_, this);
        if (!container_)
        {
            log::ErrorW(L"创建结果面板列表容器失败，错误码 " + std::to_wstring(GetLastError()));
            return;
        }
        ShowScrollBar(container_, SB_VERT, FALSE);

        rowEdits_.reserve(rows_.size());
        rowCopy_.reserve(rows_.size());
        rowOpen_.reserve(rows_.size());
        for (size_t i = 0; i < rows_.size(); ++i)
        {
            HWND edit = CreateWindowExW(0, L"EDIT", ToCrlf(rows_[i].text).c_str(),
                                        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY |
                                            ES_AUTOVSCROLL | ES_NOHIDESEL,
                                        0, 0, 0, 0, container_, nullptr, instance_, nullptr);
            if (!edit)
            {
                log::ErrorW(L"创建二维码内容框失败，错误码 " + std::to_wstring(GetLastError()));
                continue;
            }
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(fontMono_), TRUE);
            // 文本上限 0x7FFFFFFE 个字符（EDIT 允许的最大值）
            SendMessageW(edit, EM_SETLIMITTEXT, static_cast<WPARAM>(0x7FFFFFFE), 0);
            const WNDPROC old = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&ResultPanelView::EditProc)));
            if (!editProc_)
                editProc_ = old;   // 编辑框原始窗口过程（EDIT 类共用同一个）
            SetWindowLongPtrW(edit, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
            rowEdits_.push_back(edit);

            const int copyId = kQrButtonBase + static_cast<int>(i) * 2;
            const int openId = copyId + 1;
            rowCopy_.push_back(CreateChildButton(container_, copyId, L"复制", fontButton_));
            rowOpen_.push_back(rows_[i].openable
                                   ? CreateChildButton(container_, openId, L"在浏览器打开", fontButton_)
                                   : nullptr);
        }
    }
    // Busy / QrEmpty 没有子控件
}

void ResultPanelView::UpdateRegion()
{
    if (!hwnd_ || rect_.w <= 0 || rect_.h <= 0)
        return;
    HRGN region = CreateRoundRectRgn(0, 0, rect_.w + 1, rect_.h + 1, D(kRadiusDip * 2.0), D(kRadiusDip * 2.0));
    if (!region)
    {
        log::WarnW(L"创建结果面板圆角区域失败，面板保持直角");
        return;
    }
    if (!SetWindowRgn(hwnd_, region, TRUE))
    {
        // 失败时区域所有权仍归调用方
        log::WarnW(L"设置结果面板圆角区域失败，错误码 " + std::to_wstring(GetLastError()));
        DeleteObject(region);
    }
}

void ResultPanelView::Place(capture::Rect rect)
{
    if (!hwnd_)
        return;
    rect_ = rect;
    if (!SetWindowPos(hwnd_, nullptr, rect.x, rect.y, rect.w, rect.h,
                      SWP_NOZORDER | SWP_NOACTIVATE))
    {
        log::ErrorW(L"设置结果面板位置失败，错误码 " + std::to_wstring(GetLastError()));
        return;
    }
    UpdateRegion();
    LayoutChildren();
    if (visible_)
    {
        ShowWindow(hwnd_, SW_SHOW);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void ResultPanelView::LayoutChildren()
{
    if (!hwnd_)
        return;
    const int w = rect_.w;
    const int title = D(kTitleHeightDip);
    const int pad = D(kPadDip);

    if (state_ == State::Text || state_ == State::TextEmpty)
    {
        const int editY = title + D(kPadTopDip);
        const int editH = D(kEditHeightDip);
        if (edit_)
        {
            // 向内收 1 px，让面板画的 1 px 边框不被 EDIT 盖住
            SetWindowPos(edit_, nullptr, pad + 1, editY + 1,
                         (std::max)(w - 2 * pad - 2, 1), (std::max)(editH - 2, 1),
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }

        // 底部按钮右对齐：关闭在左，复制在右
        const int btnY = editY + editH + D(10);
        const int btnH = D(kButtonHeightDip);
        HDC dc = GetDC(hwnd_);
        auto widthFor = [&](const wchar_t* text) {
            SIZE sz{};
            if (dc)
            {
                HGDIOBJ old = SelectObject(dc, fontButton_);
                GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &sz);
                if (old)
                    SelectObject(dc, old);
            }
            return (std::max)(D(64.0), static_cast<int>(sz.cx) + D(28.0));
        };
        const int copyW = widthFor(L"复制");
        const int closeW = widthFor(L"关闭");
        if (dc)
            ReleaseDC(hwnd_, dc);
        const int right = w - pad;
        if (footer_[1])
            SetWindowPos(footer_[1], nullptr, right - copyW, btnY, copyW, btnH, SWP_NOZORDER | SWP_NOACTIVATE);
        if (footer_[0])
            SetWindowPos(footer_[0], nullptr, right - copyW - D(kButtonGapDip) - closeW, btnY,
                         closeW, btnH, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    else if (state_ == State::TextError || state_ == State::QrError)
    {
        const int textW = w - 2 * pad;
        const int errorH = (std::max)(D(40.0), MeasureWrapped(hwnd_, fontText_, error_, textW, 0));
        const int btnY = title + D(12) + errorH + D(12);
        const int btnH = D(kButtonHeightDip);
        const int btnW = D(72.0);
        if (footer_[0])
            SetWindowPos(footer_[0], nullptr, w - pad - btnW, btnY, btnW, btnH,
                         SWP_NOZORDER | SWP_NOACTIVATE);
    }
    else if (state_ == State::QrList && container_)
    {
        const int bodyTop = title + D(kPadTopDip);
        const int bodyH = (std::max)(rect_.h - bodyTop - D(kBottomPadDip), 1);
        const int bodyW = (std::max)(w - 2 * pad, 1);
        SetWindowPos(container_, nullptr, pad, bodyTop, bodyW, bodyH, SWP_NOZORDER | SWP_NOACTIVATE);

        // 先按当前客户区宽度计算条目高度；内容超高时显示滚动条，再按变窄后的宽度重算
        for (int pass = 0; pass < 2; ++pass)
        {
            RECT cr{};
            GetClientRect(container_, &cr);
            const int itemW = cr.right;
            const int textW = (std::max)(D(40.0), itemW - 2 * D(10));
            int y = 0;
            rowRects_.assign(rows_.size(), RECT{});
            rowEditRects_.assign(rows_.size(), RECT{});
            rowButtonRects_.assign(rows_.size(), RECT{});
            rowTextHeights_.assign(rows_.size(), 0);
            for (size_t i = 0; i < rows_.size(); ++i)
            {
                const int textH = (std::max)(D(20.0),
                                             MeasureWrapped(container_, fontMono_, rows_[i].text, textW, 0) + D(2.0));
                const int rowH = D(8) + textH + D(8) + D(kButtonHeightDip) + D(8);
                rowRects_[i] = RECT{0, y, itemW, y + rowH};
                rowEditRects_[i] = RECT{D(10), y + D(8), (std::max)(itemW - 2 * D(10), 1), textH};
                rowButtonRects_[i] = RECT{0, y + D(8) + textH + D(8), itemW, y + rowH - D(8)};
                rowTextHeights_[i] = textH;
                y += rowH + D(kItemGapDip);
            }
            if (!rows_.empty())
                y -= D(kItemGapDip);
            contentHeight_ = y;

            const bool needScroll = contentHeight_ > cr.bottom;
            ShowScrollBar(container_, SB_VERT, needScroll);
            if (!needScroll || pass == 1)
                break;
        }

        SCROLLINFO si{};
        si.cbSize = sizeof(si);
        si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin = 0;
        si.nMax = (std::max)(contentHeight_ - 1, 0);
        RECT cr{};
        GetClientRect(container_, &cr);
        si.nPage = static_cast<UINT>((std::max)(static_cast<int>(cr.bottom), 0));
        scrollY_ = std::clamp(scrollY_, 0, (std::max)(contentHeight_ - static_cast<int>(cr.bottom), 0));
        si.nPos = scrollY_;
        SetScrollInfo(container_, SB_VERT, &si, TRUE);

        for (size_t i = 0; i < rows_.size(); ++i)
        {
            if (i < rowEdits_.size() && rowEdits_[i])
            {
                const RECT& r = rowEditRects_[i];
                SetWindowPos(rowEdits_[i], nullptr, r.left, r.top - scrollY_, r.right - r.left, r.bottom - r.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            const RECT& br = rowButtonRects_[i];
            const int btnH = br.bottom - br.top;
            if (i < rowCopy_.size() && rowCopy_[i])
            {
                const int btnW = D(64.0);
                SetWindowPos(rowCopy_[i], nullptr, br.right - D(10) - btnW, br.top - scrollY_, btnW, btnH,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (i < rowOpen_.size() && rowOpen_[i])
            {
                const int btnW = D(104.0);
                const int copyW = D(64.0);
                SetWindowPos(rowOpen_[i], nullptr, br.right - D(10) - copyW - D(kButtonGapDip) - btnW,
                             br.top - scrollY_, btnW, btnH, SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }
}

void ResultPanelView::ScrollQrBy(int deltaPx)
{
    if (!container_ || state_ != State::QrList)
        return;
    RECT cr{};
    GetClientRect(container_, &cr);
    const int maxScroll = (std::max)(contentHeight_ - static_cast<int>(cr.bottom), 0);
    const int next = std::clamp(scrollY_ + deltaPx, 0, maxScroll);
    if (next == scrollY_)
        return;
    scrollY_ = next;

    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask = SIF_POS;
    si.nPos = scrollY_;
    SetScrollInfo(container_, SB_VERT, &si, TRUE);

    for (size_t i = 0; i < rowEdits_.size(); ++i)
    {
        if (rowEdits_[i])
        {
            const RECT& r = rowEditRects_[i];
            SetWindowPos(rowEdits_[i], nullptr, r.left, r.top - scrollY_, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        // 按钮在条目内右对齐：复制贴右边距，打开按钮在其左侧
        const RECT& br = rowButtonRects_[i];
        if (i < rowCopy_.size() && rowCopy_[i])
        {
            SetWindowPos(rowCopy_[i], nullptr, br.right - D(10.0) - D(64.0), br.top - scrollY_, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        if (i < rowOpen_.size() && rowOpen_[i])
        {
            const int x = br.right - D(10.0) - D(64.0) - D(kButtonGapDip) - D(104.0);
            SetWindowPos(rowOpen_[i], nullptr, x, br.top - scrollY_, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    InvalidateRect(container_, nullptr, TRUE);
}

void ResultPanelView::Notify(const wchar_t* text)
{
    if (onNotice_)
        onNotice_(text);
}

void ResultPanelView::RequestClose()
{
    // 不在自己的窗口过程里销毁自己：投递给父窗口处理
    if (parent_)
        PostMessageW(parent_, kResultPanelCloseMessage, 0, 0);
}

bool ResultPanelView::CopyText(const std::wstring& text, WPARAM doneCode)
{
    util::IClipboard& clipboard = clipboard_ ? *clipboard_ : util::SystemClipboard();
    if (util::SetText(clipboard, hwnd_, text))
    {
        // 成功：通知遮罩结束会话（由遮罩统一收尾，不在自己的窗口过程里销毁自己）
        if (parent_)
            PostMessageW(parent_, kResultPanelDoneMessage, doneCode, 0);
        return true;
    }
    // 失败：不退出，留在面板里可重试
    Notify(L"剪贴板被占用，复制失败");
    if (hwnd_)
        SetFocus(hwnd_);
    return false;
}

void ResultPanelView::CopyOcrText()
{
    std::wstring text = edit_ ? EditText(edit_) : text_;
    CopyText(text, 1);   // 1 = 文字已复制
}

void ResultPanelView::CopyQrRow(size_t index)
{
    if (index >= rows_.size())
        return;
    // 任务说明 P4：二维码「复制」与文字复制同一套提示
    CopyText(rows_[index].text, 2);   // 2 = 二维码内容已复制
}

void ResultPanelView::OpenQrRow(size_t index)
{
    if (index >= rows_.size() || !rows_[index].openable)
        return;
    std::wstring error;
    if (!util::OpenUrl(rows_[index].text, &error))
    {
        log::WarnW(L"打开二维码网址失败：" + error);
        Notify(L"无法打开浏览器");
        if (hwnd_)
            SetFocus(hwnd_);
        return;
    }
    // 成功：结束会话，否则置顶的遮罩会挡住浏览器
    if (parent_)
        PostMessageW(parent_, kResultPanelDoneMessage, 3, 0);
}

void ResultPanelView::PaintPanel(HDC dc)
{
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    FillRect(dc, &rc, WhiteBrush());

    const int title = D(kTitleHeightDip);
    RECT titleRect{0, 0, rc.right, title};
    FillSolid(dc, titleRect, kTitleBg);
    RECT lineRect{0, (std::max)(title - 1, 0), rc.right, title};
    FillSolid(dc, lineRect, kTitleLine);

    SetBkMode(dc, TRANSPARENT);

    // 标题
    const wchar_t* titleText = kind_ == Kind::Qr ? L"二维码识别" : L"识别文字";
    HGDIOBJ oldFont = SelectObject(dc, fontTitle_);
    SetTextColor(dc, kInk);
    RECT tr{D(kPadDip), 0, rc.right - D(kPadDip) - D(kCloseSizeDip), title};
    DrawTextW(dc, titleText, static_cast<int>(wcslen(titleText)), &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // 关闭 ×（26 DIP 见方，右内边距 6 DIP）
    RECT closeRect{rc.right - D(kCloseSizeDip) - D(6), (title - D(kCloseSizeDip)) / 2,
                   rc.right - D(6), (title - D(kCloseSizeDip)) / 2 + D(kCloseSizeDip)};
    SetTextColor(dc, kGray);
    RECT closeText = closeRect;
    DrawTextW(dc, L"×", 1, &closeText, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    switch (state_)
    {
    case State::Busy:
    {
        RECT body{0, title, rc.right, rc.bottom};
        PaintBusy(dc, body);
        break;
    }
    case State::Text:
    case State::TextEmpty:
    {
        // EDIT 边框：1 px #D6D9DE，圆角 4 DIP（EDIT 本身无边框，压在里面 1 px）
        if (edit_)
        {
            RECT er{D(kPadDip), title + D(kPadTopDip),
                    rc.right - D(kPadDip), title + D(kPadTopDip) + D(kEditHeightDip)};
            StrokeRoundRect(dc, er, D(4.0), kEditBorder, 1);
        }
        break;
    }
    case State::TextError:
    case State::QrError:
    {
        const int textW = rc.right - 2 * D(kPadDip);
        const int errorH = (std::max)(D(40.0), MeasureWrapped(hwnd_, fontText_, error_, textW, 0));
        RECT er{D(kPadDip), title + D(12), rc.right - D(kPadDip), title + D(12) + errorH};
        SetTextColor(dc, kDanger);
        SelectObject(dc, fontText_);
        DrawTextW(dc, error_.c_str(), static_cast<int>(error_.size()), &er,
                  DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        break;
    }
    case State::QrEmpty:
    {
        RECT body{0, title + D(18), rc.right, title + D(18) + D(20)};
        SetTextColor(dc, kGray);
        SelectObject(dc, fontText_);
        DrawTextW(dc, L"未发现二维码", 6, &body, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        break;
    }
    case State::QrList:
    case State::Hidden:
        break;
    }

    if (oldFont)
        SelectObject(dc, oldFont);
}

void ResultPanelView::PaintBusy(HDC dc, const RECT& body)
{
    const int w = body.right - body.left;
    const int pad = D(kPadDip);

    // 转圈 + 「识别中…」水平居中
    HGDIOBJ oldFont = SelectObject(dc, fontText_);
    SIZE textSize{};
    GetTextExtentPoint32W(dc, busyText_.c_str(), static_cast<int>(busyText_.size()), &textSize);
    const int spinner = D(16.0);
    const int gap = D(8.0);
    const int total = spinner + gap + textSize.cx;
    const int x = (w - total) / 2;
    const int rowTop = body.top + D(18);
    const int cy = rowTop + D(10);

    // 圆环：半径 8 DIP，线宽 2 DIP（半径不是直径）
    HPEN pen = CreatePen(PS_SOLID, (std::max)(1, D(2.0)), kAccent);
    if (pen)
    {
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        const int r = spinner / 2;
        const double startRad = static_cast<double>(spinAngle_) * 3.14159265358979 / 180.0;
        const double endRad = static_cast<double>(spinAngle_ + 270) * 3.14159265358979 / 180.0;
        POINT start{x + r + static_cast<LONG>(r * std::cos(startRad)),
                    cy - static_cast<LONG>(r * std::sin(startRad))};
        POINT end{x + r + static_cast<LONG>(r * std::cos(endRad)),
                  cy - static_cast<LONG>(r * std::sin(endRad))};
        Arc(dc, x, cy - r, x + spinner, cy + r, start.x, start.y, end.x, end.y);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
    else
    {
        log::WarnW(L"创建结果面板转圈画笔失败");
    }

    SetTextColor(dc, kGray);
    RECT tr{x + spinner + gap, rowTop, x + total, rowTop + D(20)};
    DrawTextW(dc, busyText_.c_str(), static_cast<int>(busyText_.size()), &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // 下载语言包等进度消息
    if (!progressText_.empty())
    {
        SelectObject(dc, fontSmall_);
        RECT pr{pad, rowTop + D(26), w - pad, rowTop + D(46)};
        DrawTextW(dc, progressText_.c_str(), static_cast<int>(progressText_.size()), &pr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    if (oldFont)
        SelectObject(dc, oldFont);
}

void ResultPanelView::PaintQrContainer(HWND container, HDC dc)
{
    RECT rc{};
    GetClientRect(container, &rc);
    FillRect(dc, &rc, WhiteBrush());

    for (size_t i = 0; i < rowRects_.size(); ++i)
    {
        RECT r = rowRects_[i];
        r.top -= scrollY_;
        r.bottom -= scrollY_;
        if (r.bottom < rc.top || r.top > rc.bottom)
            continue;
        StrokeRoundRect(dc, r, D(4.0), kItemBorder, 1);
    }
}

void ResultPanelView::DrawOwnerButton(const DRAWITEMSTRUCT& item)
{
    const bool primary = IsPrimaryButton(static_cast<int>(item.CtlID));
    const COLORREF bg = primary ? kAccent : RGB(255, 255, 255);
    const COLORREF border = primary ? kAccent : kButtonBorder;
    const COLORREF fg = primary ? RGB(255, 255, 255) : kInk;

    HDC dc = item.hDC;
    RECT rc = item.rcItem;

    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HBRUSH brush = CreateSolidBrush(bg);
    if (!pen || !brush)
    {
        log::ErrorW(L"绘制结果面板按钮失败：画笔画刷创建失败");
        if (pen)
            DeleteObject(pen);
        if (brush)
            DeleteObject(brush);
        return;
    }
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, D(8.0), D(8.0));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);

    wchar_t text[64]{};
    GetWindowTextW(item.hwndItem, text, 64);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    HGDIOBJ oldFont = SelectObject(dc, fontButton_);
    DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (oldFont)
        SelectObject(dc, oldFont);
}

LRESULT CALLBACK ResultPanelView::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ResultPanelView* self = reinterpret_cast<ResultPanelView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<ResultPanelView*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self)
        return self->Handle(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ResultPanelView::ContainerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ResultPanelView* self = reinterpret_cast<ResultPanelView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<ResultPanelView*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self)
        return self->HandleContainer(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ResultPanelView::EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ResultPanelView* self = reinterpret_cast<ResultPanelView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        if (self)
            self->RequestClose();
        return 0;
    }
    if (msg == WM_CHAR && wp == 27)
        return 0;
    if (self && self->editProc_)
        return CallWindowProcW(self->editProc_, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ResultPanelView::Handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        if (dc)
            PaintPanel(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_TIMER:
        if (wp == kSpinTimer)
        {
            spinAngle_ = (spinAngle_ + 30) % 360;   // 80 ms 转 30°
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_CTLCOLOREDIT:
    {
        HDC dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, kInk);
        SetBkColor(dc, RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(WhiteBrush());
    }

    case WM_DRAWITEM:
        DrawOwnerButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case kFooterCloseId:
        case kFooterErrorCloseId:
            RequestClose();
            return 0;
        case kFooterCopyId:
            CopyOcrText();
            return 0;
        default:
            break;
        }
        break;

    case WM_LBUTTONDOWN:
    {
        const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (pt.y >= 0 && pt.y < D(kTitleHeightDip))
        {
            POINT screen{};
            GetCursorPos(&screen);
            const RECT closeRect = {rect_.w - D(kCloseSizeDip) - D(6),
                                    (D(kTitleHeightDip) - D(kCloseSizeDip)) / 2,
                                    rect_.w - D(6),
                                    (D(kTitleHeightDip) + D(kCloseSizeDip)) / 2};
            if (PtInRect(&closeRect, pt))
            {
                closePressed_ = true;
                SetCapture(hwnd);
                return 0;
            }
            dragging_ = true;
            dragOffset_ = POINT{screen.x - rect_.x, screen.y - rect_.y};
            SetCapture(hwnd);
        }
        return 0;
    }

    case WM_MOUSEMOVE:
        if (dragging_)
        {
            POINT screen{};
            GetCursorPos(&screen);
            const capture::Rect old = rect_;
            RECT parentRect{};
            GetClientRect(parent_, &parentRect);   // 面板坐标与父客户区同坐标系
            int x = screen.x - dragOffset_.x;
            int y = screen.y - dragOffset_.y;
            x = std::clamp(x, 0, (std::max)(static_cast<int>(parentRect.right) - rect_.w, 0));
            y = std::clamp(y, 0, (std::max)(static_cast<int>(parentRect.bottom) - rect_.h, 0));
            if (x != rect_.x || y != rect_.y)
            {
                rect_.x = x;
                rect_.y = y;
                if (!SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE))
                    log::WarnW(L"拖动结果面板失败，错误码 " + std::to_wstring(GetLastError()));
                moved_ = true;
                if (onMoved_)
                    onMoved_(old, rect_);
            }
            return 0;
        }
        break;

    case WM_LBUTTONUP:
    {
        const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (closePressed_)
        {
            closePressed_ = false;
            const RECT closeRect = {rect_.w - D(kCloseSizeDip) - D(6),
                                    (D(kTitleHeightDip) - D(kCloseSizeDip)) / 2,
                                    rect_.w - D(6),
                                    (D(kTitleHeightDip) + D(kCloseSizeDip)) / 2};
            if (PtInRect(&closeRect, pt))
                RequestClose();
            return 0;
        }
        dragging_ = false;
        return 0;
    }

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT)
        {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            const RECT closeRect = {rect_.w - D(kCloseSizeDip) - D(6),
                                    (D(kTitleHeightDip) - D(kCloseSizeDip)) / 2,
                                    rect_.w - D(6),
                                    (D(kTitleHeightDip) + D(kCloseSizeDip)) / 2};
            if (PtInRect(&closeRect, pt))
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
            else if (pt.y >= 0 && pt.y < D(kTitleHeightDip))
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            else
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
        break;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            RequestClose();
            return 0;
        }
        break;

    case WM_MOUSEWHEEL:
        if (container_)
        {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            ScrollQrBy(-(delta / 120) * D(60.0));   // 一格滚 60 DIP
            return 0;
        }
        break;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ResultPanelView::HandleContainer(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        if (dc)
            PaintQrContainer(hwnd, dc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_DRAWITEM:
        DrawOwnerButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;

    case WM_COMMAND:
    {
        const int id = static_cast<int>(LOWORD(wp));
        if (HIWORD(wp) == BN_CLICKED && id >= kQrButtonBase)
        {
            const size_t index = static_cast<size_t>((id - kQrButtonBase) / 2);
            if (((id - kQrButtonBase) % 2) == 0)
                CopyQrRow(index);
            else
                OpenQrRow(index);
            return 0;
        }
        break;
    }

    case WM_VSCROLL:
    {
        SCROLLINFO si{};
        si.cbSize = sizeof(si);
        si.fMask = SIF_ALL;
        if (!GetScrollInfo(hwnd, SB_VERT, &si))
            return 0;
        int pos = static_cast<int>(si.nPos);
        switch (LOWORD(wp))
        {
        case SB_LINEUP:    pos -= D(40.0); break;
        case SB_LINEDOWN:  pos += D(40.0); break;
        case SB_PAGEUP:    pos -= static_cast<int>(si.nPage); break;
        case SB_PAGEDOWN:  pos += static_cast<int>(si.nPage); break;
        case SB_THUMBTRACK: pos = si.nTrackPos; break;
        case SB_TOP:       pos = 0; break;
        case SB_BOTTOM:    pos = static_cast<int>(si.nMax); break;
        default: break;
        }
        ScrollQrBy(pos - scrollY_);
        return 0;
    }

    case WM_MOUSEWHEEL:
    {
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        ScrollQrBy(-(delta / 120) * D(60.0));
        return 0;
    }

    case WM_CTLCOLOREDIT:
    {
        HDC dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, RGB(0x1F, 0x23, 0x29));
        SetBkColor(dc, RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(WhiteBrush());
    }

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::ui
