// T-TD：语言包管理（接口第 5 节，TessdataManager.h）
#include <doctest/doctest.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <stop_token>

#include "ocr/TessdataManager.h"
#include "util/Paths.h"

using namespace snaplite::ocr;
using namespace snaplite::paths;
namespace fs = std::filesystem;

// 假 ITessdataSource：按期望返回 true / false，并记录调用次数
class FakeTessdataSource : public ITessdataSource {
public:
    // 预设：下载 {lang} 成功（写到 path）还是失败；默认成功写 2 MB 文件
    bool ok = true;
    std::wstring failError;
    int  callCount = 0;
    std::vector<std::wstring> attemptedUrls;
    std::wstring lastPath;
    std::wstring lastLang;

    bool Download(const std::wstring& url, const std::wstring& path, std::stop_token /*st*/,
                  const ProgressFn& /*progress*/, std::wstring* error) override {
        attemptedUrls.push_back(url);
        callCount++;
        lastPath = path;
        lastLang = L"";
        // 从 url 里提取 lang 名简化后续
        // url 形如 ".../chi_sim.traineddata"
        auto slash = url.find_last_of(L'/');
        if (slash != std::wstring::npos) {
            auto name = url.substr(slash + 1);
            auto dot = name.find(L'.');
            if (dot != std::wstring::npos) lastLang = name.substr(0, dot);
        }
        if (!ok) {
            if (error) *error = failError.empty() ? L"模拟网络错误" : failError;
            return false;
        }
        // 写入 path 一个 ~2 MB 的文件（> 1 MB）
        fs::create_directories(fs::path(path).parent_path());
        std::ofstream f(path.c_str(), std::ios::binary);
        f.write(std::string(2 * 1024 * 1024, '\xAA').data(), 2 * 1024 * 1024);
        f.close();
        return true;
    }
};

// 工具：写一个指定大小的文件
static void WriteFile(const std::wstring& path, size_t bytes) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream f(path.c_str(), std::ios::binary);
    f.write(std::string(bytes, 'X').data(), bytes);
}

static std::wstring MakeTempDir() {
    auto t = fs::temp_directory_path() / fs::path("snaplite_td_" + std::to_string(getpid()));
    fs::create_directories(t);
    return t.wstring();
}

TEST_SUITE("TessdataManager") {

    // 测试 fixture：临时 AppData root，析构清理
    struct TestRoot {
        std::wstring root;
        TestRoot() {
            auto t = fs::temp_directory_path() / fs::path("snaplite_tdroot_" + std::to_string(getpid()) + "_" + std::to_string(rand()));
            fs::create_directories(t);
            root = t.wstring();
            snaplite::paths::SetAppDataRootForTest(root);
        }
        ~TestRoot() {
            snaplite::paths::ResetAppDataRootForTest();
            try { fs::remove_all(root); } catch (...) {}
        }
    };

    // —— SplitLanguages ——
    TEST_CASE("T-TD-1 SplitLanguages basic") {
        auto v = SplitLanguages(L"chi_sim+eng");
        REQUIRE(v.size() == 2);
        CHECK(v[0] == L"chi_sim");
        CHECK(v[1] == L"eng");
    }

    TEST_CASE("T-TD-2 SplitLanguages dedupe") {
        auto v = SplitLanguages(L"eng+eng");
        REQUIRE(v.size() == 1);
        CHECK(v[0] == L"eng");
    }

    TEST_CASE("T-TD-3 SplitLanguages trim whitespace") {
        auto v = SplitLanguages(L" eng + chi_sim ");
        REQUIRE(v.size() == 2);
        CHECK(v[0] == L"eng");
        CHECK(v[1] == L"chi_sim");
    }

    TEST_CASE("T-TD-4 SplitLanguages invalid -> empty") {
        // 接口规定只匹配 [a-z_]+，ENG 大写非法；chi-sim 含连字符非法；空串非法
        CHECK(SplitLanguages(L"ENG").empty());
        CHECK(SplitLanguages(L"chi-sim").empty());
        CHECK(SplitLanguages(L"").empty());
        CHECK(SplitLanguages(L"+eng").empty());   // 开头 +
        CHECK(SplitLanguages(L"eng+").empty());   // 结尾 +
    }

    // —— IsValidTraineddata：文件存在且 > 1 MB ——
    TEST_CASE("T-TD-5 IsValidTraineddata 1MB boundary") {
        fs::path tmp = fs::temp_directory_path() / fs::path("snaplite_td_boundary_" + std::to_string(getpid()));
        fs::create_directories(tmp);
        fs::path p1 = tmp / "a.dat";
        fs::path p2 = tmp / "b.dat";
        fs::path p3 = tmp / "c.dat";

        WriteFile(p1.wstring(), 1048575);       // 1 MB − 1
        WriteFile(p2.wstring(), 1048577);       // 1 MB + 1（严格大于才算有效）
        WriteFile(p3.wstring(), 2000000);       // 2 MB

        CHECK(IsValidTraineddata(p1.wstring()) == false);
        CHECK(IsValidTraineddata(p2.wstring()) == true);
        CHECK(IsValidTraineddata(p3.wstring()) == true);

        // 不存在
        CHECK(IsValidTraineddata((tmp / "nonexistent.dat").wstring()) == false);
    }

    // —— EnsureTessdata：已存在不下载 ——
    TEST_CASE("T-TD-6 EnsureTessdata already present -> no download") {
        TestRoot root;
        // GetTessdataDir() 在注入后返回 <root>\SnapLite\tessdata
        std::wstring tessdata = snaplite::paths::GetTessdataDir();
        fs::create_directories(fs::path(tessdata));
        WriteFile((fs::path(tessdata) / "eng.traineddata").wstring(), 2 * 1024 * 1024);

        FakeTessdataSource src;
        std::wstring dir, err;
        std::stop_token st;

        bool ok = EnsureTessdata(L"eng", src, st, [](const Progress&){}, &dir, &err);
        CHECK(ok == true);
        CHECK(src.callCount == 0);   // 没下载
    }

    // —— EnsureTessdata：缺失时先试第 1 个 URL，失败再试第 2 个 ——
    TEST_CASE("T-TD-7 EnsureTessdata fallback URL") {
        TestRoot root;   // 干净的 tessdata 目录，无 chi_sim

        FakeTessdataSource src;
        src.ok = false;                 // 全部失败
        src.failError = L"模拟网络错误";

        std::wstring dir, err;
        std::stop_token st;

        bool ok = EnsureTessdata(L"chi_sim", src, st, [](const Progress&){}, &dir, &err);
        CHECK(ok == false);
        CHECK(src.callCount >= 2);
        CHECK(err.find(L"语言包下载失败") != std::wstring::npos);
        bool hasManual = err.find(L"手动") != std::wstring::npos;
        bool hasPlace  = err.find(L"放置") != std::wstring::npos;
        bool hasHint   = hasManual || hasPlace;
        CHECK(hasHint);
    }

    // —— EnsureTessdata：下载结果 < 1 MB 视为失败，.part 被删 ——
    TEST_CASE("T-TD-8 download too small -> .part deleted") {
        TestRoot root;   // 干净目录

        class SmallFileSource : public FakeTessdataSource {
        public:
            bool Download(const std::wstring& /*url*/, const std::wstring& path, std::stop_token /*st*/,
                          const ProgressFn& /*progress*/, std::wstring* /*error*/) override {
                callCount++;   // 记一次调用
                fs::create_directories(fs::path(path).parent_path());
                std::ofstream f(path.c_str(), std::ios::binary);
                f.write(std::string(500 * 1024, 'x').data(), 500 * 1024);
                return true;
            }
        };

        SmallFileSource src;
        std::wstring dir, err;
        std::stop_token st;
        bool ok = EnsureTessdata(L"chi_sim", src, st, [](const Progress&){}, &dir, &err);
        CHECK(ok == false);
        CHECK(src.callCount >= 1);
        CHECK(err.size() > 0);
        // .part 应该被删掉
        std::wstring tessdata = snaplite::paths::GetTessdataDir();
        CHECK(fs::exists(fs::path(tessdata) / "chi_sim.traineddata.part") == false);
    }

    // —— EnsureTessdata：stop_token 已停止时立即返回 ——
    TEST_CASE("T-TD-9 stop_token stops EnsureTessdata") {
        TestRoot root;   // 无文件，会尝试下载

        FakeTessdataSource src;
        std::wstring dir, err;
        std::stop_source ss;
        ss.request_stop();
        CHECK(EnsureTessdata(L"chi_sim", src, ss.get_token(), [](const Progress&){}, &dir, &err) == false);
    }

    // —— SplitLanguages 多值 ——
    TEST_CASE("T-TD-10 SplitLanguages 3 entries") {
        auto v = SplitLanguages(L"eng+chi_sim+jpn");
        REQUIRE(v.size() == 3);
        CHECK(v[0] == L"eng");
        CHECK(v[1] == L"chi_sim");
        CHECK(v[2] == L"jpn");
    }

    // cleanup temp dirs
    struct Cleanup {
        ~Cleanup() {
            try {
                for (auto& p : {
                    fs::temp_directory_path() / fs::path("snaplite_td_boundary_" + std::to_string(getpid())),
                    fs::temp_directory_path() / fs::path("snaplite_td_present_" + std::to_string(getpid())),
                    fs::temp_directory_path() / fs::path("snaplite_td_fb_" + std::to_string(getpid())),
                }) {
                    if (fs::exists(p)) fs::remove_all(p);
                }
            } catch (...) {}
        }
    } _cleanup;

} // TEST_SUITE
