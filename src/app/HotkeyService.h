#pragma once

#include <windows.h>

#include <string>

#include "app/HotkeyDef.h"

namespace snaplite::app {

// 全局热键注册 / 注销。注册失败时通过 error 返回原因。
class HotkeyService
{
public:
    HotkeyService() = default;
    HotkeyService(HWND hwnd, int id);
    ~HotkeyService();

    HotkeyService(const HotkeyService&) = delete;
    HotkeyService& operator=(const HotkeyService&) = delete;

    void SetTarget(HWND hwnd, int id)
    {
        hwnd_ = hwnd;
        id_ = id;
    }

    bool Register(const HotkeyDef& def, std::wstring* error);
    void Unregister();
    bool Registered() const { return registered_; }

private:
    HWND hwnd_ = nullptr;
    int id_ = 0;
    bool registered_ = false;
};

} // namespace snaplite::app
