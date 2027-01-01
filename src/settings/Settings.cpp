#include "settings/Settings.h"

#include <windows.h>

#include <nlohmann/json.hpp>

#include "app/HotkeyDef.h"
#include "util/Logger.h"
#include "util/Paths.h"
#include "util/Strings.h"

using nlohmann::json;

namespace snaplite::settings {
namespace {

constexpr const char* kHotkey = "Hotkey";
constexpr const char* kEngine = "Engine";
constexpr const char* kLanguage = "Language";
constexpr const char* kApiUrl = "ApiUrl";
constexpr const char* kApiHeaderName = "ApiHeaderName";
constexpr const char* kApiHeaderValue = "ApiHeaderValue";
constexpr const char* kRunAtStartup = "RunAtStartup";
constexpr const char* kRecordHotkey = "RecordHotkey";
constexpr const char* kRecordFps = "RecordFps";
constexpr const char* kRecordBitrateMbps = "RecordBitrateMbps";
constexpr const char* kAnnotateColor = "AnnotateColor";
constexpr const char* kAnnotateThickness = "AnnotateThickness";
constexpr const char* kAnnotateFontSize = "AnnotateFontSize";
constexpr const char* kMosaicMode = "MosaicMode";

void WarnField(const char* key, const char* reason)
{
    log::Warn(std::string("设置字段 ") + key + " " + reason + "，已回退默认值");
}

// 读取 UTF-8 文本；返回 false 表示文件不存在或整体不可读
bool ReadTextFile(const std::wstring& path, std::string& out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 ||
        size.QuadPart > 16LL * 1024 * 1024)
    {
        CloseHandle(h);
        return false;
    }

    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL ok = out.empty() || ReadFile(h, out.data(),
                                            static_cast<DWORD>(out.size()),
                                            &read, nullptr);
    CloseHandle(h);
    if (!ok)
        return false;
    out.resize(read);
    return true;
}

bool WriteTextFile(const std::wstring& path, const std::string& content)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    DWORD written = 0;
    const BOOL ok = WriteFile(h, content.data(),
                              static_cast<DWORD>(content.size()), &written, nullptr);
    CloseHandle(h);
    return ok && written == content.size();
}

void GetString(const json& data, const char* key, std::wstring& target)
{
    const auto it = data.find(key);
    if (it == data.end())
        return; // 未知键 / 缺失键忽略
    if (!it->is_string())
    {
        WarnField(key, "类型错误");
        return;
    }
    target = strings::ToWide(it->get<std::string>());
}

void GetBool(const json& data, const char* key, bool& target)
{
    const auto it = data.find(key);
    if (it == data.end())
        return;
    if (!it->is_boolean())
    {
        WarnField(key, "类型错误");
        return;
    }
    target = it->get<bool>();
}

void GetInt(const json& data, const char* key, int& target, int minValue, int maxValue)
{
    const auto it = data.find(key);
    if (it == data.end())
        return;
    if (!it->is_number_integer())
    {
        WarnField(key, "类型错误");
        return;
    }
    const std::int64_t value = it->get<std::int64_t>();
    if (value < minValue || value > maxValue)
    {
        WarnField(key, "数值越界");
        return;
    }
    target = static_cast<int>(value);
}

} // namespace

Settings Load()
{
    Settings result;
    const std::wstring path = paths::GetSettingsPath();
    if (!paths::FileExists(path))
    {
        log::InfoW(L"配置文件不存在，使用默认值：" + path);
        return result;
    }

    std::string text;
    if (!ReadTextFile(path, text))
    {
        log::ErrorW(L"配置文件读取失败，使用默认值：" + path);
        return result;
    }

    json data = json::parse(text, nullptr, false);
    if (data.is_discarded() || !data.is_object())
    {
        const std::wstring bad = path + L".bad";
        MoveFileExW(path.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING);
        log::WarnW(L"配置文件损坏，已改名为 .bad：" + path);
        return result;
    }

    // 单字段回退：某字段类型错误不影响其它字段
    Settings parsed;
    GetString(data, kHotkey, parsed.hotkey);
    GetString(data, kEngine, parsed.engine);
    GetString(data, kLanguage, parsed.language);
    GetString(data, kApiUrl, parsed.apiUrl);
    GetString(data, kApiHeaderName, parsed.apiHeaderName);
    GetString(data, kApiHeaderValue, parsed.apiHeaderValue);
    GetBool(data, kRunAtStartup, parsed.runAtStartup);
    GetString(data, kRecordHotkey, parsed.recordHotkey);
    GetInt(data, kRecordFps, parsed.recordFps, 1, 120);
    GetInt(data, kRecordBitrateMbps, parsed.recordBitrateMbps, 0, 50);

    const auto color = data.find(kAnnotateColor);
    if (color != data.end())
    {
        if (!color->is_number_integer())
            WarnField(kAnnotateColor, "类型错误");
        else
        {
            const std::int64_t value = color->get<std::int64_t>();
            if (value < 0 || value > 0xFFFFFF)
                WarnField(kAnnotateColor, "数值越界");
            else
                parsed.annotateColor = static_cast<uint32_t>(value);
        }
    }
    GetInt(data, kAnnotateThickness, parsed.annotateThickness, 0, 2);
    GetInt(data, kAnnotateFontSize, parsed.annotateFontSize, 0, 2);
    GetString(data, kMosaicMode, parsed.mosaicMode);

    // 取值范围校验：不合法则回退该字段
    const app::ParseResult hotkey = app::ParseHotkey(parsed.hotkey);
    if (!hotkey.ok || !hotkey.def.Valid())
    {
        WarnField(kHotkey, "内容无效");
        parsed.hotkey = result.hotkey;
    }
    // 录制字段回退：热键必须能解析且不能与截图热键语义相同（两个 HotkeyService 会注册失败）
    const app::ParseResult effectiveHotkey = app::ParseHotkey(parsed.hotkey);
    const app::ParseResult recordHotkey = app::ParseHotkey(parsed.recordHotkey);
    const bool sameHotkey = recordHotkey.ok && effectiveHotkey.ok &&
                            recordHotkey.def.mods == effectiveHotkey.def.mods &&
                            recordHotkey.def.vk == effectiveHotkey.def.vk;
    if (!recordHotkey.ok || !recordHotkey.def.Valid() || sameHotkey)
    {
        WarnField(kRecordHotkey, "内容无效或与截图快捷键重复");
        parsed.recordHotkey = result.recordHotkey;
    }
    // 帧率只接受 15 / 24 / 30 / 60；码率 0=自动或 1..50
    if (parsed.recordFps != 15 && parsed.recordFps != 24 &&
        parsed.recordFps != 30 && parsed.recordFps != 60)
    {
        WarnField(kRecordFps, "内容无效");
        parsed.recordFps = result.recordFps;
    }
    if (parsed.recordBitrateMbps < 0 || parsed.recordBitrateMbps > 50)
    {
        WarnField(kRecordBitrateMbps, "数值越界");
        parsed.recordBitrateMbps = result.recordBitrateMbps;
    }
    if (parsed.engine != L"Tesseract" && parsed.engine != L"HttpApi")
    {
        WarnField(kEngine, "内容无效");
        parsed.engine = result.engine;
    }
    if (parsed.language.empty())
    {
        WarnField(kLanguage, "内容无效");
        parsed.language = result.language;
    }
    if (parsed.mosaicMode != L"brush" && parsed.mosaicMode != L"box")
    {
        WarnField(kMosaicMode, "内容无效");
        parsed.mosaicMode = result.mosaicMode;
    }

    log::InfoW(L"配置加载完成：" + path);
    return parsed;
}

bool Save(const Settings& settings)
{
    json data;
    data[kHotkey] = strings::ToUtf8(settings.hotkey);
    data[kEngine] = strings::ToUtf8(settings.engine);
    data[kLanguage] = strings::ToUtf8(settings.language);
    data[kApiUrl] = strings::ToUtf8(settings.apiUrl);
    data[kApiHeaderName] = strings::ToUtf8(settings.apiHeaderName);
    data[kApiHeaderValue] = strings::ToUtf8(settings.apiHeaderValue);
    data[kRunAtStartup] = settings.runAtStartup;
    data[kRecordHotkey] = strings::ToUtf8(settings.recordHotkey);
    data[kRecordFps] = settings.recordFps;
    data[kRecordBitrateMbps] = settings.recordBitrateMbps;
    data[kAnnotateColor] = settings.annotateColor;
    data[kAnnotateThickness] = settings.annotateThickness;
    data[kAnnotateFontSize] = settings.annotateFontSize;
    data[kMosaicMode] = strings::ToUtf8(settings.mosaicMode);

    const std::wstring path = paths::GetSettingsPath();
    if (!paths::EnsureDir(paths::GetAppDataDir()))
    {
        log::ErrorW(L"无法创建配置目录");
        return false;
    }

    const std::wstring temporary = path + L".tmp";
    if (!WriteTextFile(temporary, data.dump(2)))
    {
        log::ErrorW(L"写入临时配置失败：" + temporary);
        return false;
    }
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        log::ErrorW(L"替换配置文件失败：" + path);
        DeleteFileW(temporary.c_str());
        return false;
    }

    log::InfoW(L"配置已保存：" + path);
    return true;
}

} // namespace snaplite::settings
