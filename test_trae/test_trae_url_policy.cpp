// T-URL：网址策略（接口第 9 节，纯函数）
#include <doctest/doctest.h>

#include "util/UrlPolicy.h"

using namespace snaplite::util;

TEST_SUITE("UrlPolicy") {

    // IsOpenableUrl：http/https 开头，无控制字符、无空格
    TEST_CASE("T-URL-1 valid cases") {
        CHECK(IsOpenableUrl(L"https://a.com") == true);
        CHECK(IsOpenableUrl(L"http://x.y.z/path?q=1") == true);
        CHECK(IsOpenableUrl(L"HTTPS://a.com") == true);    // 大小写不敏感
        CHECK(IsOpenableUrl(L"  http://x  ") == true);     // 去首尾空白
    }

    TEST_CASE("T-URL-2 invalid scheme") {
        CHECK(IsOpenableUrl(L"javascript:alert(1)") == false);
        CHECK(IsOpenableUrl(L"file:///c:/") == false);
        CHECK(IsOpenableUrl(L"ftp://files.com") == false);
        CHECK(IsOpenableUrl(L"mailto:a@b.com") == false);
        CHECK(IsOpenableUrl(L"data:text/html,<h1>x</h1>") == false);
    }

    TEST_CASE("T-URL-3 embedded space") {
        CHECK(IsOpenableUrl(L"http://a b") == false);
    }

    TEST_CASE("T-URL-4 control characters") {
        CHECK(IsOpenableUrl(L"http://x.com\nmalicious") == false);
        CHECK(IsOpenableUrl(L"http://x.com\ry") == false);
        CHECK(IsOpenableUrl(L"http://x.com\tq=1") == false);
    }

    TEST_CASE("T-URL-5 empty and bare") {
        CHECK(IsOpenableUrl(L"") == false);
        CHECK(IsOpenableUrl(L"   ") == false);
        CHECK(IsOpenableUrl(L"a.com") == false);
        CHECK(IsOpenableUrl(L"https:") == false);   // 只有 scheme
    }

} // TEST_SUITE
