#include "app/HotkeyService.h"

#include "util/Logger.h"

namespace snaplite::app {
namespace {

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

#ifndef ERROR_HOTKEY_ALREADY_REGISTERED
#define ERROR_HOTKEY_ALREADY_REGISTERED 1409L
#endif

const wchar_t* ErrorText(DWORD code)
{
    switch (code)
    {
    case ERROR_HOTKEY_ALREADY_REGISTERED:
        return L"该快捷键已被其他程序占用";
    case ERROR_INVALID_PARAMETER:
        return L"快捷键参数无效";
    default:
        return L"系统拒绝注册快捷键";
    }
}

} // namespace

HotkeyService::HotkeyService(HWND hwnd, int id) : hwnd_(hwnd), id_(id) {}

HotkeyService::~HotkeyService()
{
    Unregister();
}

bool HotkeyService::Register(const HotkeyDef& def, std::wstring* error)
{
    Unregister();

    if (!def.Valid())
    {
        if (error)
            *error = L"快捷键无效（缺少修饰键或按键）";
        return false;
    }

    UINT flags = MOD_NOREPEAT;
    if (def.mods & kModControl) flags |= MOD_CONTROL;
    if (def.mods & kModShift)   flags |= MOD_SHIFT;
    if (def.mods & kModAlt)     flags |= MOD_ALT;
    if (def.mods & kModWindows) flags |= MOD_WIN;

    if (!RegisterHotKey(hwnd_, id_, flags, static_cast<UINT>(def.vk)))
    {
        const DWORD code = GetLastError();
        if (error)
            *error = std::wstring(ErrorText(code)) + L"（错误码 " +
                     std::to_wstring(code) + L"）";
        log::WarnW(L"热键注册失败：" + def.Serialize() + L"，" +
                   (error ? *error : std::wstring{}));
        return false;
    }

    registered_ = true;
    log::InfoW(L"热键注册成功：" + def.Serialize());
    return true;
}

void HotkeyService::Unregister()
{
    if (!registered_)
        return;
    UnregisterHotKey(hwnd_, id_);
    registered_ = false;
}

} // namespace snaplite::app
