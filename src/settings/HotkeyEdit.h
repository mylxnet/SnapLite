#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>

#include "app/HotkeyDef.h"

namespace snaplite::settings {

// 占用检测注入点：真实实现用 RegisterHotKey 试注册；测试可传假实现。
class IHotkeyProbe
{
public:
    virtual ~IHotkeyProbe() = default;
    virtual bool IsAvailable(const app::HotkeyDef& def) = 0;
};

// 把一次键盘输入翻译成 HotkeyDef（纯函数，可单测）。
// 只按修饰键 → nullopt（继续等待）；主键不在 A–Z / 0–9 / F1–F12 → ok=false「不支持的按键」；
// 没有修饰键 → ok=false，错误文字与 ParseHotkey 一致。
struct KeyInput
{
    UINT vk = 0;              // 虚拟键码，来自 WM_KEYDOWN 的 wParam
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    bool win = false;
};

std::optional<app::ParseResult> HotkeyFromKey(const KeyInput& in);

// 「Ctrl + Shift + O」；Windows 显示为 Win；数字键显示 5 而不是 D5
std::wstring HotkeyDisplay(const app::HotkeyDef& d);

// 录入结果 + 占用检测结果（§8.5）：
// result.ok 且 available → {result.def, ""}；
// result.ok 但不可用 → {before, "该快捷键已被其他程序占用，请更换"}；
// !result.ok → {before, result.error}
struct HotkeyEditState
{
    app::HotkeyDef value;
    std::wstring error;
};

HotkeyEditState ApplyHotkeyInput(const app::HotkeyDef& before, const app::ParseResult& result,
                                 bool available);

// 快捷键录入控件：包装一个 EDIT 并子类化，负责显示提示、吞按键、实时占用检测。
// 生命周期由调用方管理：HotkeyEdit 析构时恢复 EDIT 的原窗口过程。
class HotkeyEdit
{
public:
    // edit 必须是已创建的 EDIT 控件；probe 可为 nullptr（不检测占用）；active 为当前正在使用的快捷键
    HotkeyEdit(HWND edit, IHotkeyProbe* probe, const app::HotkeyDef& active);
    ~HotkeyEdit();

    HotkeyEdit(const HotkeyEdit&) = delete;
    HotkeyEdit& operator=(const HotkeyEdit&) = delete;

    // 当前录入结果（无论是否有错误）
    const app::HotkeyDef& Value() const { return pending_; }

    // 最近一次错误（不支持按键 / 被占用）；空串表示没有错误
    const std::wstring& Error() const { return error_; }

    // 是否正在等待用户按下组合键
    bool IsRecording() const { return recording_; }

    // 当前生效的快捷键变化后调用：与它相同时不做占用检测，并刷新未录入时的显示
    void SetActiveHotkey(const app::HotkeyDef& active);

    // 内容或错误状态变化时回调（对话框用来刷新保存按钮）
    void SetOnChanged(std::function<void()> callback) { onChanged_ = std::move(callback); }

    // 焦点变化回调：true = 获得焦点，false = 失去焦点（对话框用来暂停 / 恢复全局热键）
    void SetOnFocusChanged(std::function<void(bool)> callback)
    {
        onFocusChanged_ = std::move(callback);
    }

private:
    void ApplyKey(const KeyInput& in);
    void RefreshText();
    void NotifyChanged();

    static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    HWND edit_ = nullptr;
    WNDPROC original_ = nullptr;
    IHotkeyProbe* probe_ = nullptr;
    app::HotkeyDef active_;
    app::HotkeyDef pending_;
    std::wstring error_;
    bool recording_ = false;
    bool attached_ = false;
    std::function<void()> onChanged_;
    std::function<void(bool)> onFocusChanged_;
};

} // namespace snaplite::settings
