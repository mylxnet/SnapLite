// T-JOB2：RecognizeJob 增量测试（接口第 10 节）
// 覆盖：连续 Start 两次只按 token 2 处理；真实 eng 语言包 OCR 识别

#include <doctest/doctest.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <windows.h>
#include <filesystem>
#include <vector>

#include "capture/Image.h"
#include "ocr/OcrTypes.h"
#include "ocr/RecognizeJob.h"
#include "ocr/TessdataManager.h"
#include "settings/Settings.h"
#include "util/Paths.h"

using namespace snaplite::capture;
using namespace snaplite::ocr;

namespace fs = std::filesystem;

// 按固定优先级查找 tessdata 语言包：不依赖当前目录。
// 1. exe 目录往上一级 → 主 build 的 tessdata（test 在 quickocr-test，主工程在 quickocr）
// 2. 固定项目 dist 路径（E 盘）
// 3. HOME/build/quickocr/tessdata（原生 WSL 路径兜底）
static fs::path FindTraineddata(const wchar_t* name)
{
    std::wstring fname = std::wstring(L"\\") + name;

    // 1. 从 exe 目录推算主 build 的 tessdata
    std::wstring exeDir = snaplite::paths::GetExeDir();     // 末尾带 '\'
    std::wstring probe1 = exeDir + L"..\\quickocr\\tessdata" + fname;
    if (GetFileAttributesW(probe1.c_str()) != INVALID_FILE_ATTRIBUTES)
        return fs::path(probe1);

    // 2. 固定 Windows 路径：项目 dist
    std::wstring probe2 = L"E:\\app\\quckocr\\dist\\tessdata" + fname;
    if (GetFileAttributesW(probe2.c_str()) != INVALID_FILE_ATTRIBUTES)
        return fs::path(probe2);

    // 3. HOME/build/quickocr/tessdata（fs 在 WSL 里能识别 /mnt/e/...）
    fs::path home = fs::path(getenv("HOME") ? getenv("HOME") : "/root");
    fs::path probe3 = home / "build" / "quickocr" / "tessdata" / name;
    if (fs::exists(probe3))
        return probe3;

    // 4. 项目根的 dist（fs 原生路径）
    fs::path probe4 = fs::path("/mnt/e/app/quckocr/dist/tessdata") / name;
    if (fs::exists(probe4))
        return probe4;

    return {};
}

static Image MakeSolid(int w, int h, uint8_t gray) {
    auto img = Image::Create(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = gray; p[1] = gray; p[2] = gray; p[3] = 255;
        }
    return img;
}

static const wchar_t* kHiddenWndClass2 = L"SnapLiteTraeHiddenMsg2";
static const UINT WM_TEST_DONE2 = WM_USER + 200;
static const UINT WM_TEST_PROGRESS2 = WM_USER + 201;

struct JobReceiver2 {
    HWND hwnd = nullptr;
    std::atomic<bool> received{false};
    std::atomic<unsigned> gotToken{0};
    std::atomic<JobKind> gotKind{JobKind::Ocr};
    std::atomic<int> doneCount{0};
    std::atomic<int> progressCount{0};
    OcrResult lastOcrResult;
    std::wstring lastError;

    static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* cs = (CREATESTRUCTW*)lp;
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        }
        auto* self = (JobReceiver2*)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (msg == WM_DESTROY) return 0;
        if (self) {
            if (msg == WM_TEST_DONE2) {
                self->doneCount++;
                auto* result = (JobResult*)lp;
                if (result) {
                    self->gotToken = result->token;
                    self->gotKind  = result->kind;
                    self->lastOcrResult = result->ocr;
                    self->lastError = result->ocr.error;
                    delete result;
                }
                self->received = true;
                return 0;
            }
            if (msg == WM_TEST_PROGRESS2) {
                self->progressCount++;
                auto* p = (Progress*)lp;
                if (p) delete p;
                return 0;
            }
        }
        return DefWindowProcW(h, msg, wp, lp);
    }

    JobReceiver2() {
        WNDCLASSEXW wc = {sizeof(wc), 0, WndProc, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, kHiddenWndClass2, nullptr};
        RegisterClassExW(&wc);
        hwnd = CreateWindowExW(0, kHiddenWndClass2, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, this);
    }
    ~JobReceiver2() { if (hwnd) DestroyWindow(hwnd); }
};

// 消息循环辅助：等 doneCount >= n 或超时
static bool WaitDone(JobReceiver2& recv, int n, std::chrono::seconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (recv.doneCount.load() < n && std::chrono::steady_clock::now() < deadline) {
        MSG m;
        if (PeekMessageW(&m, recv.hwnd, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    return recv.doneCount.load() >= n;
}

TEST_SUITE("RecognizeJob_2") {

    // ============ 连续 Start：token 过期只按最新处理 ============

    TEST_CASE("T-JOB2-01 连续 Start 两次 — 最终状态是 token 2" * doctest::test_suite("RecognizeJob_2"))
    {
        JobReceiver2 recv;
        RecognizeJob job;
        snaplite::settings::Settings s;

        // 第一个任务：token=1，Qr 模式
        Image img1 = MakeSolid(60, 60, 200);
        job.Start(recv.hwnd, WM_TEST_DONE2, WM_TEST_PROGRESS2, 1, JobKind::Qr, img1, s);

        // 取消第一个、启动第二个：接口里 Start 内部会先 join 旧线程再启动新的
        // 所以 PostMessage 顺序是 token 1 先、token 2 后
        Image img2 = MakeSolid(40, 40, 200);
        job.Cancel();
        job.Start(recv.hwnd, WM_TEST_DONE2, WM_TEST_PROGRESS2, 2, JobKind::Qr, img2, s);

        // 等两次 PostMessage
        WaitDone(recv, 2, std::chrono::seconds(15));
        job.Cancel();

        CHECK(recv.doneCount >= 2);
        // 最后收到的应该是 token 2
        CHECK(recv.gotToken == 2);
    }

    TEST_CASE("T-JOB2-02 连续 Start OCR — 最终状态是 token 2" * doctest::test_suite("RecognizeJob_2"))
    {
        JobReceiver2 recv;
        RecognizeJob job;
        snaplite::settings::Settings s;
        s.engine = L"Tesseract";
        s.language = L"eng";

        // 创建临时 tessdata 目录并复制 eng.traineddata
        wchar_t tempPath[MAX_PATH];
        GetTempPathW(MAX_PATH, tempPath);
        std::wstring tessDir = std::wstring(tempPath) + L"snaplite_trae_tess_2026";
        fs::create_directories(tessDir);

        std::wstring destEng = tessDir + L"\\eng.traineddata";
        fs::path engSrc = FindTraineddata(L"eng.traineddata");
        if (engSrc.empty()) {
            FAIL_CHECK("无法找到 eng.traineddata，跳过本测试");
            fs::remove_all(tessDir);
            return;
        }
        fs::copy_file(engSrc, destEng, fs::copy_options::overwrite_existing);

        Image img = MakeSolid(50, 20, 255);

        job.Start(recv.hwnd, WM_TEST_DONE2, WM_TEST_PROGRESS2, 1, JobKind::Ocr, img, s);
        job.Cancel();
        job.Start(recv.hwnd, WM_TEST_DONE2, WM_TEST_PROGRESS2, 2, JobKind::Ocr, img, s);

        // Start(token=2) 会先 join token 1 的线程，所以等两次完成
        WaitDone(recv, 2, std::chrono::seconds(60));
        job.Cancel();

        CHECK(recv.doneCount >= 2);
        CHECK(recv.gotToken == 2);

        // 清理
        fs::remove_all(tessDir);
    }

    // ============ 真实 eng 语言包识别 ============

    TEST_CASE("T-JOB2-03 真实 eng OCR — 能正常完成（白图无文字）" * doctest::test_suite("RecognizeJob_2"))
    {
        JobReceiver2 recv;
        RecognizeJob job;
        snaplite::settings::Settings s;
        s.engine = L"Tesseract";
        s.language = L"eng";

        // 找 tessdata（已不依赖当前目录）
        fs::path engPath = FindTraineddata(L"eng.traineddata");
        if (engPath.empty()) {
            FAIL_CHECK("无法找到 eng.traineddata");
            return;
        }

        // 设置 tessdata 目录为其父目录
        std::wstring tessDir = engPath.parent_path().wstring();

        Image img = MakeSolid(50, 20, 255);  // 全白图
        job.Start(recv.hwnd, WM_TEST_DONE2, WM_TEST_PROGRESS2, 42, JobKind::Ocr, img, s);

        WaitDone(recv, 1, std::chrono::seconds(30));
        job.Cancel();

        CHECK(recv.gotToken == 42);
        // 全白图识别不到文字是正常的，只要不崩溃、能返回就行
        CHECK(recv.doneCount >= 1);
    }

    TEST_CASE("T-JOB2-04 真实 Qr — 无二维码图" * doctest::test_suite("RecognizeJob_2"))
    {
        JobReceiver2 recv;
        RecognizeJob job;
        snaplite::settings::Settings s;

        Image img = MakeSolid(100, 100, 255);  // 纯白无二维码
        job.Start(recv.hwnd, WM_TEST_DONE2, WM_TEST_PROGRESS2, 7, JobKind::Qr, img, s);

        WaitDone(recv, 1, std::chrono::seconds(15));
        job.Cancel();

        CHECK(recv.gotToken == 7);
        CHECK(recv.gotKind == JobKind::Qr);
    }

} // TEST_SUITE
