// M1–M3：配置迁移（临时目录模拟两个 AppData）
#include <doctest/doctest.h>

#include "settings/Migration.h"
#include "util/Paths.h"
#include "test_util.h"

TEST_CASE("M1 旧配置 + 旧语言包复制成功，旧文件未变")
{
    testutil::TempRoot root(L"migration_m1");

    const std::wstring legacySettings = root.Root() + L"\\QuickOcr\\settings.json";
    const std::wstring legacyLang = root.Root() + L"\\QuickOcr\\tessdata\\eng.traineddata";
    const std::string settingsText = R"({"Hotkey":"Control|Shift|O","Engine":"Tesseract"})";

    REQUIRE(testutil::WriteText(legacySettings, settingsText));
    REQUIRE(testutil::WriteText(legacyLang, "traineddata-content"));

    const std::string oldSettings = testutil::ReadText(legacySettings);
    const std::string oldLang = testutil::ReadText(legacyLang);

    REQUIRE(snaplite::settings::MigrateFromV1());

    CHECK(snaplite::paths::FileExists(snaplite::paths::GetSettingsPath()));
    CHECK(testutil::ReadText(snaplite::paths::GetSettingsPath()) == oldSettings);
    CHECK(testutil::ReadText(snaplite::paths::GetTessdataDir() + L"\\eng.traineddata") == oldLang);

    // 旧目录只读不改
    CHECK(testutil::ReadText(legacySettings) == oldSettings);
    CHECK(testutil::ReadText(legacyLang) == oldLang);
}

TEST_CASE("M2 SnapLite 配置已存在时不覆盖")
{
    testutil::TempRoot root(L"migration_m2");

    REQUIRE(testutil::WriteText(root.Root() + L"\\QuickOcr\\settings.json",
                                R"({"Hotkey":"Control|Shift|O"})"));
    const std::string custom = R"({"Hotkey":"Alt|F1"})";
    REQUIRE(testutil::WriteText(snaplite::paths::GetSettingsPath(), custom));

    CHECK_FALSE(snaplite::settings::MigrateFromV1());
    CHECK(testutil::ReadText(snaplite::paths::GetSettingsPath()) == custom);
}

TEST_CASE("M3 旧目录不存在时不报错")
{
    testutil::TempRoot root(L"migration_m3");

    CHECK_FALSE(snaplite::settings::MigrateFromV1());
    CHECK_FALSE(snaplite::paths::FileExists(snaplite::paths::GetSettingsPath()));
}
