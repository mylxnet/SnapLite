// U11–U13：设置读取、单字段回退、损坏文件改名
#include <doctest/doctest.h>

#include <string>

#include "settings/Settings.h"
#include "util/Paths.h"
#include "test_util.h"

using snaplite::settings::Settings;

TEST_CASE("U11 读取 v1 的 settings.json，忽略旧字段")
{
    testutil::TempRoot root(L"settings_u11");

    const std::string v1 = R"({
        "Hotkey": "Control|Shift|O",
        "Engine": "Tesseract",
        "Language": "chi_sim+eng",
        "RunAtStartup": true,
        "CopyToClipboard": true,
        "OpenInNotepad": false
    })";
    REQUIRE(testutil::WriteText(snaplite::paths::GetSettingsPath(), v1));

    const Settings s = snaplite::settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.engine == L"Tesseract");
    CHECK(s.language == L"chi_sim+eng");
    CHECK(s.runAtStartup == true);
    // 新增字段保持默认值
    CHECK(s.annotateColor == 0xE53935u);
    CHECK(s.annotateThickness == 1);
    CHECK(s.mosaicMode == L"brush");
}

TEST_CASE("U12 字段类型错误时单字段回退默认值")
{
    testutil::TempRoot root(L"settings_u12");

    const std::string bad = R"({
        "Hotkey": "Alt|F1",
        "RunAtStartup": "yes",
        "AnnotateThickness": 99,
        "Engine": "Tesseract"
    })";
    REQUIRE(testutil::WriteText(snaplite::paths::GetSettingsPath(), bad));

    const Settings s = snaplite::settings::Load();
    CHECK(s.hotkey == L"Alt|F1");                  // 正确字段不受影响
    CHECK(s.runAtStartup == false);                // 类型错误回退
    CHECK(s.annotateThickness == 1);               // 越界回退
    CHECK(s.engine == L"Tesseract");
}

TEST_CASE("U13 文件损坏时改名为 .bad 并使用默认值")
{
    testutil::TempRoot root(L"settings_u13");

    const std::wstring path = snaplite::paths::GetSettingsPath();
    REQUIRE(testutil::WriteText(path, "not-a-json{{{"));

    const Settings s = snaplite::settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.engine == L"Tesseract");
    CHECK_FALSE(snaplite::paths::FileExists(path));
    CHECK(snaplite::paths::FileExists(path + L".bad"));
}

TEST_CASE("U16 录制快捷键与截图快捷键大小写不同但语义重复时回退默认")
{
    testutil::TempRoot root(L"settings_u16");

    const std::string dup = R"({
        "Hotkey": "Control|Shift|O",
        "RecordHotkey": "control|shift|o"
    })";
    REQUIRE(testutil::WriteText(snaplite::paths::GetSettingsPath(), dup));

    const Settings s = snaplite::settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.recordHotkey == Settings{}.recordHotkey);
    CHECK(s.recordHotkey != L"control|shift|o");
}

TEST_CASE("U13b 保存后原子落盘并可重新读取")
{
    testutil::TempRoot root(L"settings_save");

    Settings s;
    s.hotkey = L"Control|Windows|D5";
    s.engine = L"HttpApi";
    s.apiUrl = L"https://example.com/ocr";
    s.runAtStartup = true;
    s.annotateColor = 0x43A047;
    s.annotateFontSize = 2;
    s.mosaicMode = L"box";

    REQUIRE(snaplite::settings::Save(s));
    const Settings loaded = snaplite::settings::Load();
    CHECK(loaded.hotkey == s.hotkey);
    CHECK(loaded.engine == s.engine);
    CHECK(loaded.apiUrl == s.apiUrl);
    CHECK(loaded.runAtStartup == s.runAtStartup);
    CHECK(loaded.annotateColor == s.annotateColor);
    CHECK(loaded.annotateFontSize == s.annotateFontSize);
    CHECK(loaded.mosaicMode == s.mosaicMode);
    CHECK_FALSE(snaplite::paths::FileExists(snaplite::paths::GetSettingsPath() + L".tmp"));
}
