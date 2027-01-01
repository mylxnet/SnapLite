#include "settings/SettingsDialog.h"

#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <memory>
#include <string>
#include <vector>

#include "app/DialogPolicy.h"
#include "app/HotkeyDef.h"
#include "app/HotkeyService.h"
#include "settings/LanguageOptions.h"
#include "settings/Validate.h"
#include "util/Logger.h"
#include "util/Strings.h"
#include "version.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace snaplite::settings {
namespace {

constexpr const wchar_t* kWindowClass = L"SnapLiteSettingsDialog";

// 控件 ID；保存 / 取消沿用 IDOK / IDCANCEL，让 IsDialogMessage 处理 Enter / ESC
constexpr int kIdHotkey = 1001;
// 任务说明要求录制快捷键控件 ID 为 1002，但 1002 已被既有识别方式下拉框（kIdEngine）占用；
// 同一对话框内控件 ID 必须唯一，故顺延取下一个未用 ID
constexpr int kIdRecordHotkey = 1009;
constexpr int kIdEngine = 1002;
constexpr int kIdLanguage = 1003;       // 自定义语言输入框（仅「自定义…」时显示）
constexpr int kIdApiUrl = 1004;
constexpr int kIdHeaderName = 1005;
constexpr int kIdHeaderValue = 1006;
constexpr int kIdAutoStart = 1007;
constexpr int kIdLanguageCombo = 1008;  // 识别语言下拉框

constexpr COLORREF kErrorColor = RGB(0xC6, 0x28, 0x28);      // #C62828
constexpr COLORREF kSignatureColor = RGB(0x8A, 0x91, 0x9C);  // #8A919C

HWND g_settingsWindow = nullptr;

// 系统实现：用与正式热键不同的 ID 试注册，成功后立即注销
class SystemHotkeyProbe : public IHotkeyProbe
{
public:
    bool IsAvailable(const app::HotkeyDef& def) override
    {
        // ID 0x5345 与 App 的正式热键 ID（1）不同，避免互相干扰
        app::HotkeyService service(nullptr, 0x5345);
        std::wstring error;
        if (!service.Register(def, &error))
            return false;
        service.Unregister();
        return true;
    }
};

UINT GetDpiForHwnd(HWND hwnd)
{
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (getDpiForWindow)
    {
        const UINT dpi = hwnd ? getDpiForWindow(hwnd) : 0;
        if (dpi != 0)
            return dpi;
    }

    using GetDpiForSystemFn = UINT(WINAPI*)();
    static const auto getDpiForSystem = reinterpret_cast<GetDpiForSystemFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem"));
    if (getDpiForSystem)
    {
        const UINT dpi = getDpiForSystem();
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
    static const auto adjustForDpi = reinterpret_cast<AdjustForDpiFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    if (adjustForDpi)
    {
        adjustForDpi(rect, style, FALSE, exStyle, dpi);
        return;
    }
    AdjustWindowRectEx(rect, style, FALSE, exStyle);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
}

std::wstring GetText(HWND hwnd)
{
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0)
        return {};
    std::wstring text(static_cast<size_t>(length), L'\0');
    GetWindowTextW(hwnd, text.data(), length + 1);
    return text;
}

std::wstring Trim(const std::wstring& text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::iswspace(text[begin]))
        ++begin;
    while (end > begin && std::iswspace(text[end - 1]))
        --end;
    return text.substr(begin, end - begin);
}

std::wstring SignatureText()
{
    return std::wstring(L"v") + strings::ToWide(SNAPLITE_VERSION) + L" by Mr lin";
}

struct DialogState
{
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    HWND owner = nullptr;

    Settings current;
    Settings draft;
    SettingsDialogResult result;

    HWND hotkey = nullptr;
    HWND engine = nullptr;
    HWND languageCombo = nullptr;   // 预设语言下拉框
    HWND language = nullptr;        // 自定义语言输入框（§8.1）
    HWND apiUrl = nullptr;
    HWND headerName = nullptr;
    HWND headerValue = nullptr;
    HWND autoStart = nullptr;
    HWND save = nullptr;
    HWND cancel = nullptr;
    HWND version = nullptr;
    HWND divider = nullptr;

    HWND labelHotkey = nullptr;
    HWND labelEngine = nullptr;
    HWND labelLanguage = nullptr;
    HWND labelApiUrl = nullptr;
    HWND labelHeaderName = nullptr;
    HWND labelHeaderValue = nullptr;
    HWND labelAutoStart = nullptr;

    HWND hotkeyError = nullptr;
    HWND recordHotkeyError = nullptr;
    HWND languageError = nullptr;
    HWND apiError = nullptr;

    HWND labelRecordHotkey = nullptr;
    HWND recordHotkey = nullptr;

    std::vector<HWND> controls;

    std::unique_ptr<IHotkeyProbe> defaultProbe;
    IHotkeyProbe* probe = nullptr;
    std::unique_ptr<HotkeyEdit> hotkeyEdit;
    std::unique_ptr<HotkeyEdit> recordHotkeyEdit;

    // 快捷键录入框焦点变化时通知 App 暂停 / 恢复全局热键（§8.3）
    std::function<void(bool paused)> onHotkeyPause;
    bool hotkeyPaused = false;
    bool recordHotkeyPaused = false;

    UINT dpi = 96;
    HFONT font = nullptr;
    bool ready = false;
    bool canSave = false;
    bool positioned = false;
};

DialogState* StateOf(HWND hwnd)
{
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

// 控件是否带有 WS_VISIBLE。首次布局发生在 ShowWindow 之前，
// 此时 IsWindowVisible 一律为 false，所以直接检查样式位。
bool IsShown(HWND control)
{
    return control && (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) != 0;
}

// 窗口所在显示器的工作区（物理像素）；读取失败时退回主屏尺寸
RECT WorkAreaForWindow(HWND hwnd)
{
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (monitor && GetMonitorInfoW(monitor, &info))
        return info.rcWork;

    RECT work{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0))
        return work;

    log::WarnW(L"读取显示器工作区失败，错误码 " +
               std::to_wstring(GetLastError()) + L"，按主屏尺寸处理");
    return RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
}

// 暂停 / 恢复全局热键；true / false 成对发送，重复状态不重复通知
void SetHotkeyPause(DialogState* st, bool paused)
{
    if (st->hotkeyPaused == paused)
        return;
    st->hotkeyPaused = paused;
    if (st->onHotkeyPause)
        st->onHotkeyPause(paused);
}

// 录制快捷键录入框的暂停 / 恢复：结构与 SetHotkeyPause 对称，状态独立保存；
// App 传入的统一回调内部已同时暂停 / 恢复截图与录制两个 HotkeyService
void SetRecordHotkeyPause(DialogState* st, bool paused)
{
    if (st->recordHotkeyPaused == paused)
        return;
    st->recordHotkeyPaused = paused;
    if (st->onHotkeyPause)
        st->onHotkeyPause(paused);
}

int Scale(const DialogState* st, int dip)
{
    return MulDiv(dip, static_cast<int>(st->dpi), 96);
}

HFONT CreateUiFont(UINT dpi, int pointSize, int weight)
{
    // 负值 = 字符高度；pointSize 单位 pt，按显示器 DPI 换算成物理像素
    return CreateFontW(-MulDiv(pointSize, static_cast<int>(dpi), 72), 0, 0, 0, weight,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
}

void ApplyFonts(DialogState* st)
{
    if (!st->font)
        return;
    for (HWND control : st->controls)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
}

void RecreateFonts(DialogState* st)
{
    if (st->font)
        DeleteObject(st->font);
    st->font = CreateUiFont(st->dpi, 9, FW_NORMAL);   // 9 pt 正文
    if (!st->font)
        log::ErrorW(L"创建设置窗口字体失败");
    ApplyFonts(st);
}

HWND CreateControl(DialogState* st, const wchar_t* className, const wchar_t* text,
                   DWORD style, DWORD exStyle, int id)
{
    HWND control = CreateWindowExW(exStyle, className, text, WS_CHILD | WS_VISIBLE | style,
                                   0, 0, 10, 10, st->hwnd,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   st->instance, nullptr);
    if (control)
        st->controls.push_back(control);
    else
        log::ErrorW(std::wstring(L"创建设置控件失败：") + className);
    return control;
}

void SyncDraft(DialogState* st)
{
    if (st->hotkeyEdit)
        st->draft.hotkey = st->hotkeyEdit->Value().Serialize();
    if (st->recordHotkeyEdit)
        st->draft.recordHotkey = st->recordHotkeyEdit->Value().Serialize();

    const LRESULT selection = SendMessageW(st->engine, CB_GETCURSEL, 0, 0);
    st->draft.engine = selection == 1 ? L"HttpApi" : L"Tesseract";

    // 语言：下拉框 0～3 取预设 code，4（自定义…）取输入框去掉首尾空白后的文字
    const LRESULT languageSelection = SendMessageW(st->languageCombo, CB_GETCURSEL, 0, 0);
    const int languageIndex = languageSelection == CB_ERR ? 4 : static_cast<int>(languageSelection);
    st->draft.language = LanguageCodeFor(languageIndex, GetText(st->language));

    // 以下三行在线识别时隐藏，但仍读取控件原值，保证保存时不会被清空（§8.2）
    st->draft.apiUrl = Trim(GetText(st->apiUrl));
    st->draft.apiHeaderName = GetText(st->headerName);
    st->draft.apiHeaderValue = GetText(st->headerValue);
    st->draft.runAtStartup =
        SendMessageW(st->autoStart, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void SetErrorText(HWND control, const std::wstring& text)
{
    SetWindowTextW(control, text.c_str());
    ShowWindow(control, text.empty() ? SW_HIDE : SW_SHOW);
}

bool SameHotkey(const std::wstring& a, const std::wstring& b)
{
    const app::ParseResult pa = app::ParseHotkey(a);
    const app::ParseResult pb = app::ParseHotkey(b);
    if (pa.ok && pb.ok)
        return pa.def.mods == pb.def.mods && pa.def.vk == pb.def.vk;
    return a == b;
}

bool IsDirty(const DialogState* st)
{
    const Settings& a = st->draft;
    const Settings& b = st->current;
    return !SameHotkey(a.hotkey, b.hotkey) ||
           !SameHotkey(a.recordHotkey, b.recordHotkey) ||
           a.engine != b.engine ||
           a.language != b.language ||
           a.apiUrl != b.apiUrl ||
           a.apiHeaderName != b.apiHeaderName ||
           a.apiHeaderValue != b.apiHeaderValue ||
           a.runAtStartup != b.runAtStartup;
}

// 布局：只摆放当前显示的行（隐藏行不占空间），再按内容高度调整窗口；
// positioned=false 时在 owner / 工作区内居中，之后保持左上角不动并钳制在工作区内。
void Layout(DialogState* st)
{
    if (!st->hwnd)
        return;

    const int margin = Scale(st, 20);          // 客户区边距，DIP
    const int labelWidth = Scale(st, 110);     // 标签列宽，DIP
    const int gap = Scale(st, 10);             // 标签与控件间距，DIP
    const int editHeight = Scale(st, 30);      // 编辑框 / 下拉框行高，DIP
    const int rowGap = Scale(st, 10);          // 行间距，DIP
    const int errorHeight = Scale(st, 18);     // 红字错误行高，DIP
    const int errorGap = Scale(st, 2);         // 控件与红字间距，DIP
    const int labelHeight = Scale(st, 18);     // 标签文字高度，DIP
    const int clientWidth = Scale(st, 440);    // 客户区宽度，DIP

    const int right = clientWidth - margin;
    const int controlX = margin + labelWidth + gap;
    const int controlWidth = right - controlX;

    int y = margin;
    const auto placeLabel = [&](HWND label, int rowHeight) {
        MoveWindow(label, margin, y + (rowHeight - labelHeight) / 2,
                   labelWidth, labelHeight, TRUE);
    };

    const auto placeRow = [&](HWND label, HWND control, int visibleHeight, bool isCombo,
                              HWND error) {
        if (IsShown(label))
            placeLabel(label, visibleHeight);
        if (IsShown(control))
        {
            // 下拉框窗口高度包含展开列表，不能压成一行高
            MoveWindow(control, controlX, y, controlWidth,
                       isCombo ? Scale(st, 200) : visibleHeight, TRUE);
        }
        y += visibleHeight;
        if (error && IsShown(error))
        {
            y += errorGap;
            MoveWindow(error, controlX, y, controlWidth, errorHeight, TRUE);
            y += errorHeight;
        }
        y += rowGap;
    };

    placeRow(st->labelHotkey, st->hotkey, editHeight, false, st->hotkeyError);
    placeRow(st->labelRecordHotkey, st->recordHotkey, editHeight, false, st->recordHotkeyError);
    placeRow(st->labelEngine, st->engine, editHeight, true, nullptr);
    placeRow(st->labelLanguage, st->languageCombo, editHeight, true, nullptr);

    // 自定义语言输入框没有标签，与上面下拉框左对齐；错误文字挂在它下方
    if (IsShown(st->language))
    {
        MoveWindow(st->language, controlX, y, controlWidth, editHeight, TRUE);
        y += editHeight;
        if (IsShown(st->languageError))
        {
            y += errorGap;
            MoveWindow(st->languageError, controlX, y, controlWidth, errorHeight, TRUE);
            y += errorHeight;
        }
        y += rowGap;
    }

    placeRow(st->labelApiUrl, st->apiUrl, editHeight, false, st->apiError);
    placeRow(st->labelHeaderName, st->headerName, editHeight, false, nullptr);
    placeRow(st->labelHeaderValue, st->headerValue, editHeight, false, nullptr);
    placeRow(st->labelAutoStart, st->autoStart, Scale(st, 22), false, nullptr);

    y += Scale(st, 2);
    MoveWindow(st->divider, margin, y, clientWidth - 2 * margin, 1, TRUE);
    y += Scale(st, 10);

    const int buttonWidth = Scale(st, 78);
    const int buttonHeight = Scale(st, 30);
    const int cancelX = right - buttonWidth;
    const int saveX = cancelX - Scale(st, 8) - buttonWidth;
    MoveWindow(st->version, margin, y + (buttonHeight - labelHeight) / 2,
               Scale(st, 180), labelHeight, TRUE);
    MoveWindow(st->save, saveX, y, buttonWidth, buttonHeight, TRUE);
    MoveWindow(st->cancel, cancelX, y, buttonWidth, buttonHeight, TRUE);
    y += buttonHeight + margin;

    // 按客户区大小加上边框 / 标题栏，得到窗口大小（物理像素）
    RECT rect{0, 0, clientWidth, y};
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(st->hwnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(st->hwnd, GWL_EXSTYLE));
    AdjustRectForDpi(&rect, style, exStyle, st->dpi);
    const int windowWidth = rect.right - rect.left;
    const int windowHeight = rect.bottom - rect.top;

    const RECT work = WorkAreaForWindow(st->hwnd);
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
        RECT anchor = work;
        if (st->owner && IsWindow(st->owner))
            GetWindowRect(st->owner, &anchor);
        x = anchor.left + (anchor.right - anchor.left - windowWidth) / 2;
        yPos = anchor.top + (anchor.bottom - anchor.top - windowHeight) / 2;
    }

    // 保持左上角不动，只在超出工作区时向内钳制
    if (x + windowWidth > work.right) x = work.right - windowWidth;
    if (x < work.left) x = work.left;
    if (yPos + windowHeight > work.bottom) yPos = work.bottom - windowHeight;
    if (yPos < work.top) yPos = work.top;

    if (!SetWindowPos(st->hwnd, nullptr, x, yPos, windowWidth, windowHeight,
                      SWP_NOZORDER | SWP_NOACTIVATE))
        log::ErrorW(L"设置窗口定位失败，错误码 " + std::to_wstring(GetLastError()));
    st->positioned = true;
}

// 读取控件 → 按识别方式显示 / 隐藏行 → 校验 → 显示红字 → 启用 / 置灰保存，最后重新布局。
void UpdateValidation(DialogState* st)
{
    if (!st->ready || !st->hotkeyEdit || !st->recordHotkeyEdit)
        return;

    SyncDraft(st);

    const bool http = st->draft.engine == L"HttpApi";
    const LRESULT languageSelection = SendMessageW(st->languageCombo, CB_GETCURSEL, 0, 0);
    const bool customLanguage = languageSelection == 4;   // 4 =「自定义…」

    // 本地识别：显示识别语言行；在线识别：隐藏语言行、显示接口三行。
    // 按要求用隐藏（SW_HIDE）而不是禁用；隐藏控件仍保留原值（SyncDraft 照常读取）。
    ShowWindow(st->labelLanguage, http ? SW_HIDE : SW_SHOW);
    ShowWindow(st->languageCombo, http ? SW_HIDE : SW_SHOW);
    ShowWindow(st->language, (!http && customLanguage) ? SW_SHOW : SW_HIDE);

    ShowWindow(st->labelApiUrl, http ? SW_SHOW : SW_HIDE);
    ShowWindow(st->apiUrl, http ? SW_SHOW : SW_HIDE);
    ShowWindow(st->labelHeaderName, http ? SW_SHOW : SW_HIDE);
    ShowWindow(st->headerName, http ? SW_SHOW : SW_HIDE);
    ShowWindow(st->labelHeaderValue, http ? SW_SHOW : SW_HIDE);
    ShowWindow(st->headerValue, http ? SW_SHOW : SW_HIDE);

    std::wstring hotkeyError = st->hotkeyEdit->Error();
    std::wstring recordHotkeyError = st->recordHotkeyEdit->Error();
    bool recordHotkeyBlocking = false;
    std::wstring languageError;
    std::wstring apiError;

    for (const FieldError& error : ValidateSettings(st->draft))
    {
        switch (error.field)
        {
        case Field::Hotkey:
            if (hotkeyError.empty())
                hotkeyError = error.message;
            break;
        case Field::RecordHotkey:
            // 包括「与截图快捷键相同」冲突：显示红字并阻止保存
            recordHotkeyBlocking = true;
            if (recordHotkeyError.empty())
                recordHotkeyError = error.message;
            break;
        case Field::Language:
            languageError = error.message;
            break;
        case Field::ApiUrl:
            apiError = error.message;
            break;
        }
    }

    SetErrorText(st->hotkeyError, hotkeyError);
    SetErrorText(st->recordHotkeyError, recordHotkeyError);
    SetErrorText(st->languageError, languageError);
    SetErrorText(st->apiError, apiError);

    // 快捷键录入失败只显示红字（3 秒后消失），不阻止保存：框里始终是有效值（§8.5）；
    // 录制快捷键来自 ValidateSettings 的错误（含与截图快捷键冲突）则阻止保存
    st->canSave = languageError.empty() && apiError.empty() && !recordHotkeyBlocking;
    EnableWindow(st->save, st->canSave ? TRUE : FALSE);

    Layout(st);
}

void SaveIfPossible(DialogState* st)
{
    // 正在等待组合键时不要把 Enter 当作保存
    if ((st->hotkeyEdit && st->hotkeyEdit->IsRecording()) ||
        (st->recordHotkeyEdit && st->recordHotkeyEdit->IsRecording()))
        return;

    SyncDraft(st);
    UpdateValidation(st);
    if (!st->canSave)
        return;

    if (!IsDirty(st))
    {
        // 全部未改 = 与取消相同，但关闭窗口
        st->result.saved = false;
        DestroyWindow(st->hwnd);
        return;
    }

    st->result.saved = true;
    st->result.value = st->draft;
    DestroyWindow(st->hwnd);
}

void CreateControls(DialogState* st)
{
    st->labelHotkey = CreateControl(st, L"STATIC", L"快捷键", SS_LEFT, 0, 0);
    st->hotkey = CreateControl(st, L"EDIT", L"", WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL,
                               WS_EX_CLIENTEDGE, kIdHotkey);
    st->hotkeyError = CreateControl(st, L"STATIC", L"", SS_LEFT, 0, 0);

    st->labelRecordHotkey = CreateControl(st, L"STATIC", L"录制快捷键", SS_LEFT, 0, 0);
    st->recordHotkey = CreateControl(st, L"EDIT", L"",
                                     WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL,
                                     WS_EX_CLIENTEDGE, kIdRecordHotkey);
    st->recordHotkeyError = CreateControl(st, L"STATIC", L"", SS_LEFT, 0, 0);

    st->labelEngine = CreateControl(st, L"STATIC", L"识别方式", SS_LEFT, 0, 0);
    st->engine = CreateControl(st, L"COMBOBOX", L"",
                               WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 0, kIdEngine);
    if (st->engine)
    {
        // 保存值不变（Tesseract / HttpApi），仅显示文字改为「本地 / 在线」（§8.2）
        SendMessageW(st->engine, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"本地识别（离线）"));
        SendMessageW(st->engine, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"在线识别（自建接口）"));
    }

    st->labelLanguage = CreateControl(st, L"STATIC", L"识别语言", SS_LEFT, 0, 0);
    st->languageCombo = CreateControl(st, L"COMBOBOX", L"",
                                      WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 0,
                                      kIdLanguageCombo);
    if (st->languageCombo)
    {
        for (const LanguageOption& option : LanguageOptions())
            SendMessageW(st->languageCombo, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(option.label));
    }
    st->language = CreateControl(st, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                                 WS_EX_CLIENTEDGE, kIdLanguage);
    st->languageError = CreateControl(st, L"STATIC", L"", SS_LEFT, 0, 0);

    st->labelApiUrl = CreateControl(st, L"STATIC", L"接口地址", SS_LEFT, 0, 0);
    st->apiUrl = CreateControl(st, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                               WS_EX_CLIENTEDGE, kIdApiUrl);
    st->apiError = CreateControl(st, L"STATIC", L"", SS_LEFT, 0, 0);

    st->labelHeaderName = CreateControl(st, L"STATIC", L"鉴权头名称", SS_LEFT, 0, 0);
    st->headerName = CreateControl(st, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                                   WS_EX_CLIENTEDGE, kIdHeaderName);

    st->labelHeaderValue = CreateControl(st, L"STATIC", L"鉴权头值", SS_LEFT, 0, 0);
    st->headerValue = CreateControl(st, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
                                    WS_EX_CLIENTEDGE, kIdHeaderValue);

    st->labelAutoStart = CreateControl(st, L"STATIC", L"开机自启", SS_LEFT, 0, 0);
    st->autoStart = CreateControl(st, L"BUTTON", L"开机后自动运行",
                                  WS_TABSTOP | BS_AUTOCHECKBOX, 0, kIdAutoStart);

    st->divider = CreateControl(st, L"STATIC", L"", SS_ETCHEDHORZ, 0, 0);
    st->version = CreateControl(st, L"STATIC", SignatureText().c_str(), SS_LEFT, 0, 0);

    st->save = CreateControl(st, L"BUTTON", L"保存", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK);
    st->cancel = CreateControl(st, L"BUTTON", L"取消", WS_TABSTOP | BS_PUSHBUTTON, 0, IDCANCEL);

    // 提示文字用 EDIT 的 cue banner（系统实现失败时保持空白，不影响功能）
    if (!SendMessageW(st->apiUrl, EM_SETCUEBANNER, TRUE,
                      reinterpret_cast<LPARAM>(L"https://")))
        log::WarnW(L"接口地址输入框提示文字设置失败");
    if (!SendMessageW(st->language, EM_SETCUEBANNER, TRUE,
                      reinterpret_cast<LPARAM>(L"例如 jpn+eng")))
        log::WarnW(L"自定义语言输入框提示文字设置失败");

    RecreateFonts(st);

    // 初始值（来自 current）
    SetWindowTextW(st->hotkey, L"");
    const int languageIndex = LanguageIndexFor(st->current.language);
    SendMessageW(st->languageCombo, CB_SETCURSEL, languageIndex, 0);
    // 选中预设项时自定义输入框留空；「自定义…」时显示当前保存的代码
    SetWindowTextW(st->language, languageIndex == 4 ? st->current.language.c_str() : L"");
    SetWindowTextW(st->apiUrl, st->current.apiUrl.c_str());
    SetWindowTextW(st->headerName, st->current.apiHeaderName.c_str());
    SetWindowTextW(st->headerValue, st->current.apiHeaderValue.c_str());
    SendMessageW(st->engine, CB_SETCURSEL, st->current.engine == L"HttpApi" ? 1 : 0, 0);
    SendMessageW(st->autoStart, BM_SETCHECK,
                 st->current.runAtStartup ? BST_CHECKED : BST_UNCHECKED, 0);

    // 当前快捷键用于录入控件初值与「与正在使用相同则不检测」
    app::ParseResult parsed = app::ParseHotkey(st->current.hotkey);
    if (!parsed.ok)
        parsed = app::ParseHotkey(L"Control|Shift|O");

    if (!st->probe)
    {
        st->defaultProbe = std::make_unique<SystemHotkeyProbe>();
        st->probe = st->defaultProbe.get();
    }
    st->hotkeyEdit = std::make_unique<HotkeyEdit>(st->hotkey, st->probe, parsed.def);
    st->hotkeyEdit->SetOnChanged([st]() { UpdateValidation(st); });
    // 录入框获得 / 失去焦点时成对通知 App 暂停 / 恢复全局热键（§8.3）
    st->hotkeyEdit->SetOnFocusChanged([st](bool focused) { SetHotkeyPause(st, focused); });

    // 录制快捷键：初值无效时退回默认组合键，保证录入框内始终是有效值
    app::ParseResult recordParsed = app::ParseHotkey(st->current.recordHotkey);
    if (!recordParsed.ok)
        recordParsed = app::ParseHotkey(L"Control|Shift|R");
    st->recordHotkeyEdit = std::make_unique<HotkeyEdit>(st->recordHotkey, st->probe,
                                                        recordParsed.def);
    st->recordHotkeyEdit->SetOnChanged([st]() { UpdateValidation(st); });
    st->recordHotkeyEdit->SetOnFocusChanged(
        [st](bool focused) { SetRecordHotkeyPause(st, focused); });
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DialogState* st = StateOf(hwnd);

    switch (msg)
    {
    case WM_CREATE:
    {
        st = reinterpret_cast<DialogState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        st->hwnd = hwnd;
        st->dpi = GetDpiForHwnd(st->owner ? st->owner : hwnd);

        const HICON icon = LoadIconW(st->instance, MAKEINTRESOURCEW(1));
        if (icon)
        {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        }

        CreateControls(st);
        if (!st->hotkey || !st->recordHotkey || !st->engine || !st->languageCombo || !st->language ||
            !st->apiUrl || !st->headerName || !st->headerValue || !st->autoStart ||
            !st->save || !st->cancel || !st->version || !st->divider ||
            !st->hotkeyError || !st->recordHotkeyError || !st->languageError || !st->apiError)
        {
            log::ErrorW(L"设置控件创建不完整，中止窗口创建");
            return -1;
        }
        st->ready = true;
        UpdateValidation(st);
        SetFocus(st->engine);
        return 0;
    }

    case WM_COMMAND:
    {
        if (!st)
            break;
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);

        if (id == IDOK)
        {
            SaveIfPossible(st);
            return 0;
        }
        if (id == IDCANCEL)
        {
            DestroyWindow(hwnd);
            return 0;
        }

        if (id == kIdEngine && code == CBN_SELCHANGE)
        {
            UpdateValidation(st);
            return 0;
        }
        if (id == kIdLanguageCombo && code == CBN_SELCHANGE)
        {
            // 选择预设 / 自定义后显示或隐藏自定义输入框，并重新校验与布局
            UpdateValidation(st);
            return 0;
        }
        if (id == kIdAutoStart && code == BN_CLICKED)
        {
            UpdateValidation(st);
            return 0;
        }
        if ((id == kIdHotkey && code == EN_CHANGE) ||
            (id == kIdRecordHotkey && code == EN_CHANGE) ||
            (id == kIdLanguage && code == EN_CHANGE) ||
            (id == kIdApiUrl && code == EN_CHANGE))
        {
            UpdateValidation(st);
            return 0;
        }
        break;
    }

    case WM_CTLCOLORSTATIC:
    {
        if (!st)
            break;
        HDC dc = reinterpret_cast<HDC>(wp);
        HWND control = reinterpret_cast<HWND>(lp);
        SetBkMode(dc, TRANSPARENT);

        if (control == st->hotkeyError || control == st->recordHotkeyError ||
            control == st->languageError || control == st->apiError)
            SetTextColor(dc, kErrorColor);
        else if (control == st->version)
            SetTextColor(dc, kSignatureColor);
        else
            SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }

    case WM_DPICHANGED:
    {
        if (!st)
            break;
        st->dpi = LOWORD(wp);   // 低 16 位 = 新 DPI（X 与 Y 相同）
        RecreateFonts(st);
        Layout(st);
        // 系统建议窗口矩形，用它校正顶部位置
        const RECT* suggested = reinterpret_cast<const RECT*>(lp);
        RECT current{};
        GetWindowRect(hwnd, &current);
        if (!SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                          current.right - current.left, current.bottom - current.top,
                          SWP_NOZORDER | SWP_NOACTIVATE))
            log::ErrorW(L"DPI 变化后调整设置窗口位置失败，错误码 " +
                        std::to_wstring(GetLastError()));
        st->positioned = true;
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_NCDESTROY:
        if (st)
        {
            // 关闭（保存 / 取消 / ×）时若仍处于暂停状态，必须先恢复全局热键
            SetHotkeyPause(st, false);
            SetRecordHotkeyPause(st, false);
            // 先解除 EDIT 子类化，再释放字体，避免消息循环退出后访问已销毁窗口
            st->hotkeyEdit.reset();
            st->recordHotkeyEdit.reset();
            if (st->font)
            {
                DeleteObject(st->font);
                st->font = nullptr;
            }
            st->hwnd = nullptr;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        }
        if (g_settingsWindow == hwnd)
            g_settingsWindow = nullptr;
        app::UnregisterDialog(hwnd);
        break;

    default:
        break;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

SettingsDialogResult ShowSettingsDialog(HINSTANCE inst, HWND owner, const Settings& current,
                                        IHotkeyProbe* hotkeyProbe,
                                        std::function<void(bool paused)> onHotkeyPause)
{
    if (g_settingsWindow && IsWindow(g_settingsWindow))
    {
        SetForegroundWindow(g_settingsWindow);
        return {false, current};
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
        log::ErrorW(L"注册设置窗口类失败");
        MessageBoxW(nullptr, L"打开设置失败：无法注册窗口类，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        return {false, current};
    }

    auto state = std::make_unique<DialogState>();
    state->instance = inst;
    state->owner = owner;
    state->current = current;
    state->draft = current;
    state->probe = hotkeyProbe;
    state->onHotkeyPause = std::move(onHotkeyPause);
    state->result.value = current;

    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, kWindowClass, L"设置",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                                0, 0, 400, 500, owner, nullptr, inst, state.get());
    if (!hwnd)
    {
        log::ErrorW(L"创建设置窗口失败");
        MessageBoxW(nullptr, L"打开设置失败：窗口创建失败，详见日志。",
                    L"SnapLite", MB_OK | MB_ICONERROR);
        return {false, current};
    }

    g_settingsWindow = hwnd;
    app::RegisterDialog(app::DialogKind::Settings, hwnd);

    if (owner)
        EnableWindow(owner, FALSE);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (IsWindow(hwnd))
    {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result == 0)
        {
            // 模态期间收到退出请求：转交给外层消息循环，避免 WM_QUIT 被吞掉
            PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (result == -1)
        {
            log::ErrorW(L"设置窗口消息循环失败，错误码 " +
                        std::to_wstring(GetLastError()));
            break;
        }
        if (!IsDialogMessageW(hwnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (owner && IsWindow(owner))
    {
        EnableWindow(owner, TRUE);
        SetActiveWindow(owner);
    }

    return state->result;
}

} // namespace snaplite::settings
