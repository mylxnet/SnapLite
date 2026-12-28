#pragma once

#include <string>
#include <vector>

#include "settings/Settings.h"

namespace snaplite::settings {

// 设置里需要校验的字段（与界面上显示红字的位置一一对应）
enum class Field
{
    Hotkey,
    RecordHotkey,
    Language,
    ApiUrl,
};

struct FieldError
{
    Field field = Field::Hotkey;
    std::wstring message;   // 直接显示在字段下方的中文提示
};

// 纯函数：与 demo.html 的 validate() 一致（语言仅「自定义…」时校验，见接口 §8.1）。
// 返回全部错误（可能多于一个），顺序为 截图快捷键 → 录制快捷键 → 语言 → 接口地址。
// 录制快捷键额外校验：解析必须成功，且不得与截图快捷键相同（两个全局热键会注册冲突）。
std::vector<FieldError> ValidateSettings(const Settings& s);

// 纯函数：帧率是否属于允许的四档（15 / 24 / 30 / 60）
bool IsValidRecordFps(int fps);

} // namespace snaplite::settings
