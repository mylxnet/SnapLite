#pragma once

#include <windows.h>

#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "capture/Image.h"
#include "ocr/IOcrEngine.h"
#include "ocr/OcrTypes.h"
#include "qr/QrDecoder.h"
#include "settings/Settings.h"

namespace snaplite::ocr {

class ITessdataSource;

enum class JobKind { Ocr, Qr };

struct JobResult {
    unsigned token = 0;
    JobKind kind = JobKind::Ocr;
    OcrResult ocr;                   // kind == Ocr 时有效；取消时 error = L"已取消"
    std::vector<qr::QrItem> qr;      // kind == Qr 时有效
};

// 后台识别任务：完成后 PostMessage(hwnd, msgDone, 0, (LPARAM)new JobResult)；
// 进度用 PostMessage(hwnd, msgProgress, 0, (LPARAM)new Progress)。
// 接收方负责 delete；hwnd 已销毁（PostMessage 失败）时由 job 自己 delete。
class RecognizeJob {
public:
    RecognizeJob() = default;
    ~RecognizeJob();

    RecognizeJob(const RecognizeJob&) = delete;
    RecognizeJob& operator=(const RecognizeJob&) = delete;

    void Start(HWND hwnd, UINT msgDone, UINT msgProgress, unsigned token, JobKind kind,
               capture::Image img, const settings::Settings& s, ITessdataSource* src = nullptr);

    // 请求停止；线程在析构时 join
    void Cancel();

private:
    void Run(std::stop_token st);
    void PostProgress(const Progress& progress);

    HWND hwnd_ = nullptr;
    UINT msgDone_ = 0;
    UINT msgProgress_ = 0;
    unsigned token_ = 0;
    JobKind kind_ = JobKind::Ocr;
    capture::Image image_;
    settings::Settings settings_;
    ITessdataSource* source_ = nullptr;
    std::jthread worker_;
};

} // namespace snaplite::ocr
