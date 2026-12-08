// 独立复测 —— 配置迁移（T-MIG）
// 依据：stage1.md 第 B.8 节、第 C 节 M1/M2/M3；PROJECT.md 第 7 节
//
// 覆盖点：
//   - 旧配置 + 旧语言包 → 复制成功、内容一致
//   - 旧目录文件内容和修改时间不变
//   - 新配置已存在时不覆盖
//   - 旧目录不存在不报错
//   - 新目录已有同名语言包不覆盖
//   - 只迁移一次（第二次调用不重复复制）
//   - 旧配置损坏时不影响启动

#include <doctest/doctest.h>

#include "test_trae_winfile.h"
#include "settings/Settings.h"
#include "settings/Migration.h"
#include "util/Paths.h"

#include <filesystem>
#include <string>
#include <chrono>
#include <thread>
#include <windows.h>

namespace fs = std::filesystem;
using namespace snaplite;

// ---------- 辅助 ----------

struct TempAppDataDual
{
    std::wstring root;

    TempAppDataDual()
    {
        wchar_t tempdir[MAX_PATH];
        GetTempPathW(MAX_PATH, tempdir);
        wchar_t name[128];
        swprintf_s(name, L"snaplite_trae_mig_%08X", GetTickCount());
        root = std::wstring(tempdir) + name;
        fs::create_directories(root);
        paths::SetAppDataRootForTest(root);
    }

    ~TempAppDataDual()
    {
        paths::ResetAppDataRootForTest();
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    fs::path SnapLiteDir() const { return fs::path(root) / L"SnapLite"; }
    fs::path QuickOcrDir() const { return fs::path(root) / L"QuickOcr"; }

    // 写入旧版 settings.json
    void WriteLegacySettings(const std::string& json)
    {
        auto dir = QuickOcrDir();
        fs::create_directories(dir);
        trae_file::WriteAll((fs::path(dir) / L"settings.json").wstring(), json);
    }

    // 创建旧语言包（size >= 1 MB，模拟真实 tessdata）
    void CreateLegacyTraineddata(const std::wstring& lang, std::size_t size = 2 * 1024 * 1024)
    {
        auto dir = QuickOcrDir() / L"tessdata";
        fs::create_directories(dir);
        std::wstring path = (fs::path(dir) / (lang + L".traineddata")).wstring();
        trae_file::WriteFill(path, 'A', size);
    }

    void WriteNewSettings(const std::string& json)
    {
        auto dir = SnapLiteDir();
        fs::create_directories(dir);
        trae_file::WriteAll((fs::path(dir) / L"settings.json").wstring(), json);
    }
};

// ---------- 用例 ----------

TEST_CASE("T-MIG-01 旧配置 + 旧语言包 → 复制成功、内容一致" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    const std::string legacy_json = R"({"Hotkey":"Control|Shift|O","Engine":"Tesseract","Language":"chi_sim+eng"})";
    t.WriteLegacySettings(legacy_json);
    t.CreateLegacyTraineddata(L"chi_sim");
    t.CreateLegacyTraineddata(L"eng");

    bool ok = settings::MigrateFromV1();
    CHECK(ok);

    fs::path new_settings = t.SnapLiteDir() / L"settings.json";
    CHECK(fs::exists(new_settings));
    {
        std::string content = trae_file::ReadAll(new_settings.wstring());
        CHECK(content == legacy_json);
    }

    fs::path new_chi = t.SnapLiteDir() / L"tessdata" / L"chi_sim.traineddata";
    fs::path new_eng = t.SnapLiteDir() / L"tessdata" / L"eng.traineddata";
    CHECK(fs::exists(new_chi));
    CHECK(fs::exists(new_eng));
    CHECK(fs::file_size(new_chi) > 0);
    CHECK(fs::file_size(new_eng) > 0);
}

TEST_CASE("T-MIG-02 旧目录文件内容和修改时间不变" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    t.WriteLegacySettings(R"({"Hotkey":"Alt|F1"})");
    t.CreateLegacyTraineddata(L"chi_sim");

    fs::path legacy_settings = t.QuickOcrDir() / L"settings.json";
    fs::path legacy_tess = t.QuickOcrDir() / L"tessdata" / L"chi_sim.traineddata";
    auto t0 = fs::last_write_time(legacy_settings);
    auto t1 = fs::last_write_time(legacy_tess);
    auto sz0 = fs::file_size(legacy_settings);
    auto sz1 = fs::file_size(legacy_tess);

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    settings::MigrateFromV1();

    CHECK(fs::exists(t.QuickOcrDir()));
    CHECK(fs::exists(legacy_settings));
    CHECK(fs::exists(legacy_tess));
    CHECK(fs::file_size(legacy_settings) == sz0);
    CHECK(fs::file_size(legacy_tess) == sz1);
    CHECK(fs::last_write_time(legacy_settings) == t0);
    CHECK(fs::last_write_time(legacy_tess) == t1);
}

TEST_CASE("T-MIG-03 新配置已存在时不覆盖" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    t.WriteLegacySettings(R"({"Hotkey":"Control|Shift|O"})");
    t.WriteNewSettings(R"({"Hotkey":"Alt|F1"})");

    bool ok = settings::MigrateFromV1();
    CHECK_FALSE(ok);

    auto s = settings::Load();
    CHECK(s.hotkey == L"Alt|F1");
}

TEST_CASE("T-MIG-04 旧目录不存在不报错" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    CHECK_FALSE(fs::exists(t.QuickOcrDir()));

    bool ok = false;
    CHECK_NOTHROW(ok = settings::MigrateFromV1());
    CHECK_FALSE(ok);

    auto s = settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
}

TEST_CASE("T-MIG-05 新目录已有同名语言包不覆盖" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    t.WriteLegacySettings(R"({})");
    t.CreateLegacyTraineddata(L"chi_sim");
    auto tessdir = t.SnapLiteDir() / L"tessdata";
    fs::create_directories(tessdir);
    trae_file::WriteFill((fs::path(tessdir) / L"chi_sim.traineddata").wstring(), 'B', 512 * 1024);

    settings::MigrateFromV1();

    CHECK(fs::file_size(tessdir / L"chi_sim.traineddata") == 512 * 1024);
}

TEST_CASE("T-MIG-06 只迁移一次（第二次调用不重复复制）" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    t.WriteLegacySettings(R"({"Hotkey":"Control|Shift|O"})");
    t.CreateLegacyTraineddata(L"eng");

    CHECK(settings::MigrateFromV1());
    CHECK_FALSE(settings::MigrateFromV1());
    CHECK_FALSE(settings::MigrateFromV1());
}

TEST_CASE("T-MIG-07 旧配置损坏时不影响启动" * doctest::test_suite("Migration"))
{
    TempAppDataDual t;
    t.WriteLegacySettings("garbage \x00\xff");

    CHECK_NOTHROW(settings::MigrateFromV1());
    auto s = settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
}
