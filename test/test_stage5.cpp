// 阶段 5b 单元测试：识别语言选项 / 设置校验 / 快捷键录入回退 / 窗口互斥（均为纯函数）
// 依据 doc/tasks/stage5_interfaces.md 第 8 节

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/DialogPolicy.h"
#include "settings/HotkeyEdit.h"
#include "settings/LanguageOptions.h"
#include "settings/Validate.h"

using namespace snaplite;

namespace {

bool HasError(const std::vector<settings::FieldError>& errors, settings::Field field,
              const std::wstring& message)
{
    for (const settings::FieldError& error : errors)
    {
        if (error.field == field && error.message == message)
            return true;
    }
    return false;
}

bool HasField(const std::vector<settings::FieldError>& errors, settings::Field field)
{
    for (const settings::FieldError& error : errors)
    {
        if (error.field == field)
            return true;
    }
    return false;
}

bool SameHotkey(const app::HotkeyDef& a, const app::HotkeyDef& b)
{
    return a.mods == b.mods && a.vk == b.vk;
}

} // namespace

TEST_CASE("T-LANG 选项顺序与内容")
{
    const std::vector<settings::LanguageOption>& options = settings::LanguageOptions();
    REQUIRE(options.size() == 5);

    CHECK(std::wstring(options[0].label) == L"简体中文 + 英文");
    CHECK(std::wstring(options[0].code) == L"chi_sim+eng");
    CHECK(std::wstring(options[1].label) == L"仅英文");
    CHECK(std::wstring(options[1].code) == L"eng");
    CHECK(std::wstring(options[2].label) == L"仅简体中文");
    CHECK(std::wstring(options[2].code) == L"chi_sim");
    CHECK(std::wstring(options[3].label) == L"繁体中文 + 英文");
    CHECK(std::wstring(options[3].code) == L"chi_tra+eng");
    CHECK(std::wstring(options[4].label) == L"自定义…");
    CHECK(std::wstring(options[4].code).empty());
}

TEST_CASE("T-LANG 由保存值找下标")
{
    CHECK(settings::LanguageIndexFor(L"chi_sim+eng") == 0);
    CHECK(settings::LanguageIndexFor(L"eng") == 1);
    CHECK(settings::LanguageIndexFor(L"chi_sim") == 2);
    CHECK(settings::LanguageIndexFor(L"chi_tra+eng") == 3);

    // 去首尾空白后比较
    CHECK(settings::LanguageIndexFor(L"  eng  ") == 1);
    // 区分大小写
    CHECK(settings::LanguageIndexFor(L"ENG") == 4);
    // 其他自定义代码 / 空串
    CHECK(settings::LanguageIndexFor(L"jpn+eng") == 4);
    CHECK(settings::LanguageIndexFor(L"") == 4);
}

TEST_CASE("T-LANG 由下标生成保存值")
{
    CHECK(settings::LanguageCodeFor(0, L"忽略") == L"chi_sim+eng");
    CHECK(settings::LanguageCodeFor(1, L"") == L"eng");
    CHECK(settings::LanguageCodeFor(2, L"") == L"chi_sim");
    CHECK(settings::LanguageCodeFor(3, L"") == L"chi_tra+eng");
    CHECK(settings::LanguageCodeFor(4, L"  jpn+eng ") == L"jpn+eng");
    CHECK(settings::LanguageCodeFor(4, L"") == L"");

    // 往返：0～3 保存值 → 下标 → 保存值不变
    for (int i = 0; i < 4; ++i)
    {
        const std::wstring code = settings::LanguageCodeFor(i, L"");
        CHECK(settings::LanguageIndexFor(code) == i);
        CHECK(settings::LanguageCodeFor(settings::LanguageIndexFor(code), L"") == code);
    }
}

TEST_CASE("T-VAL2 预设语言不校验")
{
    settings::Settings s;
    s.engine = L"Tesseract";

    for (const wchar_t* code : {L"chi_sim+eng", L"eng", L"chi_sim", L"chi_tra+eng", L"  eng  "})
    {
        s.language = code;
        CHECK_FALSE(HasField(settings::ValidateSettings(s), settings::Field::Language));
    }
}

TEST_CASE("T-VAL2 自定义语言格式错误")
{
    settings::Settings s;
    s.engine = L"Tesseract";
    s.language = L"chi-sim";   // 连字符不是合法分隔

    const auto errors = settings::ValidateSettings(s);
    CHECK(HasError(errors, settings::Field::Language, L"语言代码格式不正确，例如 jpn+eng"));

    // 自定义但格式正确：不报错
    s.language = L"  jpn+eng ";
    CHECK_FALSE(HasField(settings::ValidateSettings(s), settings::Field::Language));

    // 空语言视为自定义且无效
    s.language = L"";
    CHECK(HasError(settings::ValidateSettings(s), settings::Field::Language,
                   L"语言代码格式不正确，例如 jpn+eng"));
}

TEST_CASE("T-VAL2 在线识别不校验语言")
{
    settings::Settings s;
    s.engine = L"HttpApi";
    s.language = L"chi-sim";   // 非法自定义，但在线识别不校验
    s.apiUrl = L"https://example.com/ocr";

    CHECK_FALSE(HasField(settings::ValidateSettings(s), settings::Field::Language));
    CHECK_FALSE(HasField(settings::ValidateSettings(s), settings::Field::ApiUrl));
}

TEST_CASE("T-VAL2 接口地址文案与协议前缀")
{
    settings::Settings s;
    s.engine = L"HttpApi";
    s.apiUrl = L"";

    CHECK(HasError(settings::ValidateSettings(s), settings::Field::ApiUrl, L"请填写接口地址"));

    s.apiUrl = L"ftp://example.com";
    CHECK(HasError(settings::ValidateSettings(s), settings::Field::ApiUrl,
                   L"地址需以 http:// 或 https:// 开头"));

    s.apiUrl = L"HTTPS://example.com";   // 前缀不区分大小写
    CHECK_FALSE(HasField(settings::ValidateSettings(s), settings::Field::ApiUrl));

    s.apiUrl = L"  https://example.com  ";   // 去首尾空白
    CHECK_FALSE(HasField(settings::ValidateSettings(s), settings::Field::ApiUrl));
}

TEST_CASE("T-HK 录入成功采用新值")
{
    const app::HotkeyDef before = app::ParseHotkey(L"Control|Shift|O").def;
    const app::ParseResult input = app::ParseHotkey(L"Control|Shift|P");

    const settings::HotkeyEditState state = settings::ApplyHotkeyInput(before, input, true);
    CHECK(state.error.empty());
    CHECK(SameHotkey(state.value, input.def));
}

TEST_CASE("T-HK 录入组合被占用时回退")
{
    const app::HotkeyDef before = app::ParseHotkey(L"Control|Shift|O").def;
    const app::ParseResult input = app::ParseHotkey(L"Control|Shift|P");

    const settings::HotkeyEditState state = settings::ApplyHotkeyInput(before, input, false);
    CHECK(state.error == L"该快捷键已被其他程序占用，请更换");
    CHECK(SameHotkey(state.value, before));
}

TEST_CASE("T-HK 无效按键时回退")
{
    const app::HotkeyDef before = app::ParseHotkey(L"Control|Shift|O").def;
    const app::ParseResult input = settings::HotkeyFromKey(
                                       settings::KeyInput{static_cast<UINT>('A'), false, false,
                                                          false, false})
                                       .value();

    REQUIRE_FALSE(input.ok);
    const settings::HotkeyEditState state = settings::ApplyHotkeyInput(before, input, false);
    CHECK(state.error == input.error);
    CHECK(SameHotkey(state.value, before));
}

TEST_CASE("T-DLG 窗口互斥决策")
{
    using app::DialogAction;
    using app::DecideDialog;
    using app::DialogKind;

    CHECK(DecideDialog(DialogKind::None, DialogKind::Settings) == DialogAction::OpenNew);
    CHECK(DecideDialog(DialogKind::None, DialogKind::Help) == DialogAction::OpenNew);
    CHECK(DecideDialog(DialogKind::None, DialogKind::About) == DialogAction::OpenNew);

    CHECK(DecideDialog(DialogKind::Settings, DialogKind::Help) == DialogAction::ActivateExisting);
    CHECK(DecideDialog(DialogKind::Help, DialogKind::Settings) == DialogAction::ActivateExisting);
    CHECK(DecideDialog(DialogKind::Help, DialogKind::About) == DialogAction::ActivateExisting);
    CHECK(DecideDialog(DialogKind::About, DialogKind::About) == DialogAction::ActivateExisting);
}
