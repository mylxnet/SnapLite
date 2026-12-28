#include "record/RecordController.h"

#include <windows.h>

#include <chrono>
#include <utility>

#include "record/FrameGrabber.h"
#include "record/VideoEncoder.h"
#include "util/Logger.h"

namespace snaplite::record {
namespace {

using Clock = std::chrono::steady_clock;

void RemoveOutput(const std::wstring& path)
{
    if (path.empty())
        return;
    if (DeleteFileW(path.c_str()))
        log::InfoW(L"已删除未完成的视频文件：" + path);
    else
        log::WarnW(L"删除视频文件失败，错误码 " + std::to_wstring(GetLastError()) + L"：" + path);
}

// 只删除 0 字节文件；非空文件保留供排查（约定「编码失败保留现场文件与日志」）
void RemoveEmptyOutput(const std::wstring& path)
{
    if (path.empty())
        return;
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attr))
        return;
    if (attr.nFileSizeHigh == 0 && attr.nFileSizeLow == 0)
        RemoveOutput(path);
    else
        log::WarnW(L"编码启动失败，保留非空现场文件供排查：" + path);
}

} // namespace

RecordController::RecordController() = default;

RecordController::~RecordController()
{
    Shutdown();
}

void RecordController::SetState(State s)
{
    std::lock_guard<std::mutex> lk(mu_);
    state_ = s;
    cv_.notify_all();
}

void RecordController::SetError(const std::wstring& text)
{
    if (text.empty())
        return;
    std::lock_guard<std::mutex> lk(mu_);
    error_ = text;
    cv_.notify_all();
}

bool RecordController::Start(const capture::Rect& region, int fps, int bitrateMbps,
                             const std::wstring& path, std::wstring& err)
{
        err.clear();
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (state_ != State::Idle)
        {
            err = L"已有录制会话在进行中";
            return false;
        }
        path_ = path;
        region_ = AlignEvenRect(region);
        fps_ = fps > 0 ? fps : 30;
        bitrateMbps_ = bitrateMbps;
        stopping_ = discard_ = grabberDone_ = openDone_ = openOk_ = false;
        openError_.clear();
        error_.clear();
        queue_.Clear();
        written_ = 0;
        dropped_ = 0;
        stopSource_ = std::stop_source{};
    }

    // encoder 线程内完成 CoInitializeEx / MFStartup / Open，主线程只等「打开完成」，
    // 不等待编码过程（PROJECT.md §2.1 线程边界）。
    encoder_ = std::jthread([this](std::stop_token st) { EncodeLoop(st); });
    {
        std::unique_lock<std::mutex> lk(mu_);
        cv_.wait_for(lk, std::chrono::seconds(10), [this] { return openDone_; });
        if (!openDone_)
        {
            err = L"初始化编码器超时，请稍后重试";
            error_ = err;                 // 已持 mu_，不可调用 SetError（会自锁）
            stopSource_.request_stop();
            cv_.notify_all();
            lk.unlock();
            if (encoder_.joinable()) encoder_.join();
            SetState(State::Failed);
            RemoveEmptyOutput(path_);
            return false;
        }
        if (!openOk_)
            err = openError_.empty() ? L"初始化编码器失败" : openError_;
    }

    if (!err.empty())
    {
        SetError(err);
        if (encoder_.joinable()) encoder_.join();
        SetState(State::Failed);
        RemoveEmptyOutput(path_);
        return false;
    }

    grabber_ = std::jthread([this](std::stop_token st) { GrabLoop(st); });
    SetState(ApplyEvent(State::Idle, Event::StartOk));    // Recording
    log::InfoW(L"区域录制开始：" + std::to_wstring(region_.w) + L"x" +
               std::to_wstring(region_.h) + L" @ " + std::to_wstring(fps_) + L" FPS");
    return true;
}

void RecordController::GrabLoop(std::stop_token st)
{
    // 紧急停止时唤醒所有 cv_.wait，避免等待到下一帧才退出
    std::stop_callback wake(st, [this] { cv_.notify_all(); });

    FrameGrabber grabber(region_, fps_);
    if (!grabber.Valid())
    {
        SetError(grabber.LastError().empty() ? L"抓帧器初始化失败" : grabber.LastError());
        {
            std::lock_guard<std::mutex> lk(mu_);
            stopping_ = true;
            state_ = State::Stopping;
        }
        cv_.notify_all();
        return;                            // 下面统一置 grabberDone_
    }

    const auto period = std::chrono::microseconds(1'000'000 / (fps_ > 0 ? fps_ : 30));
    auto next = Clock::now() + period;
    for (;;)
    {
        if (st.stop_requested())
            break;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait_until(lk, st, next);
            if (stopping_ || st.stop_requested())
                break;
            if (state_ == State::Paused)
            {
                lk.unlock();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));   // 暂停不占 CPU
                next = Clock::now() + period;                               // 恢复后不追赶
                continue;
            }
        }
        if (Clock::now() < next)
            continue;                          // 被 notify 提前唤醒，还没到下一帧

        capture::Image frame;
        if (grabber.Grab(frame))
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (queue_.Push(std::move(frame)))
            {
                ++dropped_;                  // 满时丢最旧帧，保实时
                if (dropped_.load() % 10 == 0)
                    log::WarnW(L"编码跟不上抓帧，累计丢弃 " + std::to_wstring(dropped_.load()) + L" 帧");
            }
        }
        else
        {
            SetError(grabber.LastError().empty() ? L"抓帧失败" : grabber.LastError());
            RequestStop();                    // 不静默失败：正常收尾并让上层看到错误
        }
        next += period;
        if (next < Clock::now())
            next = Clock::now() + period;      // 落后时不追赶，避免 CPU 飙升
        cv_.notify_all();
    }

    {
        std::lock_guard<std::mutex> lk(mu_);
        grabberDone_ = true;
    }
    cv_.notify_all();                         // 通知 encoder：grabber 已退出，可排空队列
}

void RecordController::EncodeLoop(std::stop_token st)
{
    std::stop_callback wake(st, [this] { cv_.notify_all(); });

    VideoEncoder encoder;
    EncoderConfig cfg;
    cfg.width = region_.w;                // Start 中已做偶数对齐
    cfg.height = region_.h;
    cfg.fps = fps_;
    cfg.bitrateMbps = bitrateMbps_;
    cfg.outputPath = path_;

    EncoderError openErr;
    if (!encoder.Open(cfg, openErr))
    {
        {
            std::lock_guard<std::mutex> lk(mu_);
            openDone_ = true;
            openOk_ = false;
            openError_ = openErr.message.empty() ? L"初始化编码器失败" : openErr.message;
        }
        cv_.notify_all();
        return;
    }
    {
        std::lock_guard<std::mutex> lk(mu_);
        openDone_ = true;
        openOk_ = true;
    }
    cv_.notify_all();

    bool fatal = false;
    bool emergency = false;
    for (;;)
    {
        capture::Image frame;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [this, &st] {
                return !queue_.Empty() || grabberDone_ || st.stop_requested();
            });
            if (st.stop_requested())
            {
                emergency = true;
                break;
            }
            if (queue_.Empty())
            {
                // 严格关闭顺序：grabber 先退出 → 队列排空 → Finalize
                if (grabberDone_ && stopping_)
                    break;
                continue;
            }
            queue_.Pop(frame);
        }

        EncoderError writeErr;
        if (!encoder.WriteFrame(frame, written_.load(), writeErr))
        {
            SetError(writeErr.message.empty() ? L"写入视频帧失败" : writeErr.message);
            fatal = true;
            break;
        }
        ++written_;
    }

    bool discardFlag = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        discardFlag = discard_;              // 主线程持 mu_ 写入，这里同锁读取，避免数据竞争
    }
    const bool discard = discardFlag || emergency;
    if (discard || fatal)
    {
        encoder.Abort();
        if (discard)
            RemoveOutput(path_);
        else
            log::WarnW(L"编码失败，保留现场文件与日志供排查：" + path_);
        fatal = true;                       // Abort 路径一律视为失败/放弃
    }
    else
    {
        EncoderError finalErr;
        if (!encoder.Finalize(finalErr))
        {
            SetError(finalErr.message.empty() ? L"完成视频封装失败" : finalErr.message);
            fatal = true;
        }
    }

    {
        std::lock_guard<std::mutex> lk(mu_);
        State terminal = ApplyEvent(state_, fatal ? Event::CompleteFail : Event::Complete);
        // 紧急停止/启动异常时 state_ 可能不是 Stopping，兜底为终态，避免 WaitUntilFinished 永久等待
        if (terminal != State::Finished && terminal != State::Failed)
            terminal = State::Failed;
        state_ = terminal;
    }
    cv_.notify_all();
}

void RecordController::TogglePause()
{
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (state_ == State::Recording)
            state_ = ApplyEvent(state_, Event::Pause);
        else if (state_ == State::Paused)
            state_ = ApplyEvent(state_, Event::Resume);
        else
            return;
    }
    cv_.notify_all();
}

void RecordController::RequestStop()
{
    {
        std::lock_guard<std::mutex> lk(mu_);
        const State next = ApplyEvent(state_, Event::Stop);
        if (next == state_)
            return;
        state_ = next;                      // Stopping
        stopping_ = true;
    }
    cv_.notify_all();
}

void RecordController::Discard()
{
    {
        std::lock_guard<std::mutex> lk(mu_);
        const State next = ApplyEvent(state_, Event::Discard);
        if (next == state_)
            return;
        state_ = next;
        stopping_ = true;
        discard_ = true;
    }
    cv_.notify_all();
}

void RecordController::WaitUntilFinished()
{
    std::unique_lock<std::mutex> lk(mu_);
    while (state_ != State::Finished && state_ != State::Failed)
        cv_.wait_for(lk, std::chrono::milliseconds(200));
}

void RecordController::Shutdown()
{
    stopSource_.request_stop();
    cv_.notify_all();
    if (grabber_.joinable())
        grabber_.join();
    if (encoder_.joinable())
        encoder_.join();
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (state_ != State::Finished && state_ != State::Failed)
            state_ = State::Failed;
    }
    cv_.notify_all();
}

bool RecordController::IsActive() const
{
    std::lock_guard<std::mutex> lk(mu_);
    return state_ == State::Recording || state_ == State::Paused || state_ == State::Stopping;
}

State RecordController::GetState() const
{
    std::lock_guard<std::mutex> lk(mu_);
    return state_;
}

std::wstring RecordController::ElapsedText() const
{
    const int64_t hns = FrameTimestampHns(written_.load(), fps_);
    return FormatElapsed(hns / kHnsPerSecond);
}

std::wstring RecordController::LastError() const
{
    std::lock_guard<std::mutex> lk(mu_);
    return error_;
}

bool RecordController::WasDiscarded() const
{
    std::lock_guard<std::mutex> lk(mu_);
    return discard_;
}

uint64_t RecordController::WrittenFrames() const { return written_.load(); }
uint64_t RecordController::DroppedFrames() const { return dropped_.load(); }

} // namespace snaplite::record
