#include "record/RecordController.h"

#include <windows.h>

#include <chrono>
#include <utility>

#include "record/AudioCapture.h"
#include "record/AudioLevel.h"
#include "record/PointerHighlight.h"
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

bool RecordController::Start(const capture::Rect& region, const RecordOptions& options,
                             bool pointerHighlight, std::wstring& err)
{
    err.clear();
    const std::wstring targetErr = ValidateRecordTarget(options.dir, options.fileName);
    if (!targetErr.empty())
    {
        err = targetErr;
        log::WarnW(L"录制启动被拒绝：" + targetErr);
        return false;
    }
    const std::wstring path = JoinRecordPath(options.dir, options.fileName);
    const QualityInfo quality = QualityInfoFor(options.quality);
    if (path.empty())
    {
        err = L"保存路径为空";
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (state_ != State::Idle)
        {
            err = L"已有录制会话在进行中";
            return false;
        }
        path_ = path;
        region_ = AlignEvenRect(region);
        fps_ = quality.fps;
        bitrateMbps_ = quality.bitrateCapMbps;
        audioKbps_ = quality.aacKbps;
        audioMode_ = options.audio;
        audioEnabled_ = options.audio != AudioMode::Off;
        pointerHighlight_ = pointerHighlight;
        stopping_ = discard_ = grabberDone_ = openDone_ = openOk_ = false;
        audioDone_ = !audioEnabled_;
        audioOpenDone_ = false;
        audioOpenOk_ = false;
        openError_.clear();
        audioOpenError_.clear();
        error_.clear();
        audioLevel_.store(0.0f);
        queue_.Clear();
        audioQueue_.Clear();
        written_ = 0;
        dropped_ = 0;
        audioChunks_ = 0;
        audioDropped_ = 0;
        stopSource_ = std::stop_source{};
    }

    // encoder 线程内完成 CoInitializeEx / MFStartup / Open（含 AAC 流），
    // 主线程只等「打开完成」，不等待编码过程（PROJECT.md §2.1 线程边界）。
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

    // 声音开启：先启动采集线程并等设备打开完成，设备缺失 / 权限不足必须让用户立刻看到
    if (audioEnabled_)
    {
        audio_ = std::jthread([this](std::stop_token st) { AudioLoop(st); });
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait_for(lk, std::chrono::seconds(10), [this] { return audioOpenDone_; });
            if (!audioOpenDone_)
                err = L"初始化音频采集超时，请检查声音设备后重试";
            else if (!audioOpenOk_)
                err = audioOpenError_.empty() ? L"打开音频采集失败" : audioOpenError_;
            if (!err.empty())
                error_ = err;
        }
        if (!err.empty())
        {
            stopSource_.request_stop();
            cv_.notify_all();
            if (audio_.joinable()) audio_.join();
            if (encoder_.joinable()) encoder_.join();
            SetState(State::Failed);
            RemoveEmptyOutput(path_);
            return false;
        }
    }

    grabber_ = std::jthread([this](std::stop_token st) { GrabLoop(st); });
    SetState(ApplyEvent(State::Idle, Event::StartOk));    // Recording
    log::InfoW(L"区域录制开始：" + std::to_wstring(region_.w) + L"x" +
               std::to_wstring(region_.h) + L" @ " + std::to_wstring(fps_) + L" FPS，" +
               L"画质 " + quality.label + L"（码率上限约 " + std::to_wstring(quality.bitrateCapMbps) +
               L" Mbps），声音 " + AudioModeInfoFor(options.audio).label +
               (audioEnabled_ ? L"（AAC " + std::to_wstring(quality.aacKbps) + L" kbps）" : L""));
    return true;
}

void RecordController::AudioLoop(std::stop_token st)
{
    std::stop_callback wake(st, [this] { cv_.notify_all(); });

    AudioMode mode = AudioMode::Off;
    {
        std::lock_guard<std::mutex> lk(mu_);
        mode = audioMode_;
    }
    AudioCapture capture;
    std::wstring openErr;
    const bool opened = capture.Open(mode, openErr);
    {
        std::lock_guard<std::mutex> lk(mu_);
        audioOpenDone_ = true;
        audioOpenOk_ = opened;
        if (!opened)
            audioOpenError_ = openErr.empty() ? L"打开音频采集失败" : openErr;
    }
    cv_.notify_all();
    if (!opened)
    {
        std::lock_guard<std::mutex> lk(mu_);
        audioDone_ = true;
        cv_.notify_all();
        return;
    }

    // 按「实际录制时间轴」（不含暂停）决定应写出的采样帧数：
    // Windows 默认定时精度约 15.6 ms，若每醒一次只写固定 10 ms，音频会明显短于视频。
    const auto period = std::chrono::milliseconds(10);
    auto activeBase = Clock::now();
    auto next = activeBase + period;
    bool wasPaused = false;
    Clock::time_point pauseStart{};
    uint64_t emittedFrames = 0;
    auto lastLevelAt = Clock::now();
    std::vector<int16_t> pcm;
    for (;;)
    {
        if (st.stop_requested())
            break;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait_until(lk, st, next, [this] { return stopping_ || state_ == State::Paused; });
            if (stopping_ || st.stop_requested())
                break;
            if (state_ == State::Paused)
            {
                if (!wasPaused)
                {
                    wasPaused = true;
                    pauseStart = Clock::now();
                }
                lk.unlock();
                capture.Discard();               // 暂停期间丢弃设备旧数据，恢复后不录进暂停段
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                next = Clock::now() + period;
                continue;
            }
            if (wasPaused)
            {
                // 恢复：把暂停时长从活动时间轴里剔除，音频时间戳随后连续不跳号
                wasPaused = false;
                activeBase += Clock::now() - pauseStart;
                next = Clock::now() + period;
            }
        }
        const auto now = Clock::now();
        if (now < next)
            continue;

        const auto activeUs = std::chrono::duration_cast<std::chrono::microseconds>(now - activeBase).count();
        const uint64_t targetFrames = activeUs > 0
            ? static_cast<uint64_t>(activeUs) * static_cast<uint64_t>(kAudioSampleRate) / 1'000'000ULL
            : 0;
        if (targetFrames > emittedFrames)
        {
            // 单块最多 100 ms（4800 帧）；若发生卡顿剩余部分由后续轮次追上
            uint64_t need = targetFrames - emittedFrames;
            if (need > 4800)
                need = 4800;
            const int frames = static_cast<int>(need);
            pcm.assign(static_cast<size_t>(frames) * kAudioChannels, 0);
            std::wstring readErr;
            if (!capture.Read(frames, pcm.data(), readErr))
            {
                SetError(readErr.empty() ? L"读取音频失败" : readErr);
                RequestStop();
                break;
            }
            // 约 10 FPS 更新原子电平，由 UI 线程轮询后刷新控制条，避免跨线程直接操作窗口
            const auto nowLevel = Clock::now();
            if (nowLevel - lastLevelAt >= std::chrono::milliseconds(100))
            {
                audioLevel_.store(ComputeRms(pcm.data(), frames));
                lastLevelAt = nowLevel;
            }
            AudioChunk chunk;
            chunk.pcm = pcm;
            chunk.startFrame = emittedFrames;
            emittedFrames += static_cast<uint64_t>(frames);
            {
                std::lock_guard<std::mutex> lk(mu_);
                if (audioQueue_.Push(std::move(chunk)))
                {
                    ++audioDropped_;
                    if (audioDropped_.load() % 20 == 0)
                        log::WarnW(L"音频编码跟不上采集，累计丢弃 " +
                                   std::to_wstring(audioDropped_.load()) + L" 块");
                }
            }
            cv_.notify_all();
        }
        next += period;
        if (next < Clock::now())
            next = Clock::now() + period;
    }

    capture.Close();
    {
        std::lock_guard<std::mutex> lk(mu_);
        audioDone_ = true;
    }
    cv_.notify_all();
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
            // GCC 10 的 condition_variable_any 没有「3 参数 + stop_token」的 wait_until 重载，
            // 用带谓词的 4 参数版本：停止或暂停时立即唤醒，其余情况等到下一帧时间点
            cv_.wait_until(lk, st, next, [this] { return stopping_ || state_ == State::Paused; });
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
            // 指针高亮：把屏幕坐标的光标位置换算成选区局部坐标后叠加到本帧（BGRA32 自上而下）
            if (pointerHighlight_)
            {
                POINT pt{};
                GetCursorPos(&pt);
                const int localX = pt.x - region_.x;
                const int localY = pt.y - region_.y;
                if (localX >= 0 && localX < frame.width && localY >= 0 && localY < frame.height)
                    DrawPointerRing(frame.pixels.data(), frame.width, frame.height, frame.width * 4,
                                    localX, localY, /*radius=*/16, /*alpha=*/0.5f);
            }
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
    cfg.audioEnabled = audioEnabled_;
    cfg.audioBitrateKbps = audioKbps_;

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
        AudioChunk chunk;
        bool hasFrame = false;
        bool hasChunk = false;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [this, &st] {
                return !queue_.Empty() || !audioQueue_.Empty() ||
                       (grabberDone_ && audioDone_) || st.stop_requested();
            });
            if (st.stop_requested())
            {
                emergency = true;
                break;
            }
            if (queue_.Empty() && audioQueue_.Empty())
            {
                // 严格关闭顺序：抓帧 / 采音都退出 → 队列排空 → Finalize
                if (grabberDone_ && audioDone_)
                    break;
                continue;
            }
            if (!audioQueue_.Empty())
            {
                audioQueue_.Pop(chunk);
                hasChunk = true;
            }
            if (!queue_.Empty())
            {
                queue_.Pop(frame);
                hasFrame = true;
            }
        }

        if (hasChunk)
        {
            const uint32_t frames = static_cast<uint32_t>(chunk.pcm.size() / kAudioChannels);
            EncoderError audioErr;
            if (!encoder.WriteAudio(chunk.pcm.data(), frames, chunk.startFrame, audioErr))
            {
                SetError(audioErr.message.empty() ? L"写入音频数据失败" : audioErr.message);
                fatal = true;
                break;
            }
            ++audioChunks_;
        }
        if (hasFrame)
        {
            EncoderError writeErr;
            if (!encoder.WriteFrame(frame, written_.load(), writeErr))
            {
                SetError(writeErr.message.empty() ? L"写入视频帧失败" : writeErr.message);
                fatal = true;
                break;
            }
            ++written_;
        }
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
    if (audio_.joinable())
        audio_.join();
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
uint64_t RecordController::WrittenAudioChunks() const { return audioChunks_.load(); }
uint64_t RecordController::DroppedAudioChunks() const { return audioDropped_.load(); }

} // namespace snaplite::record
