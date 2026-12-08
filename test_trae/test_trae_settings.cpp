// 独立复测 —— 设置模块（T-SET）
// 依据：PROJECT.md 第 4.1 节、第 7 节；stage1.md 第 B.7 节、第 C 节 M11–M13
//
// 覆盖点：
//   - 默认值与 PROJECT.md 4.1 一致
//   - PascalCase 键读写往返
//   - v1 配置（含 CopyToClipboard、OpenInNotepad）读取后其他字段正确
//   - 单字段类型错误 / 越界回退默认值且其他字段保留
//   - 整体乱码改名 .bad 并用默认值
//   - 空文件
//   - 原子写（写后无 .tmp 残留）
//   - 中文和特殊字符的 API 地址 / 鉴权头往返

#include <doctest/doctest.h>

#include "test_trae_winfile.h"
#include "settings/Settings.h"
#include "util/Paths.h"

#include <filesystem>
#include <string>
#include <windows.h>

namespace fs = std::filesystem;
using namespace snaplite;

// ---------- 辅助 ----------

// 在 Windows %TEMP% 下创建唯一临时目录，注入给 Paths
struct TempAppData
{
    std::wstring root;

    TempAppData()
    {
        wchar_t tempdir[MAX_PATH];
        GetTempPathW(MAX_PATH, tempdir);
        wchar_t name[128];
        swprintf_s(name, L"snaplite_trae_%08X", GetTickCount());
        root = std::wstring(tempdir) + name;
        fs::create_directories(root);
        paths::SetAppDataRootForTest(root);
    }

    ~TempAppData()
    {
        paths::ResetAppDataRootForTest();
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // 在 SnapLite 目录下放一个 settings.json
    void WriteSettingsJson(const std::string& content)
    {
        auto dir = paths::GetAppDataDir();
        fs::create_directories(dir);
        trae_file::WriteAll(paths::GetSettingsPath(), content);
    }
};

// ---------- 用例 ----------

TEST_CASE("T-SET-01 默认值与 PROJECT.md 4.1 一致" * doctest::test_suite("Settings"))
{
    TempAppData t;
    // settings.json 不存在时应返回默认值
    auto s = settings::Load();

    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.engine == L"Tesseract");
    CHECK(s.language == L"chi_sim+eng");
    CHECK(s.apiUrl.empty());
    CHECK(s.apiHeaderName.empty());
    CHECK(s.apiHeaderValue.empty());
    CHECK(s.runAtStartup == false);
    CHECK(s.annotateColor == 0xE53935);
    CHECK(s.annotateThickness == 1);
    CHECK(s.annotateFontSize == 1);
    CHECK(s.mosaicMode == L"brush");
}

TEST_CASE("T-SET-02 PascalCase 键读写往返" * doctest::test_suite("Settings"))
{
    TempAppData t;
    settings::Settings s;
    s.hotkey = L"Alt|F1";
    s.engine = L"HttpApi";
    s.language = L"eng+chi_sim";
    s.apiUrl = L"https://api.example.com/ocr";
    s.apiHeaderName = L"Authorization";
    s.apiHeaderValue = L"Bearer abc123";
    s.runAtStartup = true;
    s.annotateColor = 0x1E88E5;
    s.annotateThickness = 2;
    s.annotateFontSize = 0;
    s.mosaicMode = L"box";

    REQUIRE(settings::Save(s));
    auto loaded = settings::Load();

    CHECK(loaded.hotkey == L"Alt|F1");
    CHECK(loaded.engine == L"HttpApi");
    CHECK(loaded.language == L"eng+chi_sim");
    CHECK(loaded.apiUrl == L"https://api.example.com/ocr");
    CHECK(loaded.apiHeaderName == L"Authorization");
    CHECK(loaded.apiHeaderValue == L"Bearer abc123");
    CHECK(loaded.runAtStartup == true);
    CHECK(loaded.annotateColor == 0x1E88E5);
    CHECK(loaded.annotateThickness == 2);
    CHECK(loaded.annotateFontSize == 0);
    CHECK(loaded.mosaicMode == L"box");
}

TEST_CASE("T-SET-03 v1 配置（含 CopyToClipboard、OpenInNotepad）读取正确" * doctest::test_suite("Settings"))
{
    TempAppData t;
    // v1 的 PascalCase 键 + 两个 v1 多余字段（应被忽略）
    const char* json = R"({
        "Hotkey": "Control|Windows|D5",
        "Engine": "Tesseract",
        "Language": "eng",
        "CopyToClipboard": true,
        "OpenInNotepad": false
    })";
    t.WriteSettingsJson(json);

    auto s = settings::Load();
    // Hotkey 应读到
    CHECK(s.hotkey == L"Control|Windows|D5");
    // Engine / Language 应读到
    CHECK(s.engine == L"Tesseract");
    CHECK(s.language == L"eng");
    // v2 新增字段应为默认值（v1 没有这些键）
    CHECK(s.annotateColor == 0xE53935);
    CHECK(s.annotateThickness == 1);
    CHECK(s.annotateFontSize == 1);
    CHECK(s.mosaicMode == L"brush");
    // 其他未出现的字段也应默认
    CHECK(s.runAtStartup == false);
}

TEST_CASE("T-SET-04 单字段类型错误回退默认值，其他字段保留" * doctest::test_suite("Settings"))
{
    TempAppData t;
    // Engine 字段类型错误（应为字符串，却写成数字）
    const char* json = R"({
        "Hotkey": "Alt|F2",
        "Engine": 12345,
        "Language": "chi_sim"
    })";
    t.WriteSettingsJson(json);

    auto s = settings::Load();
    // Engine 类型错误 → 回退默认值
    CHECK(s.engine == L"Tesseract");
    // 其他正常字段保留
    CHECK(s.hotkey == L"Alt|F2");
    CHECK(s.language == L"chi_sim");
}

TEST_CASE("T-SET-05 整数字段越界回退默认值（annotateThickness / annotateFontSize）" * doctest::test_suite("Settings"))
{
    TempAppData t;
    const char* json = R"({
        "AnnotateThickness": 99,
        "AnnotateFontSize": -1,
        "Hotkey": "Shift|F9"
    })";
    t.WriteSettingsJson(json);

    auto s = settings::Load();
    // 越界 → 默认值
    CHECK(s.annotateThickness == 1);
    CHECK(s.annotateFontSize == 1);
    // 其他字段保留
    CHECK(s.hotkey == L"Shift|F9");
}

TEST_CASE("T-SET-06 整体乱码改名 .bad 并用默认值" * doctest::test_suite("Settings"))
{
    TempAppData t;
    // 写入非 JSON 的乱码
    t.WriteSettingsJson("this is not json at all \x00\xff\xfe\xfd");

    auto s = settings::Load();

    // 应使用默认值
    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.engine == L"Tesseract");

    // settings.json.bad 应存在
    fs::path settings_bad = fs::path(paths::GetAppDataDir()) / L"settings.json.bad";
    CHECK(fs::exists(settings_bad));
}

TEST_CASE("T-SET-07 空文件用默认值" * doctest::test_suite("Settings"))
{
    TempAppData t;
    t.WriteSettingsJson("");

    auto s = settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.engine == L"Tesseract");
    CHECK(s.annotateColor == 0xE53935);
}

TEST_CASE("T-SET-08 原子写后无 .tmp 残留" * doctest::test_suite("Settings"))
{
    TempAppData t;
    settings::Settings s;
    s.engine = L"HttpApi";

    REQUIRE(settings::Save(s));

    fs::path tmp_file = fs::path(paths::GetAppDataDir()) / L"settings.json.tmp";
    CHECK(!fs::exists(tmp_file));

    // 主文件存在且 JSON 正确
    CHECK(fs::exists(paths::GetSettingsPath()));
    auto loaded = settings::Load();
    CHECK(loaded.engine == L"HttpApi");
}

TEST_CASE("T-SET-09 中文和特殊字符的 API 地址 / 鉴权头往返" * doctest::test_suite("Settings"))
{
    TempAppData t;
    settings::Settings s;
    s.apiUrl = L"https://api.example.com/ocr?key=中文#hash";
    s.apiHeaderName = L"X-自定义-头";
    s.apiHeaderValue = L"Bearer token-value-!@#$%^&*()_+-=[]{}|;':\",./<>?";

    REQUIRE(settings::Save(s));
    auto loaded = settings::Load();

    CHECK(loaded.apiUrl == L"https://api.example.com/ocr?key=中文#hash");
    CHECK(loaded.apiHeaderName == L"X-自定义-头");
    CHECK(loaded.apiHeaderValue == L"Bearer token-value-!@#$%^&*()_+-=[]{}|;':\",./<>?");
}
