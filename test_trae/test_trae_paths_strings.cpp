// 独立复测 —— 路径与字符串（T-PATH / T-STR）
// 依据：PROJECT.md 第 4.5 节、第 8 节、第 9.3 节

#include <doctest/doctest.h>

#include "util/Paths.h"
#include "util/Strings.h"

#include <filesystem>
#include <string>
#include <windows.h>

namespace fs = std::filesystem;
using namespace snaplite;

TEST_CASE("T-PATH-01 AppData 路径以 SnapLite 结尾" * doctest::test_suite("Paths"))
{
    std::wstring appdata = paths::GetAppDataDir();
    CHECK_FALSE(appdata.empty());
    // 用路径分量检查：去掉尾部 \\，然后最后一个分量应为 SnapLite
    while (!appdata.empty() && appdata.back() == L'\\') appdata.pop_back();
    auto pos = appdata.find_last_of(L"\\/");
    std::wstring last_comp = (pos == std::wstring::npos) ? appdata : appdata.substr(pos + 1);
    CHECK(last_comp == L"SnapLite");
}

TEST_CASE("T-PATH-02 注入根目录后路径正确" * doctest::test_suite("Paths"))
{
    wchar_t tempdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempdir);
    wchar_t name[128];
    swprintf_s(name, L"snaplite_trae_path_%08X", GetTickCount());
    std::wstring root = std::wstring(tempdir) + name;

    paths::SetAppDataRootForTest(root);
    auto dir = paths::GetAppDataDir();
    CHECK(dir == root + L"\\SnapLite");

    auto legacy = paths::GetLegacyAppDataDir();
    CHECK(legacy == root + L"\\QuickOcr");

    paths::ResetAppDataRootForTest();

    std::error_code ec;
    fs::remove_all(root, ec);
}

TEST_CASE("T-PATH-03 Log 目录以 logs 结尾，Tessdata 目录以 tessdata 结尾" * doctest::test_suite("Paths"))
{
    wchar_t tempdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempdir);
    wchar_t name[128];
    swprintf_s(name, L"snaplite_trae_path2_%08X", GetTickCount());
    std::wstring root = std::wstring(tempdir) + name;

    paths::SetAppDataRootForTest(root);
    CHECK(paths::GetLogDir() == root + L"\\SnapLite\\logs");
    CHECK(paths::GetTessdataDir() == root + L"\\SnapLite\\tessdata");

    paths::ResetAppDataRootForTest();

    std::error_code ec;
    fs::remove_all(root, ec);
}

TEST_CASE("T-PATH-04 EnsureDir 能创建不存在的目录" * doctest::test_suite("Paths"))
{
    wchar_t tempdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempdir);
    wchar_t name[128];
    swprintf_s(name, L"snaplite_trae_path3_%08X", GetTickCount());
    std::wstring root = std::wstring(tempdir) + name;

    paths::SetAppDataRootForTest(root);
    // AppData 目录应能创建
    CHECK(paths::EnsureDir(paths::GetAppDataDir()));
    CHECK(fs::exists(paths::GetAppDataDir()));

    // 嵌套目录（logs）也应能创建
    CHECK(paths::EnsureDir(paths::GetLogDir()));
    CHECK(fs::exists(paths::GetLogDir()));

    paths::ResetAppDataRootForTest();

    std::error_code ec;
    fs::remove_all(root, ec);
}

// ---------- 字符串 ----------

TEST_CASE("T-STR-01 UTF-8 ↔ UTF-16 往返（中文）" * doctest::test_suite("Strings"))
{
    std::wstring src = L"你好世界测试";
    auto utf8 = strings::ToUtf8(src);
    CHECK_FALSE(utf8.empty());
    auto back = strings::ToWide(utf8);
    CHECK(back == src);
}

TEST_CASE("T-STR-02 UTF-8 ↔ UTF-16 往返（含 emoji）" * doctest::test_suite("Strings"))
{
    std::wstring src = L"Hello 🌍 世界 ✨";
    auto utf8 = strings::ToUtf8(src);
    CHECK_FALSE(utf8.empty());
    auto back = strings::ToWide(utf8);
    CHECK(back == src);
}

TEST_CASE("T-STR-03 UTF-8 ↔ UTF-16 往返（空串）" * doctest::test_suite("Strings"))
{
    std::wstring wsrc;
    auto utf8 = strings::ToUtf8(wsrc);
    CHECK(utf8.empty());
    auto back = strings::ToWide(utf8);
    CHECK(back.empty());
}

TEST_CASE("T-STR-04 纯 ASCII 往返" * doctest::test_suite("Strings"))
{
    std::wstring src = L"The quick brown fox jumps over the lazy dog. 12345";
    auto utf8 = strings::ToUtf8(src);
    auto back = strings::ToWide(utf8);
    CHECK(back == src);
}

TEST_CASE("T-STR-05 空输入转码返回空串" * doctest::test_suite("Strings"))
{
    // ToWide 空 UTF-8
    std::wstring w = strings::ToWide(std::string());
    CHECK(w.empty());

    // ToUtf8 空 UTF-16
    std::string u = strings::ToUtf8(std::wstring());
    CHECK(u.empty());
}
