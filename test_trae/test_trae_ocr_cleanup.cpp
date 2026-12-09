// T-CLN：文字整理（接口第 3 节，PROJECT 5.6）
// 5 条规则逐条验证
#include <doctest/doctest.h>
#include <string>

// 假设头文件在 src/ocr/TextCleanup.h
#include "ocr/TextCleanup.h"

using namespace snaplite::ocr;

TEST_SUITE("OcrTextCleanup") {

    // —— 规则 1：\r\n、\r → \n ——
    TEST_CASE("T-CLN-1 CRLF and CR normalized to LF") {
        CHECK(CleanupText(L"a\r\nb") == L"a\nb");
        CHECK(CleanupText(L"a\rb")   == L"a\nb");
        CHECK(CleanupText(L"a\r\nb\rc\r\nd") == L"a\nb\nc\nd");
        // 已全是 \n 的不变
        CHECK(CleanupText(L"a\nb\nc") == L"a\nb\nc");
    }

    // —— 规则 2：每行去掉行尾空白 ——
    TEST_CASE("T-CLN-2 trailing whitespace removed per line") {
        CHECK(CleanupText(L"hello   \nworld") == L"hello\nworld");
        CHECK(CleanupText(L"hello\t\nworld") == L"hello\nworld");
        // 全角空格 U+3000 也是行尾空白
        CHECK(CleanupText(L"hello\u3000\nworld") == L"hello\nworld");
        // 中间空格保留
        CHECK(CleanupText(L"hello world") == L"hello world");
    }

    // —— 规则 3：CJK 之间空白删除，其它保留 ——
    TEST_CASE("T-CLN-3 whitespace between CJK removed") {
        // 纯 CJK 之间的空格
        CHECK(CleanupText(L"截图 工具") == L"截图工具");
        // 中英混排（接口示例）
        CHECK(CleanupText(L"SnapLite 截图 工具") == L"SnapLite 截图工具");
        // 英文之间的空格保留
        CHECK(CleanupText(L"hello world foo") == L"hello world foo");
        // CJK 与英文之间的空格保留
        CHECK(CleanupText(L"用 OCR 识别") == L"用 OCR 识别");
    }

    // 规则 3 边界：CJK 范围 ——
    TEST_CASE("T-CLN-3b CJK boundary characters") {
        // U+4E00 是 CJK 起始（一）
        CHECK(CleanupText(L"\u4E00 \u4E00") == L"\u4E00\u4E00");
        // U+4DFF 不是 CJK（上一个块的末尾），与 U+4E00 之间的空格保留
        CHECK(CleanupText(L"\u4DFF \u4E00").find(L" ") != std::wstring::npos);
        // U+9FFF 是 CJK 末尾
        CHECK(CleanupText(L"\u9FFF \u4E00") == L"\u9FFF\u4E00");
        // U+FFEF 是 CJK 兼容形式，与汉字间空格删除
        CHECK(CleanupText(L"\u4E00 \uFFEF") == L"\u4E00\uFFEF");
    }

    // —— 规则 4：3 个及以上空行合并为 1 个 ——
    TEST_CASE("T-CLN-4 collapse 3+ blank lines to 1") {
        CHECK(CleanupText(L"a\n\n\n\nb") == L"a\n\nb");          // 3 空行 → 1
        CHECK(CleanupText(L"a\n\n\n\n\nb") == L"a\n\nb");        // 4 空行 → 1
        CHECK(CleanupText(L"a\n\nb") == L"a\n\nb");              // 2 空行不变
        CHECK(CleanupText(L"a\n\n\n\n\n\n\nb") == L"a\n\nb");    // 6 空行 → 1
    }

    // —— 规则 5：去掉开头和结尾的空行 ——
    TEST_CASE("T-CLN-5 trim leading and trailing blank lines") {
        CHECK(CleanupText(L"\n\nhello\n\n") == L"hello");
        CHECK(CleanupText(L"\n\n\nhello\nworld\n\n\n\n") == L"hello\nworld");
        // 空串
        CHECK(CleanupText(L"") == L"");
        // 全空白
        CHECK(CleanupText(L"   \n\t\n") == L"");
    }

    // —— 组合场景 ——
    TEST_CASE("T-CLN-6 combined rules") {
        const wchar_t* input =
            L"\r\n  \r\n"                     // 开头空行
            L"SnapLite 截图 工具  \r\n"       // CRLF + 行尾空白
            L"\r\n"                           // 空行
            L"\r\n"
            L"\r\n"                           // 3 连空 → 合并
            L"用 OCR 识别 文字  \n"           // 行尾空白
            L"\n\n";                          // 结尾空行
        const wchar_t* expected =
            L"SnapLite 截图工具\n"
            L"\n"
            L"用 OCR 识别文字";
        CHECK(CleanupText(input) == expected);
    }

} // TEST_SUITE
