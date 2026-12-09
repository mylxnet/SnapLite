#include "settings/HotkeyEdit.h"

#include <string>

#include "util/Logger.h"

namespace snaplite::settings {
namespace {

// 快捷键录入失败时红字显示的计时器（挂在 EDIT 控件上）
constexpr UINT_PTR kErrorTimerId = 0x5345;
constexpr UINT kErrorTimeoutMs = 3000;   // 3 秒后自动消失（§8.5）

bool IsModifierKey(UINT vk)
{
    switch (vk)
    {
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
        return true;
    default:
        return false;
    }
}

// A–Z / 0–9 / F1–F12（虚拟键码，不含小键盘）
bool IsSupportedKey(UINT vk)
{
    if (vk >= 'A' && vk <= 'Z')
        return true;
    if (vk >= '0' && vk <= '9')
        return true;
    if (vk >= VK_F1 && vk <= VK_F12)
        return true;
    return false;
}

std::wstring DisplayKeyName(const app::HotkeyDef& d)
{
    const std::wstring name = d.keyName.empty() ? app::KeyNameFromVk(d.vk) : d.keyName;
    // KeyNameFromVk 把数字写成 D5，界面上显示 5
    if (name.size() == 2 && name[0] == L'D' && name[1] >= L'0' && name[1] <= L'9')
        return std::wstring(1, name[1]);
    return name;
}

} // namespace

std::optional<app::ParseResult> HotkeyFromKey(const KeyInput& in)
{
    // 只有修饰键、还没有按下主键：继续等待
    if (in.vk == 0 || IsModifierKey(in.vk))
        return std::nullopt;

    if (!IsSupportedKey(in.vk))
    {
        app::ParseResult result;
        result.ok = false;
        result.error = L"不支持的按键";
        return result;
    }

    app::HotkeyDef def;
    if (in.ctrl)  def.mods |= app::kModControl;
    if (in.shift) def.mods |= app::kModShift;
    if (in.alt)   def.mods |= app::kModAlt;
    if (in.win)   def.mods |= app::kModWindows;
    def.vk = static_cast<int>(in.vk);
    def.keyName = app::KeyNameFromVk(def.vk);

    // 没有修饰键时复用 ParseHotkey 的校验和错误文字
    if (def.mods == 0)
        return app::ParseHotkey(def.Serialize());

    app::ParseResult result;
    result.ok = true;
    result.def = def;
    return result;
}

std::wstring HotkeyDisplay(const app::HotkeyDef& d)
{
    std::wstring out;
    auto add = [&out](const wchar_t* text) {
        if (!out.empty())
            out += L" + ";
        out += text;
    };

    if (d.mods & app::kModControl) add(L"Ctrl");
    if (d.mods & app::kModShift)   add(L"Shift");
    if (d.mods & app::kModAlt)     add(L"Alt");
    if (d.mods & app::kModWindows) add(L"Win");

    const std::wstring key = DisplayKeyName(d);
    if (!key.empty())
        add(key.c_str());
    return out;
}

HotkeyEditState ApplyHotkeyInput(const app::HotkeyDef& before, const app::ParseResult& result,
                                 bool available)
{
    if (!result.ok)
        return {before, result.error};
    if (!available)
        return {before, L"该快捷键已被其他程序占用，请更换"};
    return {result.def, L""};
}

HotkeyEdit::HotkeyEdit(HWND edit, IHotkeyProbe* probe, const app::HotkeyDef& active)
    : edit_(edit),
      probe_(probe),
      active_(active),
      pending_(active)
{
    if (!edit_)
    {
        log::ErrorW(L"快捷键录入控件未创建，无法子类化");
        return;
    }

    SetWindowLongPtrW(edit_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    original_ = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(edit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HotkeyEdit::SubclassProc)));
    attached_ = original_ != nullptr;
    if (!attached_)
        log::ErrorW(L"子类化快捷键输入框失败，错误码 " + std::to_wstring(GetLastError()));
    RefreshText();
}

HotkeyEdit::~HotkeyEdit()
{
    if (edit_)
        KillTimer(edit_, kErrorTimerId);
    if (attached_)
    {
        SetWindowLongPtrW(edit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original_));
        original_ = nullptr;
        attached_ = false;
    }
    if (edit_)
        SetWindowLongPtrW(edit_, GWLP_USERDATA, 0);
}

void HotkeyEdit::SetActiveHotkey(const app::HotkeyDef& active)
{
    active_ = active;
    if (!recording_)
        RefreshText();
}

void HotkeyEdit::ApplyKey(const KeyInput& in)
{
    const std::optional<app::ParseResult> parsed = HotkeyFromKey(in);
    if (!parsed.has_value())
        return;   // 只按了修饰键

    // 与当前正在使用的快捷键相同：视为可用，不试注册（§8.3 暂停期间同样适用）
    const bool sameAsActive = parsed->ok && parsed->def.mods == active_.mods &&
                              parsed->def.vk == active_.vk;
    // 与录入前的值相同同样视为可用，避免把已接受的值再判成被占用（§8.5）
    const bool sameAsBefore = parsed->ok && parsed->def.mods == pending_.mods &&
                              parsed->def.vk == pending_.vk;
    const bool available = sameAsBefore || sameAsActive || !probe_ ||
                           (parsed->ok && probe_->IsAvailable(parsed->def));

    // 失败时保留录入前的值（§8.5）：框里始终是有效值，不会把无效值留在框内
    const HotkeyEditState state = ApplyHotkeyInput(pending_, *parsed, available);
    pending_ = state.value;
    error_ = state.error;

    if (edit_)
    {
        if (!error_.empty())
        {
            // 红字 3 秒后自动消失；重新失败时重置计时
            if (!SetTimer(edit_, kErrorTimerId, kErrorTimeoutMs, nullptr))
                log::WarnW(L"快捷键错误提示计时器设置失败，错误码 " +
                           std::to_wstring(GetLastError()));
        }
        else
        {
            KillTimer(edit_, kErrorTimerId);
        }
    }

    recording_ = false;
    RefreshText();
    NotifyChanged();
}

void HotkeyEdit::RefreshText()
{
    if (!edit_)
        return;
    const std::wstring text = recording_ ? L"请按下组合键…" : HotkeyDisplay(pending_);
    SetWindowTextW(edit_, text.c_str());
}

void HotkeyEdit::NotifyChanged()
{
    if (onChanged_)
        onChanged_();
}

LRESULT CALLBACK HotkeyEdit::SubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* self = reinterpret_cast<HotkeyEdit*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->original_)
        return self->Handle(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT HotkeyEdit::Handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const auto callOriginal = [&]() {
        return CallWindowProcW(original_, hwnd, msg, wp, lp);
    };

    switch (msg)
    {
    case WM_SETFOCUS:
    case WM_LBUTTONDOWN:
        if (!recording_)
        {
            recording_ = true;
            RefreshText();
        }
        if (msg == WM_LBUTTONDOWN)
            SetFocus(hwnd);
        else if (onFocusChanged_)
            onFocusChanged_(true);   // 录入期间暂停全局热键（§8.3）
        break;

    case WM_KILLFOCUS:
        if (recording_)
        {
            recording_ = false;
            // 录入失败时 pending_ 已是录入前的值，这里只需恢复显示；红字由 3 秒计时器清除
            RefreshText();
            NotifyChanged();
        }
        if (onFocusChanged_)
            onFocusChanged_(false);   // 与获得焦点成对恢复全局热键
        break;

    case WM_TIMER:
        if (wp == kErrorTimerId)
        {
            KillTimer(hwnd, kErrorTimerId);
            if (!error_.empty())
            {
                error_.clear();
                NotifyChanged();
            }
            return 0;
        }
        break;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    {
        // Tab 交给对话框做焦点切换；其余按键在录入状态一律吞掉
        if (wp == VK_TAB)
            break;
        if (!recording_)
            return 0;

        KeyInput in;
        in.vk = static_cast<UINT>(wp);
        in.ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        in.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        in.alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        in.win = ((GetKeyState(VK_LWIN) & 0x8000) != 0) ||
                 ((GetKeyState(VK_RWIN) & 0x8000) != 0);
        ApplyKey(in);
        return 0;
    }

    // 录入时不要产生字符 / 粘贴 / 删除
    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_PASTE:
    case WM_CUT:
    case WM_CLEAR:
        return 0;

    default:
        break;
    }

    return callOriginal();
}

} // namespace snaplite::settings
