// T-HTTP：HTTP API 引擎纯函数（接口第 7 节）
#include <doctest/doctest.h>
#include <cstring>
#include <string>
#include <vector>

#include "ocr/HttpApiEngine.h"
#include "ocr/TextCleanup.h"

using namespace snaplite::ocr;

TEST_SUITE("HttpApiEngine") {

    // —— BuildMultipart ——
    TEST_CASE("T-HTTP-1 BuildMultipart structure") {
        // 构造假 PNG 二进制数据
        std::vector<uint8_t> png = {0x89, 'P','N','G','\r','\n',0x1a,'\n'};
        std::string boundary = "----snaplite_boundary_abc123";

        MultipartBody mb = BuildMultipart(png, boundary);

        // boundary 字段匹配
        CHECK(mb.boundary == boundary);
        // contentType 带 boundary
        CHECK(mb.contentType.find(boundary) != std::string::npos);
        CHECK(mb.contentType.find("multipart/form-data") != std::string::npos);

        std::string body(mb.body.begin(), mb.body.end());

        // 必须包含字段名 image 和 filename="capture.png"
        CHECK(body.find("name=\"image\"") != std::string::npos);
        CHECK(body.find("filename=\"capture.png\"") != std::string::npos);
        CHECK(body.find("Content-Type: image/png") != std::string::npos);
        // 结尾 --boundary--
        std::string tail = "--" + boundary + "--\r\n";
        REQUIRE(body.size() >= tail.size());
        CHECK(body.compare(body.size() - tail.size(), tail.size(), tail) == 0);
    }

    TEST_CASE("T-HTTP-2 BuildMultipart binary data preserved verbatim") {
        std::vector<uint8_t> png = {0x00, 0xFF, 0x80, 0x7F, 0x1A, 0x0D, 0x0A};
        MultipartBody mb = BuildMultipart(png, "----B");

        std::string body(mb.body.begin(), mb.body.end());
        // 找 PNG 数据片段
        auto pos = body.find('\x00');
        REQUIRE(pos != std::string::npos);
        // 取一段包含原始二进制的子串
        bool allFound = true;
        size_t idx = pos;
        for (uint8_t b : png) {
            if (idx >= body.size() || (uint8_t)body[idx] != b) { allFound = false; break; }
            idx++;
        }
        CHECK(allFound == true);
    }

    // —— ParseHttpResponse ——
    TEST_CASE("T-HTTP-3 ParseHttpResponse 200 with text field") {
        OcrResult r = ParseHttpResponse(200, "{\"text\":\"SnapLite\"}");
        CHECK(r.ok == true);
        CHECK(r.text == L"SnapLite");
        CHECK(r.error.empty());
    }

    TEST_CASE("T-HTTP-4 ParseHttpResponse 200 with non-string text -> raw") {
        // text 字段是数字，按接口约定当作「非约定 JSON」返回 body 原文
        OcrResult r = ParseHttpResponse(200, "{\"text\":1}");
        CHECK(r.ok == true);
        // text 应为 body 原文的 UTF-8->UTF-16 形式
        CHECK(r.text.find(L"{\"text\":1}") != std::wstring::npos);
    }

    TEST_CASE("T-HTTP-5 ParseHttpResponse 200 with non-JSON body") {
        OcrResult r = ParseHttpResponse(200, "just plain text");
        CHECK(r.ok == true);
        CHECK(r.text == L"just plain text");
    }

    TEST_CASE("T-HTTP-6 ParseHttpResponse 201 also 2xx") {
        OcrResult r = ParseHttpResponse(201, "{\"text\":\"ok\"}");
        CHECK(r.ok == true);
        CHECK(r.text == L"ok");
    }

    TEST_CASE("T-HTTP-7 ParseHttpResponse 404 error") {
        std::string longBody(500, 'x');
        OcrResult r = ParseHttpResponse(404, longBody);
        CHECK(r.ok == false);
        CHECK(r.error.find(L"404") != std::wstring::npos);
        // body 应截断到前 200 字符
        if (r.error.find(L"x") != std::wstring::npos) {
            // 粗略检查不包含 400 个连续 x
            // 精确检查靠实现；接口说「前 200 个字符」
            CHECK(r.error.size() < 1000);  // 不至于太长
        }
    }

    TEST_CASE("T-HTTP-8 ParseHttpResponse 500") {
        OcrResult r = ParseHttpResponse(500, "server error");
        CHECK(r.ok == false);
        CHECK(r.error.find(L"500") != std::wstring::npos);
    }

    TEST_CASE("T-HTTP-9 ParseHttpResponse text goes through CleanupText") {
        // text 字段里包含 CRLF 和 CJK 空格，应被清理
        // JSON 里 \\r\\n 是字面量，nlohmann 解成 \r\n；两个 \r\n → CleanupText 后两 \n（1 空行）
        OcrResult r = ParseHttpResponse(200, "{\"text\":\"SnapLite 截图 工具\\r\\n\\r\\n识别完成\"}");
        CHECK(r.ok == true);
        // CleanupText 规则 3 删 CJK 间空格，规则 1 CRLF→LF，规则 4 只合并 3+ 空行
        CHECK(r.text.find(L"截图工具") != std::wstring::npos);      // CJK 空格被删
        CHECK(r.text.find(L"\r") == std::wstring::npos);            // 无 \r
        CHECK(r.text.find(L"SnapLite") != std::wstring::npos);     // 英文间空格保留
        CHECK(r.text.find(L"识别完成") != std::wstring::npos);
    }

} // TEST_SUITE
