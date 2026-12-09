// 阶段 3b 测试 —— 样式记忆：FromSettings / ToSettings（T-MEM）
// 依据：doc/tasks/stage3b_interfaces.md 第 12 节
// 覆盖：FromSettings / ToSettings 往返；非法颜色 / 越界档位 / 未知 mosaicMode 经 Sanitize 回退；
//       L"box" ↔ Box；L"brush" ↔ Brush

#include <doctest/doctest.h>

#include "annotate/Style.h"
#include "settings/Settings.h"

using namespace snaplite::annotate;
using namespace snaplite::settings;

// ============ FromSettings ============

TEST_CASE("T-MEM-01 FromSettings —— 默认设置 → 默认样式" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;  // 全默认：annotateColor=0xE53935, annotateThickness=1, annotateFontSize=1, mosaicMode=L"brush"
    StyleState out = FromSettings(s);
    CHECK(out.color == 0xE53935);
    CHECK(out.thickness == 1);
    CHECK(out.fontSize == 1);
    CHECK(out.mosaic == MosaicMode::Brush);
}

TEST_CASE("T-MEM-02 FromSettings —— 全部合法值" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.annotateColor = kPalette[3];      // 蓝
    s.annotateThickness = 2;
    s.annotateFontSize = 0;
    s.mosaicMode = L"box";

    StyleState out = FromSettings(s);
    CHECK(out.color == kPalette[3]);
    CHECK(out.thickness == 2);
    CHECK(out.fontSize == 0);
    CHECK(out.mosaic == MosaicMode::Box);
}

TEST_CASE("T-MEM-03 FromSettings —— 非调色板颜色回退默认" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.annotateColor = 0xABCDEF;  // 不在 kPalette
    StyleState out = FromSettings(s);
    CHECK(out.color == 0xE53935);  // 回退默认红
}

TEST_CASE("T-MEM-04 FromSettings —— thickness 越界回退 1" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.annotateThickness = 5;
    StyleState out = FromSettings(s);
    CHECK(out.thickness == 1);

    s.annotateThickness = -1;
    out = FromSettings(s);
    CHECK(out.thickness == 1);
}

TEST_CASE("T-MEM-05 FromSettings —— fontSize 越界回退 1" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.annotateFontSize = 10;
    StyleState out = FromSettings(s);
    CHECK(out.fontSize == 1);

    s.annotateFontSize = -3;
    out = FromSettings(s);
    CHECK(out.fontSize == 1);
}

TEST_CASE("T-MEM-06 FromSettings —— mosaicMode=L\"box\" → Box" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.mosaicMode = L"box";
    StyleState out = FromSettings(s);
    CHECK(out.mosaic == MosaicMode::Box);
}

TEST_CASE("T-MEM-07 FromSettings —— mosaicMode=L\"brush\" → Brush" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.mosaicMode = L"brush";
    StyleState out = FromSettings(s);
    CHECK(out.mosaic == MosaicMode::Brush);
}

TEST_CASE("T-MEM-08 FromSettings —— 未知 mosaicMode 回退 Brush" * doctest::test_suite("StyleMem::FromSettings"))
{
    Settings s;
    s.mosaicMode = L"unknown";
    StyleState out = FromSettings(s);
    CHECK(out.mosaic == MosaicMode::Brush);

    s.mosaicMode = L"";
    out = FromSettings(s);
    CHECK(out.mosaic == MosaicMode::Brush);
}

// ============ ToSettings ============

TEST_CASE("T-MEM-09 ToSettings —— 默认样式 → 默认设置字段" * doctest::test_suite("StyleMem::ToSettings"))
{
    StyleState ss;
    Settings s;
    s.annotateColor = 0;
    s.annotateThickness = -1;
    s.annotateFontSize = -1;
    s.mosaicMode = L"garbage";

    ToSettings(ss, s);
    CHECK(s.annotateColor == 0xE53935);
    CHECK(s.annotateThickness == 1);
    CHECK(s.annotateFontSize == 1);
    CHECK(s.mosaicMode == L"brush");
}

TEST_CASE("T-MEM-10 ToSettings —— Box → L\"box\"" * doctest::test_suite("StyleMem::ToSettings"))
{
    StyleState ss;
    ss.mosaic = MosaicMode::Box;
    Settings s;
    ToSettings(ss, s);
    CHECK(s.mosaicMode == L"box");
}

TEST_CASE("T-MEM-11 ToSettings —— Brush → L\"brush\"" * doctest::test_suite("StyleMem::ToSettings"))
{
    StyleState ss;
    ss.mosaic = MosaicMode::Brush;
    Settings s;
    ToSettings(ss, s);
    CHECK(s.mosaicMode == L"brush");
}

// ============ 往返（Round-trip） ============

TEST_CASE("T-MEM-12 往返 —— 合法值 ToSettings → FromSettings 一致" * doctest::test_suite("StyleMem::RoundTrip"))
{
    StyleState original;
    original.color = kPalette[4];     // 黑
    original.thickness = 0;
    original.fontSize = 2;
    original.mosaic = MosaicMode::Box;

    Settings s;
    ToSettings(original, s);

    StyleState roundtrip = FromSettings(s);
    CHECK(roundtrip.color == original.color);
    CHECK(roundtrip.thickness == original.thickness);
    CHECK(roundtrip.fontSize == original.fontSize);
    CHECK(roundtrip.mosaic == original.mosaic);
}

TEST_CASE("T-MEM-13 往返 —— Sanitize 后再往返一致" * doctest::test_suite("StyleMem::RoundTrip"))
{
    // 先非法 → Sanitize → ToSettings → FromSettings 应该稳定
    StyleState bad;
    bad.color = 0xDEADBEEF;
    bad.thickness = 99;
    bad.fontSize = -5;
    bad.mosaic = MosaicMode::Brush;

    StyleState sanitized = Sanitize(bad);
    Settings s;
    ToSettings(sanitized, s);
    StyleState rt = FromSettings(s);

    CHECK(rt.color == sanitized.color);
    CHECK(rt.thickness == sanitized.thickness);
    CHECK(rt.fontSize == sanitized.fontSize);
    CHECK(rt.mosaic == sanitized.mosaic);
}

TEST_CASE("T-MEM-14 ToSettings —— 只修改样式相关字段" * doctest::test_suite("StyleMem::ToSettings"))
{
    Settings s;
    s.hotkey = L"Alt|F1";
    s.engine = L"HttpApi";
    s.language = L"eng";
    s.apiUrl = L"https://example.com";
    s.apiHeaderName = L"X-Auth";
    s.apiHeaderValue = L"token123";
    s.runAtStartup = true;

    StyleState ss;
    ToSettings(ss, s);

    // 样式相关字段已更新
    CHECK(s.annotateColor == 0xE53935);
    CHECK(s.annotateThickness == 1);
    CHECK(s.annotateFontSize == 1);
    CHECK(s.mosaicMode == L"brush");

    // 其他字段保持不变
    CHECK(s.hotkey == L"Alt|F1");
    CHECK(s.engine == L"HttpApi");
    CHECK(s.language == L"eng");
    CHECK(s.apiUrl == L"https://example.com");
    CHECK(s.apiHeaderName == L"X-Auth");
    CHECK(s.apiHeaderValue == L"token123");
    CHECK(s.runAtStartup == true);
}
