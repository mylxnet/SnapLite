#pragma once

#include <cstdint>
#include <string>

namespace snaplite::app {

// 修饰键位标志，顺序与 v1 的 "Control|Shift|O" 序列化顺序一致
enum HotkeyModifier : uint8_t
{
    kModControl = 1,
    kModShift   = 2,
    kModAlt     = 4,
    kModWindows = 8,
};

// 快捷键定义：修饰键组合 + 虚拟键码 + 规范键名
struct HotkeyDef
{
    uint8_t mods = 0;
    int vk = 0;
    std::wstring keyName;

    bool Valid() const { return mods != 0 && vk != 0; }

    // 输出 v1 兼容格式，例如 Control|Shift|O、Alt|F1、Control|Windows|D5
    std::wstring Serialize() const;
};

struct ParseResult
{
    bool ok = false;
    HotkeyDef def;
    std::wstring error;
};

// 解析 / 序列化 "Control|Shift|O" 格式（键名用 WPF Key 名）
ParseResult ParseHotkey(const std::wstring& text);

// 键名到虚拟键码；无法识别时返回 0
int VkFromKeyName(const std::wstring& name);
std::wstring KeyNameFromVk(int vk);

} // namespace snaplite::app
