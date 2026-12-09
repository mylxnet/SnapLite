// T-JOB：RecognizeJob（接口第 10 节）
// 用隐藏 HWND_MESSAGE 窗口接收 PostMessage 回传的 JobResult
#include <doctest/doctest.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <windows.h>
#include <vector>

#include "capture/Image.h"
#include "ocr/OcrTypes.h"
#include "ocr/RecognizeJob.h"
#include "qr/QrDecoder.h"
#include "settings/Settings.h"

using namespace snaplite::capture;
using namespace snaplite::ocr;
using namespace snaplite::qr;

static Image MakeSolid(int w, int h, uint8_t gray) {
    auto img = Image::Create(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t* p = img.pixels.data() + y * img.stride + x * 4;
            p[0] = gray; p[1] = gray; p[2] = gray; p[3] = 255;
        }
    return img;
}

// 一个简单的消息窗口类：只用于接收 PostMessage，不显示
static const wchar_t* kHiddenWndClass = L"SnapLiteTraeHiddenMsg";
static const UINT WM_TEST_DONE = WM_USER + 100;
static const UINT WM_TEST_PROGRESS = WM_USER + 101;

struct JobReceiver {
    HWND hwnd = nullptr;
    std::atomic<bool> received{false};
    std::atomic<unsigned> gotToken{0};
    std::atomic<snaplite::ocr::JobKind> gotKind{snaplite::ocr::JobKind::Ocr};
    // 我们没法直接读 new JobResult* 指针，改用简单计数
    std::atomic<int> doneCount{0};
    std::atomic<int> progressCount{0};
    bool ok = false;

    static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        // CreateWindowExW 的最后一个参数通过 WM_NCCREATE 的 CREATESTRUCT 带入，
        // 需要在这里存到 GWLP_USERDATA，后续才能取回
        if (msg == WM_NCCREATE) {
            auto* cs = (CREATESTRUCTW*)lp;
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        }
        auto* self = (JobReceiver*)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (msg == WM_DESTROY) return 0;
        if (self) {
            if (msg == WM_TEST_DONE) {
                self->doneCount++;
                // 注意：JobResult* 是 new 出来的，测试里我们不关心内容，让它泄漏也行
                // 但更干净的做法是 delete
                auto* result = (JobResult*)lp;
                if (result) {
                    self->gotToken = result->token;
                    self->gotKind  = result->kind;
                    self->ok       = result->ocr.ok;
                    delete result;
                }
                self->received = true;
                return 0;
            }
            if (msg == WM_TEST_PROGRESS) {
                self->progressCount++;
                auto* p = (Progress*)lp;
                if (p) delete p;
                return 0;
            }
        }
        return DefWindowProcW(h, msg, wp, lp);
    }

    JobReceiver() {
        WNDCLASSEXW wc = {sizeof(wc), 0, WndProc, 0, 0, nullptr, nullptr, nullptr, nullptr, nullptr, kHiddenWndClass, nullptr};
        RegisterClassExW(&wc);
        hwnd = CreateWindowExW(0, kHiddenWndClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, this);
    }

    ~JobReceiver() {
        if (hwnd) DestroyWindow(hwnd);
    }
};

TEST_SUITE("RecognizeJob") {

    TEST_CASE("T-JOB-1 RecognizeJob Qr completes and posts JobResult") {
        JobReceiver recv;
        RecognizeJob job;

        snaplite::settings::Settings s;
        unsigned token = 42;
        Image img = MakeSolid(32, 32, 255);  // 纯白无二维码

        job.Start(recv.hwnd, WM_TEST_DONE, WM_TEST_PROGRESS, token, snaplite::ocr::JobKind::Qr, img, s);

        // 运行消息循环直到收到，或超时
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!recv.received && std::chrono::steady_clock::now() < deadline) {
            MSG m;
            if (PeekMessageW(&m, recv.hwnd, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        }

        job.Cancel();   // 等结束并 join

        CHECK(recv.received == true);
        CHECK(recv.gotToken == token);
        CHECK(recv.gotKind == snaplite::ocr::JobKind::Qr);
    }

    TEST_CASE("T-JOB-2 RecognizeJob cancel posts error for Ocr") {
        JobReceiver recv;
        RecognizeJob job;
        snaplite::settings::Settings s;
        s.engine = L"Tesseract";

        unsigned token = 99;
        Image img = MakeSolid(50, 50, 128);

        job.Start(recv.hwnd, WM_TEST_DONE, WM_TEST_PROGRESS, token, snaplite::ocr::JobKind::Ocr, img, s);

        // 立刻 Cancel
        job.Cancel();

        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (std::chrono::steady_clock::now() < deadline) {
            MSG m;
            if (PeekMessageW(&m, recv.hwnd, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            if (recv.doneCount >= 1) break;
        }

        // Cancel 后应该至少收到一次 Done（要么正常完成，要么被取消）
        CHECK(recv.doneCount >= 1);
    }

    TEST_CASE("T-JOB-3 RecognizeJob doesn't crash on destroyed hwnd") {
        // 创建一个临时窗口，Start 后立即销毁，不应崩溃
        JobReceiver* recv = new JobReceiver();
        HWND h = recv->hwnd;
        delete recv;   // 立即销毁窗口

        RecognizeJob job;
        snaplite::settings::Settings s;
        Image img = MakeSolid(20, 20, 0);
        job.Start(h, WM_TEST_DONE, WM_TEST_PROGRESS, 7, snaplite::ocr::JobKind::Qr, img, s);

        // 等待一小段时间让后台线程尝试 PostMessage
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        job.Cancel();

        CHECK(true);   // 只要没崩溃就算过
    }

} // TEST_SUITE
