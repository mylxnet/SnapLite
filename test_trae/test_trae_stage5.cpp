// T-5：阶段 5 纯函数测试（接口 doc/tasks/stage5_interfaces.md）
// 覆盖：ValidateSettings、HotkeyFromKey / HotkeyDisplay、HelpRows、AboutVersionLine
//
// 注意：本文件引用 stage5 新增头
//   src/settings/Validate.h
//   src/settings/HotkeyEdit.h
//   src/dialogs/HelpDialog.h
//   src/dialogs/AboutDialog.h
// 这些头由编码 Agent 在阶段 5 实现；在它们出现前本文件里的对应用例会被编译期跳过。
// CMakeLists.txt 通过 CONFIGURE_DEPENDS 的 GLOB 自动捕获编码 Agent 写的 .cpp。

#include <doctest/doctest.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "version.h"
#include "app/HotkeyDef.h"
#include "settings/Settings.h"

// —— 阶段 5 新增头（编码 Agent 创建后才存在）——
#if __has_include("settings/Validate.h")
#  include "settings/Validate.h"
#  define HAS_VALIDATE 1
#else
#  define HAS_VALIDATE 0
#endif

#if __has_include("settings/HotkeyEdit.h")
#  include "settings/HotkeyEdit.h"
#  define HAS_HOTKEY_EDIT 1
#else
#  define HAS_HOTKEY_EDIT 0
#endif

#if __has_include("dialogs/HelpDialog.h")
#  include "dialogs/HelpDialog.h"
#  define HAS_HELP 1
#else
#  define HAS_HELP 0
#endif

#if __has_include("dialogs/AboutDialog.h")
#  include "dialogs/AboutDialog.h"
#  define HAS_ABOUT 1
#else
#  define HAS_ABOUT 0
#endif

using snaplite::settings::Settings;

namespace {
Settings DefaultSettings() { return Settings{}; }
} // namespace

// ——————————————————————————————————————————————————
// T-VAL：ValidateSettings
// ——————————————————————————————————————————————————

#if HAS_VALIDATE

using snaplite::settings::Field;
using snaplite::settings::FieldError;
using snaplite::settings::ValidateSettings;

static int CountField(const std::vector<FieldError>& v, Field f)
{
    int n = 0;
    for (const auto& e : v)
        if (e.field == f) ++n;
    return n;
}

TEST_CASE("T-VAL-01 默认设置无错误" * doctest::test_suite("Stage5"))
{
    auto errs = ValidateSettings(DefaultSettings());
    CHECK(errs.empty());
}

TEST_CASE("T-VAL-02 快捷键无修饰键 → Hotkey 错误" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.hotkey = L"O";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Hotkey) == 1);
}

TEST_CASE("T-VAL-03 快捷键重复修饰键 → Hotkey 错误" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.hotkey = L"Control|Control|O";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Hotkey) == 1);
}

TEST_CASE("T-VAL-04 快捷键空串 → Hotkey 错误" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.hotkey = L"";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Hotkey) == 1);
}

TEST_CASE("T-VAL-05 快捷键无法解析 → Hotkey 错误" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.hotkey = L"xyz|notakey";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Hotkey) == 1);
}

TEST_CASE("T-VAL-06 Tesseract 引擎 + 预设 chi_sim+eng → 无 Language 错误" * doctest::test_suite("Stage5"))
{
    // 8.1 修订：选预设值（0～3）时不校验语言格式；只有选「自定义…」才校验
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"chi_sim+eng";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL-06b Tesseract + 自定义 chi-sim（非法格式）→ Language 错误" * doctest::test_suite("Stage5"))
{
    // 8.1：自定义值才校验格式；chi-sim 非 + 连接 → 格式错误
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"chi-sim";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 1);
}

TEST_CASE("T-VAL-07 Tesseract 引擎 + chi_sim+eng → 无 Language 错误" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.engine = L"Tesseract";
    s.language = L"chi_sim+eng";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL-08 HttpApi 引擎 + 地址空 → ApiUrl 错误；语言不校验" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.language = L"";
    s.apiUrl = L"";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 1);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL-09 HttpApi + 地址 ftp:// → ApiUrl 错误" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"ftp://example.com/api";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 1);
}

TEST_CASE("T-VAL-10 HttpApi + 地址 HTTPS://a（大写）→ 通过" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"HTTPS://a";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 0);
}

TEST_CASE("T-VAL-11 HttpApi + 地址 http:// 小写 → 通过" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"http://example.com/ocr";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 0);
}

TEST_CASE("T-VAL-12 多个错误同时返回" * doctest::test_suite("Stage5"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.hotkey   = L"O";          // 无修饰键 → Hotkey 错
    s.language = L"chi-sim";    // 自定义非法格式 → Language 错（8.1 修订）
    auto errs = ValidateSettings(s);
    CHECK(errs.size() == 2);
}

#endif // HAS_VALIDATE


// ——————————————————————————————————————————————————
// T-HKE：HotkeyFromKey / HotkeyDisplay
// ——————————————————————————————————————————————————

#if HAS_HOTKEY_EDIT

using snaplite::settings::HotkeyFromKey;
using snaplite::settings::HotkeyDisplay;
using snaplite::settings::KeyInput;

TEST_CASE("T-HKE-01 只按修饰键 Ctrl → nullopt（等主键）" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = 0;
    k.ctrl = true;
    auto r = HotkeyFromKey(k);
    CHECK_FALSE(r.has_value());
}

TEST_CASE("T-HKE-02 Ctrl+Shift+O → ok=true，Serialize 匹配 Control|Shift|O" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = 'O';
    k.ctrl = true;
    k.shift = true;
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK(r->ok);
    CHECK(r->def.Serialize() == L"Control|Shift|O");
}

TEST_CASE("T-HKE-03 Alt+F1 → Alt|F1" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = VK_F1;
    k.alt = true;
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK(r->ok);
    CHECK(r->def.Serialize() == L"Alt|F1");
}

TEST_CASE("T-HKE-04 Ctrl+Win+5 → Control|Windows|D5" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = '5';
    k.ctrl = true;
    k.win = true;
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK(r->ok);
    CHECK(r->def.Serialize() == L"Control|Windows|D5");
}

TEST_CASE("T-HKE-05 无修饰键 A → ok=false" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = 'A';
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK_FALSE(r->ok);
}

TEST_CASE("T-HKE-06 Ctrl+Esc → 不支持的按键" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = VK_ESCAPE;
    k.ctrl = true;
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK_FALSE(r->ok);
    CHECK_FALSE(r->error.empty());
}

TEST_CASE("T-HKE-07 Ctrl+F13 → 不支持的按键" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = VK_F13;
    k.ctrl = true;
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK_FALSE(r->ok);
}

TEST_CASE("T-HKE-08 Ctrl+Space → 不支持的按键" * doctest::test_suite("Stage5"))
{
    KeyInput k{};
    k.vk = VK_SPACE;
    k.ctrl = true;
    auto r = HotkeyFromKey(k);
    REQUIRE(r.has_value());
    CHECK_FALSE(r->ok);
}

// —— HotkeyDisplay ——

TEST_CASE("T-HKE-09 HotkeyDisplay：Ctrl+Shift+O" * doctest::test_suite("Stage5"))
{
    auto parsed = snaplite::app::ParseHotkey(L"Control|Shift|O");
    REQUIRE(parsed.ok);
    std::wstring disp = HotkeyDisplay(parsed.def);
    CHECK(disp == L"Ctrl + Shift + O");
}

TEST_CASE("T-HKE-10 HotkeyDisplay：Ctrl+O → Ctrl + O" * doctest::test_suite("Stage5"))
{
    auto parsed = snaplite::app::ParseHotkey(L"Control|O");
    REQUIRE(parsed.ok);
    std::wstring disp = HotkeyDisplay(parsed.def);
    CHECK(disp == L"Ctrl + O");
}

TEST_CASE("T-HKE-11 HotkeyDisplay：Windows 修饰键显示为 Win" * doctest::test_suite("Stage5"))
{
    auto parsed = snaplite::app::ParseHotkey(L"Windows|D");
    REQUIRE(parsed.ok);
    std::wstring disp = HotkeyDisplay(parsed.def);
    CHECK(disp.find(L"Win") != std::wstring::npos);
}

#endif // HAS_HOTKEY_EDIT


// ——————————————————————————————————————————————————
// T-HLP：HelpRows
// ——————————————————————————————————————————————————

#if HAS_HELP && HAS_HOTKEY_EDIT

using snaplite::dialogs::HelpRows;
using snaplite::settings::HotkeyDisplay;

// 接口规范：行的格式是 {左侧触发短文本, 右侧说明长文本}
// stage5_interfaces.md 里的 "拖拽 — 框选截图区域" 中 "—" 是 markdown 分隔符，
// 实际 pair 拆成 first=短文本、second=长文本，不含 "—"。
static const wchar_t* kHelpFirst[9] = {
    L"拖拽",
    L"拖手柄 / 拖选区",
    L"工具栏",
    L"双击选区 / Enter",
    L"Ctrl+C",
    L"Ctrl+S",
    L"Ctrl+Z",
    L"ESC",
    L"结果面板「复制」/「在浏览器打开」",
};

static const wchar_t* kHelpSecond[9] = {
    L"框选截图区域",
    L"调整大小 / 移动（加标注前）",
    L"标注、马赛克、撤销、识别文字、二维码、保存、取消、复制",
    L"复制图片并退出（选中标注工具时双击不复制）",
    L"复制图片并退出",
    L"另存为",
    L"撤销",
    L"关闭结果面板；再按一次退出截图",
    L"完成后退出截图",
};

TEST_CASE("T-HLP-01 HelpRows 共 10 行" * doctest::test_suite("Stage5"))
{
    auto parsed = snaplite::app::ParseHotkey(L"Control|Shift|O");
    REQUIRE(parsed.ok);
    auto rows = HelpRows(parsed.def);
    CHECK(rows.size() == 11);   // 2026-12-09：新增「双击程序 / 双击托盘图标」行（AWS Quick 同步）
}

TEST_CASE("T-HLP-02 第一行为传入快捷键的 HotkeyDisplay" * doctest::test_suite("Stage5"))
{
    auto parsed = snaplite::app::ParseHotkey(L"Control|Shift|O");
    REQUIRE(parsed.ok);
    auto rows = HelpRows(parsed.def);
    std::wstring expected = HotkeyDisplay(parsed.def);
    CHECK(rows[0].first == expected);
    CHECK(rows[0].second == L"开始截图");
}

TEST_CASE("T-HLP-03 换快捷键后第一行跟着变" * doctest::test_suite("Stage5"))
{
    auto a = snaplite::app::ParseHotkey(L"Alt|F1");
    auto b = snaplite::app::ParseHotkey(L"Control|Shift|O");
    REQUIRE(a.ok);
    REQUIRE(b.ok);
    auto ra = HelpRows(a.def);
    auto rb = HelpRows(b.def);
    CHECK(ra[0].first == HotkeyDisplay(a.def));
    CHECK(rb[0].first == HotkeyDisplay(b.def));
    CHECK(ra[0].first != rb[0].first);
}

TEST_CASE("T-HLP-04 其余 9 行文字与接口一致" * doctest::test_suite("Stage5"))
{
    auto parsed = snaplite::app::ParseHotkey(L"Control|Shift|O");
    REQUIRE(parsed.ok);
    auto rows = HelpRows(parsed.def);
    for (int i = 0; i < 9; ++i)
    {
        INFO("row " << i + 2);
        CHECK(rows[i + 1].first == kHelpFirst[i]);
        CHECK(rows[i + 1].second == kHelpSecond[i]);
    }
}

#endif // HAS_HELP && HAS_HOTKEY_EDIT


// ——————————————————————————————————————————————————
// T-ABT：AboutVersionLine
// ——————————————————————————————————————————————————

#if HAS_ABOUT

using snaplite::dialogs::AboutVersionLine;

TEST_CASE("T-ABT-01 AboutVersionLine 与 SNAPLITE_VERSION 一致" * doctest::test_suite("Stage5"))
{
    // SNAPLITE_VERSION 是 char[] 宏 "x.y.z"；用 char_traits 拼宽字符串
    std::wstring ver(SNAPLITE_VERSION, SNAPLITE_VERSION + std::char_traits<char>::length(SNAPLITE_VERSION));
    std::wstring expected = L"v" + ver + L" by Mr lin";
    CHECK(AboutVersionLine() == expected);
}

TEST_CASE("T-ABT-02 AboutVersionLine 非空、以 v 开头、含 by Mr lin" * doctest::test_suite("Stage5"))
{
    std::wstring got = AboutVersionLine();
    CHECK_FALSE(got.empty());
    CHECK(got.find(L"by Mr lin") != std::wstring::npos);
    CHECK(got.find(L"v") == 0);
}

#endif // HAS_ABOUT


// ——————————————————————————————————————————————————
// 阶段 5 源码可用性自检
// ——————————————————————————————————————————————————

TEST_CASE("Stage5_smoke_ifdefs" * doctest::test_suite("Stage5"))
{
    INFO("HAS_VALIDATE=" << HAS_VALIDATE
         << " HAS_HOTKEY_EDIT=" << HAS_HOTKEY_EDIT
         << " HAS_HELP=" << HAS_HELP
         << " HAS_ABOUT=" << HAS_ABOUT);
    // 仅输出头文件可用情况，编码 Agent 没写完时此用例也通过
}
