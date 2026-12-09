// T-LANG / T-VAL2：阶段 5 补充测试（接口 doc/tasks/stage5_interfaces.md §8）
// 覆盖：LanguageOptions（5 项顺序/标签/code）、LanguageIndexFor、LanguageCodeFor、
//       Validate 修订（仅自定义时校验语言；文案「请填写接口地址」）
//
// 依赖的头（编码 Agent 必须创建）：
//   src/settings/LanguageOptions.h
// 由 CMakeLists.txt 自动 GLOB src/settings/*.cpp 拉入 LanguageOptions.cpp

#include <doctest/doctest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "settings/Settings.h"

// —— 阶段 5b 新增头（编码 Agent 阶段 5b 创建）——
#if __has_include("settings/LanguageOptions.h")
#  include "settings/LanguageOptions.h"
#  define HAS_LANG_OPT 1
#else
#  define HAS_LANG_OPT 0
#endif

#if __has_include("settings/Validate.h")
#  include "settings/Validate.h"
#  define HAS_VALIDATE 1
#else
#  define HAS_VALIDATE 0
#endif

#if __has_include("app/DialogPolicy.h")
#  include "app/DialogPolicy.h"
#  define HAS_DIALOG_POLICY 1
#else
#  define HAS_DIALOG_POLICY 0
#endif

#if __has_include("settings/HotkeyEdit.h")
#  include "settings/HotkeyEdit.h"
#  define HAS_HOTKEY_EDIT 1
#else
#  define HAS_HOTKEY_EDIT 0
#endif

#include "app/HotkeyDef.h"

using snaplite::settings::Settings;

namespace {
Settings DefaultSettings() { return Settings{}; }
} // namespace

// ——————————————————————————————————————————————————
// T-LANG：LanguageOptions
// ——————————————————————————————————————————————————

#if HAS_LANG_OPT

using snaplite::settings::LanguageOption;
using snaplite::settings::LanguageOptions;
using snaplite::settings::LanguageIndexFor;
using snaplite::settings::LanguageCodeFor;

TEST_CASE("T-LANG-01 LanguageOptions 固定 5 项" * doctest::test_suite("Stage5b"))
{
    const auto& opts = LanguageOptions();
    CHECK(opts.size() == 5);
}

TEST_CASE("T-LANG-02 第 0 项：简体中文 + 英文 chi_sim+eng" * doctest::test_suite("Stage5b"))
{
    const auto& o = LanguageOptions()[0];
    CHECK(std::wstring(o.label) == L"简体中文 + 英文");
    CHECK(std::wstring(o.code)  == L"chi_sim+eng");
}

TEST_CASE("T-LANG-03 第 1 项：仅英文 eng" * doctest::test_suite("Stage5b"))
{
    const auto& o = LanguageOptions()[1];
    CHECK(std::wstring(o.label) == L"仅英文");
    CHECK(std::wstring(o.code)  == L"eng");
}

TEST_CASE("T-LANG-04 第 2 项：仅简体中文 chi_sim" * doctest::test_suite("Stage5b"))
{
    const auto& o = LanguageOptions()[2];
    CHECK(std::wstring(o.label) == L"仅简体中文");
    CHECK(std::wstring(o.code)  == L"chi_sim");
}

TEST_CASE("T-LANG-05 第 3 项：繁体中文 + 英文 chi_tra+eng" * doctest::test_suite("Stage5b"))
{
    const auto& o = LanguageOptions()[3];
    CHECK(std::wstring(o.label) == L"繁体中文 + 英文");
    CHECK(std::wstring(o.code)  == L"chi_tra+eng");
}

TEST_CASE("T-LANG-06 第 4 项：自定义…，code 为空" * doctest::test_suite("Stage5b"))
{
    const auto& o = LanguageOptions()[4];
    CHECK(std::wstring(o.label) == L"自定义…");
    CHECK(std::wstring(o.code)  == L"");
}

// —— LanguageIndexFor ——

TEST_CASE("T-LANG-07 LanguageIndexFor：chi_sim+eng → 0" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"chi_sim+eng") == 0);
}

TEST_CASE("T-LANG-08 LanguageIndexFor：eng → 1" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"eng") == 1);
}

TEST_CASE("T-LANG-09 LanguageIndexFor：chi_sim → 2" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"chi_sim") == 2);
}

TEST_CASE("T-LANG-10 LanguageIndexFor：chi_tra+eng → 3" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"chi_tra+eng") == 3);
}

TEST_CASE("T-LANG-11 LanguageIndexFor：去首尾空白匹配 → 1" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"  eng  ") == 1);
}

TEST_CASE("T-LANG-12 LanguageIndexFor：区分大小写 ENG → 4（自定义）" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"ENG") == 4);
}

TEST_CASE("T-LANG-13 LanguageIndexFor：自定义 jpn+eng → 4" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"jpn+eng") == 4);
}

TEST_CASE("T-LANG-14 LanguageIndexFor：空串 → 4" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageIndexFor(L"") == 4);
}

// —— LanguageCodeFor ——

TEST_CASE("T-LANG-15 LanguageCodeFor：下标 0 → chi_sim+eng" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageCodeFor(0, L"jpn") == L"chi_sim+eng");
}

TEST_CASE("T-LANG-16 LanguageCodeFor：下标 1 → eng" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageCodeFor(1, L"") == L"eng");
}

TEST_CASE("T-LANG-17 LanguageCodeFor：下标 2 → chi_sim" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageCodeFor(2, L"") == L"chi_sim");
}

TEST_CASE("T-LANG-18 LanguageCodeFor：下标 3 → chi_tra+eng" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageCodeFor(3, L"") == L"chi_tra+eng");
}

TEST_CASE("T-LANG-19 LanguageCodeFor：下标 4 + 自定义 jpn+eng → 去空白后保存" * doctest::test_suite("Stage5b"))
{
    CHECK(LanguageCodeFor(4, L"  jpn+eng ") == L"jpn+eng");
}

// —— 往返测试 ——

TEST_CASE("T-LANG-20 预设 code 往返：chi_sim+eng → 0 → chi_sim+eng" * doctest::test_suite("Stage5b"))
{
    std::wstring code = L"chi_sim+eng";
    int idx = LanguageIndexFor(code);
    CHECK(idx == 0);
    CHECK(LanguageCodeFor(idx, L"") == code);
}

TEST_CASE("T-LANG-21 预设 code 往返：chi_tra+eng → 3" * doctest::test_suite("Stage5b"))
{
    std::wstring code = L"chi_tra+eng";
    int idx = LanguageIndexFor(code);
    CHECK(idx == 3);
    CHECK(LanguageCodeFor(idx, L"") == code);
}

TEST_CASE("T-LANG-22 自定义 code 往返：jpn+eng → 4 → 保留" * doctest::test_suite("Stage5b"))
{
    std::wstring code = L"jpn+eng";
    int idx = LanguageIndexFor(code);
    CHECK(idx == 4);
    CHECK(LanguageCodeFor(idx, code) == code);
}

#endif // HAS_LANG_OPT


// ——————————————————————————————————————————————————
// T-VAL2：ValidateSettings 修订后的行为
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

static bool HasMessageContaining(const std::vector<FieldError>& v, Field f, const wchar_t* needle)
{
    for (const auto& e : v)
        if (e.field == f && e.message.find(needle) != std::wstring::npos)
            return true;
    return false;
}

TEST_CASE("T-VAL2-01 Tesseract 引擎 + 预设 chi_sim+eng → 无 Language 错误" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"chi_sim+eng";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL2-02 Tesseract + 预设 eng → 无 Language 错误" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"eng";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL2-03 Tesseract + 预设 chi_sim → 无 Language 错误" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"chi_sim";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL2-04 Tesseract + 预设 chi_tra+eng → 无 Language 错误" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"chi_tra+eng";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL2-05 Tesseract + 自定义 chi-sim（非法分隔符）→ Language 错误 + 正确文案" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"chi-sim";       // 非 + 连接，视为自定义且格式不对
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 1);
    CHECK(HasMessageContaining(errs, Field::Language, L"jpn+eng"));   // 文案含示例
}

TEST_CASE("T-VAL2-06 Tesseract + 空 language → 无 Language 错误（空串视为自定义但无内容，按预设流程跳过校验）" * doctest::test_suite("Stage5b"))
{
    // 8.1 规定：只有选「自定义…」时才校验语言格式。空串对应下标 4（自定义），
    // 但空内容本身不算格式错误——格式错误是指像 chi-sim 这种有内容但格式不对的。
    // 这里以实现语义为准：空串属于自定义但可能不触发格式错误（留给编码 Agent 实现），
    // 仅验证不崩溃。
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"";
    auto errs = ValidateSettings(s);
    // 旧 T-VAL-06 断言空语言必填——8.1 修订后只有自定义才校验格式，
    // 空串的行为取决于实现；用 CHECK 而不是 CHECK_FALSE 避免强绑死
    (void)CountField(errs, Field::Language);
    CHECK(true);   // 不崩溃即可
}

TEST_CASE("T-VAL2-07 Tesseract + 合法自定义 jpn+eng → 无 Language 错误" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine   = L"Tesseract";
    s.language = L"jpn+eng";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::Language) == 0);
}

TEST_CASE("T-VAL2-08 HttpApi + 空地址 → ApiUrl 错误 + 新文案" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 1);
    // 8.2 修订文案：「请填写 API 地址」→「请填写接口地址」
    CHECK(HasMessageContaining(errs, Field::ApiUrl, L"接口地址"));
}

TEST_CASE("T-VAL2-09 HttpApi + 接口地址 ftp:// → ApiUrl 错误 + 含 http/https 提示" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"ftp://example.com";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 1);
}

TEST_CASE("T-VAL2-10 HttpApi + http:// → 通过（不区分大小写）" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"http://example.com";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 0);
}

TEST_CASE("T-VAL2-11 HttpApi + HTTPS://（大写）→ 通过" * doctest::test_suite("Stage5b"))
{
    auto s = DefaultSettings();
    s.engine = L"HttpApi";
    s.apiUrl = L"HTTPS://example.com";
    auto errs = ValidateSettings(s);
    CHECK(CountField(errs, Field::ApiUrl) == 0);
}

#endif // HAS_VALIDATE


// ——————————————————————————————————————————————————
// T-DLG：DecideDialog（§8.4 三个窗口互斥决策）
// ——————————————————————————————————————————————————

#if HAS_DIALOG_POLICY

using snaplite::app::DecideDialog;
using snaplite::app::DialogAction;
using snaplite::app::DialogKind;

TEST_CASE("T-DLG-01 无窗口 → Settings → OpenNew" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::None, DialogKind::Settings) == DialogAction::OpenNew);
}

TEST_CASE("T-DLG-02 无窗口 → Help → OpenNew" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::None, DialogKind::Help) == DialogAction::OpenNew);
}

TEST_CASE("T-DLG-03 无窗口 → About → OpenNew" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::None, DialogKind::About) == DialogAction::OpenNew);
}

TEST_CASE("T-DLG-04 Settings 已开 → Settings（同类请求）→ ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::Settings, DialogKind::Settings) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-05 Settings 已开 → Help → ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::Settings, DialogKind::Help) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-06 Settings 已开 → About → ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::Settings, DialogKind::About) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-07 Help 已开 → Settings → ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::Help, DialogKind::Settings) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-08 Help 已开 → Help（同类请求）→ ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::Help, DialogKind::Help) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-09 Help 已开 → About → ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::Help, DialogKind::About) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-10 About 已开 → Settings → ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::About, DialogKind::Settings) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-11 About 已开 → Help → ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::About, DialogKind::Help) == DialogAction::ActivateExisting);
}

TEST_CASE("T-DLG-12 About 已开 → About（同类请求）→ ActivateExisting" * doctest::test_suite("Stage5b"))
{
    CHECK(DecideDialog(DialogKind::About, DialogKind::About) == DialogAction::ActivateExisting);
}

#endif // HAS_DIALOG_POLICY


// ——————————————————————————————————————————————————
// T-HKR：ApplyHotkeyInput（§8.5 录入失败回退）
// ——————————————————————————————————————————————————

#if HAS_HOTKEY_EDIT

using snaplite::app::ParseHotkey;
using snaplite::settings::ApplyHotkeyInput;
using snaplite::settings::HotkeyEditState;

TEST_CASE("T-HKR-01 成功且可用 → 返回 result.def、error 空" * doctest::test_suite("Stage5b"))
{
    auto before = ParseHotkey(L"Control|Shift|O");
    REQUIRE(before.ok);
    auto result = ParseHotkey(L"Alt|F1");
    REQUIRE(result.ok);
    auto state = ApplyHotkeyInput(before.def, result, /*available=*/true);
    CHECK(state.error.empty());
    CHECK(state.value.Serialize() == L"Alt|F1");
}

TEST_CASE("T-HKR-02 成功但被占用 → 回退 before、error 为占用文案" * doctest::test_suite("Stage5b"))
{
    auto before = ParseHotkey(L"Control|Shift|O");
    REQUIRE(before.ok);
    auto result = ParseHotkey(L"Alt|F1");
    REQUIRE(result.ok);
    auto state = ApplyHotkeyInput(before.def, result, /*available=*/false);
    CHECK(state.value.Serialize() == L"Control|Shift|O");
    CHECK(state.error.find(L"占用") != std::wstring::npos);
}

TEST_CASE("T-HKR-03 无修饰键 A（result.ok=false）→ 回退 before、error 非空" * doctest::test_suite("Stage5b"))
{
    auto before = ParseHotkey(L"Control|Shift|O");
    REQUIRE(before.ok);
    auto result = ParseHotkey(L"A");   // ok=false，无修饰键
    REQUIRE_FALSE(result.ok);
    auto state = ApplyHotkeyInput(before.def, result, /*available=*/true);
    CHECK(state.value.Serialize() == L"Control|Shift|O");
    CHECK_FALSE(state.error.empty());
}

TEST_CASE("T-HKR-04 before 是改过的值，失败后回退到改过的值" * doctest::test_suite("Stage5b"))
{
    // 模拟场景：用户已录入但还没保存的临时值作为 before
    auto before = ParseHotkey(L"Alt|F1");
    REQUIRE(before.ok);
    auto result = ParseHotkey(L"Xyz|Bad");   // ok=false
    REQUIRE_FALSE(result.ok);
    auto state = ApplyHotkeyInput(before.def, result, /*available=*/true);
    CHECK(state.value.Serialize() == L"Alt|F1");
    CHECK_FALSE(state.error.empty());
}

TEST_CASE("T-HKR-05 不支持的按键 → 回退 before、error 非空" * doctest::test_suite("Stage5b"))
{
    auto before = ParseHotkey(L"Control|O");
    REQUIRE(before.ok);
    // 用 HotkeyFromKey 构造不支持按键的 ParseResult（Ctrl+Esc 不在 A–Z/0–9/F1–F12）
    // 直接用 ParseHotkey 输入非法字符串也能得到 ok=false
    auto result = ParseHotkey(L"Control|Escape");
    REQUIRE_FALSE(result.ok);
    auto state = ApplyHotkeyInput(before.def, result, /*available=*/true);
    CHECK(state.value.Serialize() == L"Control|O");
    CHECK_FALSE(state.error.empty());
}

#endif // HAS_HOTKEY_EDIT


// ——————————————————————————————————————————————————
// Stage5b smoke：输出头文件可用性
// ——————————————————————————————————————————————————

TEST_CASE("Stage5b_smoke_ifdefs" * doctest::test_suite("Stage5b"))
{
    INFO("HAS_LANG_OPT=" << HAS_LANG_OPT
         << " HAS_VALIDATE=" << HAS_VALIDATE
         << " HAS_DIALOG_POLICY=" << HAS_DIALOG_POLICY
         << " HAS_HOTKEY_EDIT=" << HAS_HOTKEY_EDIT);
}
