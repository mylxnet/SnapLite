#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include "record/RecordSettingsPopover.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>

#include "record/RecordOverlayLayout.h"
#include "util/Logger.h"

namespace snaplite::record {
namespace {

constexpr const wchar_t* kPopoverClass = L"SnapLiteRecordSettingsPopover";

constexpr int kIdDir = 201;
constexpr int kIdBrowse = 202;
constexpr int kIdName = 203;
constexpr int kIdRegen = 204;
constexpr int kIdQuality = 205;
constexpr int kIdAudioCheck = 206;
constexpr int kIdAudioSource = 207;
constexpr int kIdPointerCheck = 208;
constexpr int kIdError = 209;
// 编辑框焦点高亮边框的子类化 ID（同一窗口类内唯一即可）
constexpr UINT_PTR kEditSubclassId = 1;

constexpr COLORREF kTextColor = RGB(0x1F, 0x23, 0x29);
constexpr COLORREF kLabelColor = RGB(0x5B, 0x62, 0x70);
constexpr COLORREF kDetailColor = RGB(0x5B, 0x62, 0x70);
constexpr COLORREF kNoteColor = RGB(0x8A, 0x90, 0x9D);
constexpr COLORREF kErrText = RGB(0xB4, 0x23, 0x18);
constexpr COLORREF kErrBg = RGB(0xFD, 0xEC, 0xEC);
// v1.0.7 视觉标准化：与截图选区一致的蓝紫色强调色
constexpr COLORREF kAccentColor = RGB(75, 63, 227);

// 手写 GUID（与 RecordSettingsDialog.cpp 同一套，不依赖 MinGW libuuid 导出符号）
constexpr GUID kClsidFileOpenDialog = {
    0xdc1c5a9c, 0xe88a, 0x4dde, {0xa5, 0xa1, 0x60, 0xf8, 0x2a, 0x20, 0xae, 0xf7}};
constexpr IID kIidFileOpenDialog = {
    0xd57c7288, 0xd4ad, 0x4768, {0xbe, 0x02, 0x9d, 0x96, 0x95, 0x32, 0xd9, 0x60}};
constexpr IID kIidShellItem = {
    0x43826d1e, 0xe718, 0x42ee, {0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe}};
constexpr GUID kFolderClientGuid = {
    0x3a7d1f52, 0x8c44, 0x4e91, {0xb2, 0x66, 0x9d, 0x2f, 0x04, 0x51, 0xc8, 0x77}};

RECT WorkAreaForPoint(POINT pt)
{
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const HMONITOR monitor = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (monitor && GetMonitorInfoW(monitor, &info))
        return info.rcWork;
    RECT work{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0))
        return work;
    return RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
}

// 复用 RecordSettingsDialog.cpp 的浏览文件夹实现（IFileOpenDialog + FOS_PICKFOLDERS + ClearClientData）
bool PickFolder(HWND owner, const std::wstring& initialDir, std::wstring& out)
{
    out.clear();
    IFileOpenDialog* dialog = nullptr;
    const HRESULT hrCreate = CoCreateInstance(kClsidFileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                              kIidFileOpenDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(hrCreate) || !dialog)
    {
        log::ErrorW(L"创建选择文件夹对话框失败，错误码 " +
                    std::to_wstring(static_cast<unsigned long>(hrCreate)));
        return false;
    }
    bool ok = false;
    DWORD options = 0;
    if (SUCCEEDED(dialog->GetOptions(&options)))
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    dialog->SetTitle(L"选择保存位置");
    dialog->SetClientGuid(kFolderClientGuid);
    dialog->ClearClientData();

    if (!initialDir.empty())
    {
        DWORD attr = GetFileAttributesW(initialDir.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
        {
            IShellItem* folder = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(), nullptr, kIidShellItem,
                                                     reinterpret_cast<void**>(&folder))) && folder)
            {
                dialog->SetFolder(folder);
                folder->Release();
            }
        }
    }

    const HRESULT hr = dialog->Show(owner);
    if (SUCCEEDED(hr))
    {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dialog->GetResult(&result)) && result)
        {
            PWSTR path = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
            {
                out = path;
                CoTaskMemFree(path);
                ok = true;
            }
            result->Release();
        }
    }
    else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED))
    {
        log::WarnW(L"选择文件夹对话框返回失败，错误码 " +
                   std::to_wstring(static_cast<unsigned long>(hr)));
    }
    dialog->Release();
    return ok;
}

} // namespace

RecordSettingsPopover::~RecordSettingsPopover()
{
    Destroy();
}

int RecordSettingsPopover::S(int value) const
{
    return static_cast<int>(std::lround(static_cast<double>(value) * dpi_ / 96.0));
}

std::wstring RecordSettingsPopover::GetText(HWND hwnd) const
{
    if (!hwnd)
        return {};
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0)
        return {};
    std::wstring text(static_cast<size_t>(length), L'\0');
    GetWindowTextW(hwnd, text.data(), length + 1);
    return text;
}

bool RecordSettingsPopover::Create(HINSTANCE inst, HWND owner, const capture::Rect& anchorScreenRect,
                                   unsigned dpi, RecordOptions& options)
{
    Destroy();
    instance_ = inst;
    owner_ = owner;
    options_ = &options;
    dpi_ = dpi ? dpi : 96u;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &RecordSettingsPopover::WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPopoverClass;
    if (RegisterClassExW(&wc))
        classRegistered_ = true;
    else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
    {
        log::ErrorW(L"注册录制设置浮层窗口类失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }

    // 实心面板：不需要色键透明，故不设置 WS_EX_LAYERED
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kPopoverClass,
                            L"录制设置", WS_POPUP | WS_CLIPCHILDREN, anchorScreenRect.x,
                            anchorScreenRect.y, 10, 10, owner, nullptr, inst, this);
    if (!hwnd_)
    {
        log::ErrorW(L"创建录制设置浮层窗口失败，错误码 " + std::to_wstring(GetLastError()));
        Destroy();
        return false;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    CreateControls();
    if (!dir_ || !browse_ || !name_ || !regen_ || !quality_ || !audioCheck_ ||
        !audioSource_ || !pointerCheck_ || !error_)
    {
        log::ErrorW(L"录制设置浮层控件创建不完整，中止");
        Destroy();
        return false;
    }
    InitValues();
    LayoutControls();
    Reposition(anchorScreenRect, dpi_);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    ready_ = true;
    return true;
}

void RecordSettingsPopover::Destroy()
{
    ready_ = false;
    if (hwnd_)
    {
        HWND h = hwnd_;
        hwnd_ = nullptr;
        DestroyWindow(h);
    }
    DeleteResources();
    if (classRegistered_ && instance_)
    {
        UnregisterClassW(kPopoverClass, instance_);
        classRegistered_ = false;
    }
    options_ = nullptr;
    owner_ = nullptr;
    dirInvalid_ = false;
    nameInvalid_ = false;
    errorText_.clear();
}

void RecordSettingsPopover::DeleteResources()
{
    if (font_) { DeleteObject(font_); font_ = nullptr; }
    if (boldFont_) { DeleteObject(boldFont_); boldFont_ = nullptr; }
    if (smallFont_) { DeleteObject(smallFont_); smallFont_ = nullptr; }
    if (whiteBrush_) { DeleteObject(whiteBrush_); whiteBrush_ = nullptr; }
    if (errBrush_) { DeleteObject(errBrush_); errBrush_ = nullptr; }
}

void RecordSettingsPopover::CreateControls()
{
    auto makeFont = [&](int logicalPx, int weight) {
        return CreateFontW(-S(logicalPx), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    };
    font_ = makeFont(12, FW_NORMAL);
    boldFont_ = makeFont(13, FW_SEMIBOLD);
    smallFont_ = makeFont(11, FW_NORMAL);
    whiteBrush_ = CreateSolidBrush(RGB(255, 255, 255));
    errBrush_ = CreateSolidBrush(kErrBg);

    auto create = [&](const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle,
                      int id, HFONT font) -> HWND {
        HWND h = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                                 hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 instance_, nullptr);
        if (!h)
            log::ErrorW(std::wstring(L"创建浮层控件失败：") + cls + L"，错误码 " +
                        std::to_wstring(GetLastError()));
        else if (font)
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return h;
    };

    title_ = create(L"STATIC", L"录制设置", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, boldFont_);
    subtitle_ = create(L"STATIC", L"改动即时生效", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX | SS_RIGHT,
                       0, 0, smallFont_);

    labelDir_ = create(L"STATIC", L"保存位置", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, font_);
    dir_ = create(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, kIdDir, font_);
    browse_ = create(L"BUTTON", L"浏览...", WS_TABSTOP | BS_PUSHBUTTON, 0, kIdBrowse, font_);

    labelName_ = create(L"STATIC", L"文件名", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, font_);
    name_ = create(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, kIdName, font_);
    regen_ = create(L"BUTTON", L"⟳ 重新生成", WS_TABSTOP | BS_PUSHBUTTON, 0, kIdRegen, font_);

    error_ = create(L"STATIC", L"", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, kIdError, smallFont_);

    labelQuality_ = create(L"STATIC", L"画质档位", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, font_);
    quality_ = create(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, kIdQuality, font_);
    if (quality_)
    {
        const QualityPreset presets[] = {QualityPreset::MinFile, QualityPreset::Balanced, QualityPreset::Hd};
        for (QualityPreset p : presets)
            SendMessageW(quality_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(QualityInfoFor(p).comboText));
    }

    labelAudio_ = create(L"STATIC", L"声音", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, font_);
    audioCheck_ = create(L"BUTTON", L"录制声音", WS_TABSTOP | BS_AUTOCHECKBOX, 0, kIdAudioCheck, font_);
    audioState_ = create(L"STATIC", L"", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, smallFont_);

    labelAudioSource_ = create(L"STATIC", L"声音来源", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, font_);
    audioSource_ = create(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_DISABLED,
                          0, kIdAudioSource, font_);
    if (audioSource_)
    {
        const AudioMode modes[] = {AudioMode::System, AudioMode::Mic, AudioMode::Both};
        for (AudioMode m : modes)
            SendMessageW(audioSource_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(AudioModeInfoFor(m).comboText));
    }

    labelPointer_ = create(L"STATIC", L"指针高亮", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, font_);
    pointerCheck_ = create(L"BUTTON", L"开启指针高亮圈", WS_TABSTOP | BS_AUTOCHECKBOX, 0, kIdPointerCheck, font_);
    pointerState_ = create(L"STATIC",
                           L"开启后，录制画面中鼠标指针周围会显示常驻跟随的半透明高亮圈",
                           SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, 0, 0, smallFont_);

    // 编辑框焦点高亮：子类化后自绘非客户区边框（不改变控件创建样式 / 原有 WS_EX_CLIENTEDGE）
    if (dir_ && !SetWindowSubclass(dir_, &RecordSettingsPopover::EditSubclassProc, kEditSubclassId,
                                   reinterpret_cast<DWORD_PTR>(this)))
    {
        log::ErrorW(L"保存位置编辑框焦点高亮子类化失败，错误码 " + std::to_wstring(GetLastError()));
    }
    if (name_ && !SetWindowSubclass(name_, &RecordSettingsPopover::EditSubclassProc, kEditSubclassId,
                                    reinterpret_cast<DWORD_PTR>(this)))
    {
        log::ErrorW(L"文件名编辑框焦点高亮子类化失败，错误码 " + std::to_wstring(GetLastError()));
    }
}

void RecordSettingsPopover::InitValues()
{
    if (!options_)
        return;
    SetWindowTextW(dir_, options_->dir.c_str());
    SetWindowTextW(name_, options_->fileName.c_str());
    SendMessageW(quality_, CB_SETCURSEL, QualityIndexFor(options_->quality), 0);
    const bool audioOn = options_->audio != AudioMode::Off;
    SendMessageW(audioCheck_, BM_SETCHECK, audioOn ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(audioSource_, CB_SETCURSEL, AudioSourceComboIndex(options_->audio), 0);
    SendMessageW(pointerCheck_, BM_SETCHECK, options_->pointerHighlight ? BST_CHECKED : BST_UNCHECKED, 0);
    UpdateAudioUi();
    ApplyValidation();
}

void RecordSettingsPopover::RecreateFonts()
{
    auto makeFont = [&](int logicalPx, int weight) {
        return CreateFontW(-S(logicalPx), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    };
    if (font_) { DeleteObject(font_); font_ = nullptr; }
    if (boldFont_) { DeleteObject(boldFont_); boldFont_ = nullptr; }
    if (smallFont_) { DeleteObject(smallFont_); smallFont_ = nullptr; }
    font_ = makeFont(12, FW_NORMAL);
    boldFont_ = makeFont(13, FW_SEMIBOLD);
    smallFont_ = makeFont(11, FW_NORMAL);

    auto setFont = [](HWND h, HFONT f) {
        if (h && f)
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
    };
    setFont(title_, boldFont_);
    for (HWND h : {subtitle_, error_, audioState_, pointerState_})
        setFont(h, smallFont_);
    for (HWND h : {labelDir_, dir_, browse_, labelName_, name_, regen_, labelQuality_, quality_,
                   labelAudio_, audioCheck_, labelAudioSource_, audioSource_, labelPointer_,
                   pointerCheck_})
        setFont(h, font_);
}

void RecordSettingsPopover::LayoutControls()
{
    const int margin = S(14);
    const int labelW = S(64);
    const int gap = S(8);
    const int rowH = S(26);
    width_ = S(440);
    const int contentX = margin + labelW + gap;
    const int contentW = width_ - contentX - margin;

    int y = S(10);
    MoveWindow(title_, margin, y, S(120), S(22), TRUE);
    MoveWindow(subtitle_, width_ - margin - S(120), y, S(120), S(22), TRUE);
    y += S(24) + S(8);

    // 保存位置
    MoveWindow(labelDir_, margin, y, labelW, rowH, TRUE);
    const int browseW = S(68);
    MoveWindow(dir_, contentX, y, contentW - browseW - gap, rowH, TRUE);
    MoveWindow(browse_, contentX + contentW - browseW, y, browseW, rowH, TRUE);
    y += rowH + S(6);

    // 文件名
    MoveWindow(labelName_, margin, y, labelW, rowH, TRUE);
    const int regenW = S(94);
    MoveWindow(name_, contentX, y, contentW - regenW - gap, rowH, TRUE);
    MoveWindow(regen_, contentX + contentW - regenW, y, regenW, rowH, TRUE);
    y += rowH + S(6);

    // 内联错误提示（固定预留高度，避免出现时窗口跳动）
    MoveWindow(error_, contentX, y, contentW, S(18), TRUE);
    y += S(18) + S(4);

    // 画质档位
    MoveWindow(labelQuality_, margin, y, labelW, rowH, TRUE);
    MoveWindow(quality_, contentX, y, contentW, S(120), TRUE);
    y += rowH + S(6);

    // 声音开关
    MoveWindow(labelAudio_, margin, y, labelW, rowH, TRUE);
    MoveWindow(audioCheck_, contentX, y, S(92), rowH, TRUE);
    MoveWindow(audioState_, contentX + S(96), y, contentW - S(96), rowH, TRUE);
    y += rowH + S(6);

    // 声音来源
    MoveWindow(labelAudioSource_, margin, y, labelW, rowH, TRUE);
    MoveWindow(audioSource_, contentX, y, contentW, S(120), TRUE);
    y += rowH + S(6);

    // 指针高亮开关 + 说明
    MoveWindow(labelPointer_, margin, y, labelW, rowH, TRUE);
    MoveWindow(pointerCheck_, contentX, y, contentW, rowH, TRUE);
    y += rowH + S(4);
    MoveWindow(pointerState_, contentX, y, contentW, S(32), TRUE);
    y += S(32);

    height_ = y + margin;
    MoveWindow(hwnd_, 0, 0, width_, height_, FALSE);
}

void RecordSettingsPopover::Reposition(const capture::Rect& anchorScreenRect, unsigned dpi)
{
    if (!hwnd_)
        return;
    const unsigned newDpi = dpi ? dpi : 96u;
    if (ready_ && newDpi != dpi_)
    {
        // 跨显示器 DPI 变化：字体、控件坐标与窗口尺寸一起按新 DPI 重建，避免文字裁切 / 点击错位
        dpi_ = newDpi;
        RecreateFonts();
        LayoutControls();
    }
    else
    {
        dpi_ = newDpi;
    }
    const POINT center{anchorScreenRect.x + anchorScreenRect.w / 2,
                       anchorScreenRect.y + anchorScreenRect.h / 2};
    const RECT w = WorkAreaForPoint(center);
    const capture::Rect work{w.left, w.top, w.right - w.left, w.bottom - w.top};
    const capture::Rect pos = PlacePopoverNear(anchorScreenRect,
                                               capture::Size{width_, height_}, work, S(8));
    SetWindowPos(hwnd_, HWND_TOPMOST, pos.x, pos.y, width_, height_, SWP_NOACTIVATE);
}

void RecordSettingsPopover::MoveNear(const capture::Rect& anchorScreenRect, unsigned dpi)
{
    Reposition(anchorScreenRect, dpi);
}

void RecordSettingsPopover::UpdateAudioUi()
{
    if (!audioCheck_ || !audioSource_)
        return;
    const bool on = SendMessageW(audioCheck_, BM_GETCHECK, 0, 0) == BST_CHECKED;
    EnableWindow(audioSource_, on ? TRUE : FALSE);
    int src = static_cast<int>(SendMessageW(audioSource_, CB_GETCURSEL, 0, 0));
    if (src < 0)
        src = 0;
    if (audioState_)
    {
        const std::wstring stateText = on
            ? (L"已开启 · " + std::wstring(AudioModeInfoFor(AudioSourceFromComboIndex(src)).label))
            : L"不录制声音（默认关闭，不记忆）";
        SetWindowTextW(audioState_, stateText.c_str());
    }
}

void RecordSettingsPopover::ApplyValidation()
{
    if (!options_)
        return;
    const std::wstring dirErr = ValidateRecordDir(options_->dir);
    const std::wstring nameErr = ValidateRecordFileName(options_->fileName);
    const std::wstring targetErr = dirErr.empty() && nameErr.empty()
                                       ? ValidateRecordTarget(options_->dir, options_->fileName)
                                       : std::wstring{};
    dirInvalid_ = !dirErr.empty();
    nameInvalid_ = !nameErr.empty() || !targetErr.empty();
    errorText_ = !dirErr.empty() ? dirErr : (!nameErr.empty() ? nameErr : targetErr);
    if (error_)
    {
        SetWindowTextW(error_, errorText_.c_str());
        ShowWindow(error_, errorText_.empty() ? SW_HIDE : SW_SHOWNA);
    }
    if (dir_)
        InvalidateRect(dir_, nullptr, TRUE);
    if (name_)
        InvalidateRect(name_, nullptr, TRUE);
}

void RecordSettingsPopover::BrowseFolder()
{
    if (!options_)
        return;
    std::wstring initial = TrimText(GetText(dir_));
    if (!ValidateRecordDir(initial).empty())
        initial = options_->dir;
    std::wstring chosen;
    if (PickFolder(hwnd_, initial, chosen) && !chosen.empty())
    {
        SetWindowTextW(dir_, chosen.c_str());
        SetFocus(dir_);
    }
}

void RecordSettingsPopover::RegenerateFileName()
{
    if (!options_)
        return;
    const std::wstring newName = DefaultFileName();
    SetWindowTextW(name_, newName.c_str());
    SetFocus(name_);
}

void RecordSettingsPopover::FocusFirstError()
{
    if (!options_)
        return;
    const std::wstring dirErr = ValidateRecordDir(options_->dir);
    const std::wstring nameErr = ValidateRecordFileName(options_->fileName);
    const std::wstring targetErr = dirErr.empty() && nameErr.empty()
                                       ? ValidateRecordTarget(options_->dir, options_->fileName)
                                       : std::wstring{};
    HWND target = nullptr;
    if (!dirErr.empty())
        target = dir_;
    else if (!nameErr.empty() || !targetErr.empty())
        target = name_;
    if (!target)
        return;
    if (owner_)
        SetForegroundWindow(owner_);
    SetFocus(target);
    SendMessageW(target, EM_SETSEL, 0, -1);
    errorText_ = !dirErr.empty() ? dirErr : (!nameErr.empty() ? nameErr : targetErr);
    if (error_)
    {
        SetWindowTextW(error_, errorText_.c_str());
        ShowWindow(error_, SW_SHOWNA);
    }
    log::WarnW(L"录制设置浮层校验未通过：" + errorText_);
}

LRESULT CALLBACK RecordSettingsPopover::EditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                                        UINT_PTR subclassId, DWORD_PTR refData)
{
    auto* self = reinterpret_cast<RecordSettingsPopover*>(refData);
    if (msg == WM_NCPAINT)
    {
        const LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
        if (self && GetFocus() == hwnd)
        {
            HDC dc = GetWindowDC(hwnd);
            if (dc)
            {
                RECT rc{};
                GetWindowRect(hwnd, &rc);
                const int w = rc.right - rc.left;
                const int h = rc.bottom - rc.top;
                // 边框宽度：物理像素，96 DPI 下 2 像素，与 WS_EX_CLIENTEDGE 视觉宽度一致
                const int thick = (std::max)(1, self->S(2));
                HPEN pen = CreatePen(PS_SOLID, thick, kAccentColor);
                HGDIOBJ oldPen = SelectObject(dc, pen);
                HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Rectangle(dc, thick / 2, thick / 2, w - thick / 2, h - thick / 2);
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldPen);
                DeleteObject(pen);
                ReleaseDC(hwnd, dc);
            }
        }
        return result;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS)
    {
        const LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
        // 只重绘非客户区边框（RDW_FRAME 触发 WM_NCPAINT），不闪动文本内容
        RedrawWindow(hwnd, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
        return result;
    }
    if (msg == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, &RecordSettingsPopover::EditSubclassProc, subclassId);
    return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK RecordSettingsPopover::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* self = reinterpret_cast<RecordSettingsPopover*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && (self->hwnd_ == hwnd || self->hwnd_ == nullptr))
        return self->HandleMessage(hwnd, msg, wp, lp);
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT RecordSettingsPopover::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
    {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillRect(reinterpret_cast<HDC>(wp), &rc,
                 whiteBrush_ ? whiteBrush_ : static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        return 1;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, whiteBrush_ ? whiteBrush_ : static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(0xD6, 0xD9, 0xDE));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, rc.left, rc.top, rc.right, rc.bottom);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
        EndPaint(hwnd, &ps);
        return 0;
    }
    // 样式保持 WS_EX_NOACTIVATE（弹出时不抢焦点）；但点击浮层内部时允许激活，
    // 否则子 EDIT 控件无法获得键盘输入，用户也就无法修改保存位置 / 文件名。
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_COMMAND:
    {
        if (!ready_ || !options_)
            return 0;
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);
        if (id == kIdBrowse && code == BN_CLICKED)
        {
            BrowseFolder();
            return 0;
        }
        if (id == kIdRegen && code == BN_CLICKED)
        {
            RegenerateFileName();
            return 0;
        }
        if ((id == kIdDir || id == kIdName) && code == EN_CHANGE)
        {
            if (id == kIdDir)
                options_->dir = TrimDirSeparators(TrimText(GetText(dir_)));
            else
                options_->fileName = TrimText(GetText(name_));
            ApplyValidation();
            return 0;
        }
        if (id == kIdQuality && code == CBN_SELCHANGE)
        {
            const int sel = static_cast<int>(SendMessageW(quality_, CB_GETCURSEL, 0, 0));
            options_->quality = QualityPresetFromIndex(sel);
            return 0;
        }
        if (id == kIdAudioCheck && code == BN_CLICKED)
        {
            const bool on = SendMessageW(audioCheck_, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (!on)
            {
                options_->audio = AudioMode::Off;
            }
            else
            {
                int src = static_cast<int>(SendMessageW(audioSource_, CB_GETCURSEL, 0, 0));
                if (src < 0)
                    src = 0;
                options_->audio = AudioSourceFromComboIndex(src);
            }
            UpdateAudioUi();
            return 0;
        }
        if (id == kIdAudioSource && code == CBN_SELCHANGE)
        {
            const bool on = SendMessageW(audioCheck_, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (on)
            {
                int src = static_cast<int>(SendMessageW(audioSource_, CB_GETCURSEL, 0, 0));
                if (src < 0)
                    src = 0;
                options_->audio = AudioSourceFromComboIndex(src);
            }
            UpdateAudioUi();
            return 0;
        }
        if (id == kIdPointerCheck && code == BN_CLICKED)
        {
            options_->pointerHighlight = SendMessageW(pointerCheck_, BM_GETCHECK, 0, 0) == BST_CHECKED;
            return 0;
        }
        break;
    }
    case WM_CTLCOLOREDIT:
    {
        HDC dc = reinterpret_cast<HDC>(wp);
        HWND control = reinterpret_cast<HWND>(lp);
        SetBkMode(dc, OPAQUE);
        const bool invalid = (control == dir_ && dirInvalid_) || (control == name_ && nameInvalid_);
        if (invalid)
        {
            SetBkColor(dc, kErrBg);
            SetTextColor(dc, kErrText);
            return reinterpret_cast<LRESULT>(errBrush_);
        }
        SetBkColor(dc, RGB(255, 255, 255));
        SetTextColor(dc, kTextColor);
        return reinterpret_cast<LRESULT>(whiteBrush_);
    }
    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wp);
        HWND control = reinterpret_cast<HWND>(lp);
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, RGB(255, 255, 255));
        if (control == error_)
            SetTextColor(dc, kErrText);
        else if (control == title_ || control == audioCheck_ || control == pointerCheck_)
            SetTextColor(dc, kTextColor);
        else if (control == subtitle_ || control == audioState_ || control == pointerState_)
            SetTextColor(dc, control == pointerState_ ? kNoteColor : kDetailColor);
        else
            SetTextColor(dc, kLabelColor);
        return reinterpret_cast<LRESULT>(whiteBrush_);
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            // 浮层内按 ESC 仍遵守全局“ESC 取消待录制”，投递给 owner 由遮罩统一收尾
            if (owner_)
                PostMessageW(owner_, WM_KEYDOWN, VK_ESCAPE, 0);
            return 0;
        }
        break;
    case WM_CLOSE:
        return 0;
    case WM_NCDESTROY:
        break;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace snaplite::record
