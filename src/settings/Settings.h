#pragma once

#include <cstdint>
#include <string>

namespace snaplite::settings {

// 设置结构：键名沿用 v1 的 PascalCase，新增标注样式记忆
struct Settings
{
    std::wstring hotkey      = L"Control|Shift|O";
    std::wstring engine      = L"Tesseract";       // Tesseract | HttpApi
    std::wstring language    = L"chi_sim+eng";
    std::wstring apiUrl;
    std::wstring apiHeaderName;
    std::wstring apiHeaderValue;
    bool runAtStartup = false;

    // 区域录制（v1.0.3 新增）：缺键时保持默认值，兼容 v1.0.2 的 settings.json
    std::wstring recordHotkey = L"Control|Shift|R";
    int  recordFps             = 30;              // 15 / 24 / 30 / 60
    int  recordBitrateMbps     = 0;                // 0 = 自动估算，手动范围 1..50

    uint32_t annotateColor     = 0xE53935;         // RGB
    int      annotateThickness = 1;                // 0 细 / 1 中 / 2 粗
    int      annotateFontSize  = 1;                // 0 小 / 1 中 / 2 大
    std::wstring mosaicMode    = L"brush";         // brush | box
};

// 从 %AppData%\SnapLite\settings.json 读取；不存在或损坏时用默认值
Settings Load();

// 原子写入：先写 settings.json.tmp，再 MoveFileExW 替换
bool Save(const Settings& settings);

} // namespace snaplite::settings
