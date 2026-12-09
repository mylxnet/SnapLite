#include "ocr/RecognizeJob.h"

#include "ocr/TessdataManager.h"

namespace snaplite::ocr {

RecognizeJob::~RecognizeJob()
{
    if (worker_.joinable())
    {
        worker_.request_stop();
        worker_.join(); // 析构时等待线程结束
    }
}

void RecognizeJob::Start(HWND hwnd, UINT msgDone, UINT msgProgress, unsigned token, JobKind kind,
                         capture::Image img, const settings::Settings& s, ITessdataSource* src)
{
    // 已有任务先停下并回收，避免多个线程同时写成员
    if (worker_.joinable())
    {
        worker_.request_stop();
        worker_.join();
    }

    hwnd_ = hwnd;
    msgDone_ = msgDone;
    msgProgress_ = msgProgress;
    token_ = token;
    kind_ = kind;
    image_ = std::move(img);
    settings_ = s;
    source_ = src;

    worker_ = std::jthread([this](std::stop_token st) { Run(st); });
}

void RecognizeJob::Cancel()
{
    if (worker_.joinable())
        worker_.request_stop();
}

void RecognizeJob::PostProgress(const Progress& progress)
{
    auto* copy = new Progress(progress);
    // WPARAM 带 token，接收方可据此丢弃过期任务的进度（接口只约定了 LPARAM）
    if (!PostMessageW(hwnd_, msgProgress_, static_cast<WPARAM>(token_), reinterpret_cast<LPARAM>(copy)))
        delete copy; // 窗口已销毁，没人接收
}

void RecognizeJob::Run(std::stop_token st)
{
    auto* result = new JobResult();
    result->token = token_;
    result->kind = kind_;

    if (st.stop_requested())
    {
        result->ocr.ok = false;
        result->ocr.error = L"已取消";
    }
    else if (kind_ == JobKind::Ocr)
    {
        const ProgressFn progress = [this](const Progress& p) { PostProgress(p); };
        auto engine = CreateEngine(settings_, source_);
        if (!engine)
        {
            result->ocr.ok = false;
            result->ocr.error = L"识别引擎初始化失败";
        }
        else
        {
            result->ocr = engine->Recognize(image_, st, progress);
        }
    }
    else
    {
        result->qr = qr::SortAndDedupe(qr::DecodeQr(image_));
        if (st.stop_requested())
        {
            result->qr.clear();
            result->ocr.ok = false;
            result->ocr.error = L"已取消";
        }
    }

    if (!PostMessageW(hwnd_, msgDone_, 0, reinterpret_cast<LPARAM>(result)))
        delete result; // 接收方不存在，自行释放
}

} // namespace snaplite::ocr
