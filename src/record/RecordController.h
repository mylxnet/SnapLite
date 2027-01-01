#pragma once

// v1.0.3 区域录制 · 状态机 + 双 jthread 生命周期
// v1.0.4 增加第三条音频采集线程（可选）：grabber_ 抓画面、audio_ 采声音、encoder_ 写 MP4
// 主线程只做状态切换与统计读取，绝不访问 IMFSinkWriter、不同步等待编码；
// encoder_ 独占 COM/MF 并写视频帧 / 音频块 / 收尾。

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "record/RecordMath.h"
#include "record/RecordOptions.h"

namespace snaplite::record {

// 音频队列容量：10 ms 一块，约 4 秒（编码跟不上时丢最旧块并告警）
constexpr std::size_t kAudioQueueCapacity = 400;

struct AudioChunk
{
    std::vector<int16_t> pcm;       // 48 kHz 双声道 16-bit 交织
    uint64_t startFrame = 0;        // 起始采样帧序号（决定时间戳，暂停不计入）
};

class RecordController
{
public:
    RecordController();
    ~RecordController();               // RequestStop() + join，确保无悬空线程

    RecordController(const RecordController&) = delete;
    RecordController& operator=(const RecordController&) = delete;

    // region 为屏幕 DC 绝对坐标（可为负）；Start 内部做偶数对齐。
    // options 提供保存目录 / 文件名 / 画质档位 / 声音来源；路径非法或音频设备缺失会填中文原因并返回 false。
    // 阻塞到编码器与音频采集都 Open 完成（不等待编码），失败时清理已创建线程。
    bool Start(const capture::Rect& region, const RecordOptions& options, bool pointerHighlight,
               std::wstring& err);
    void TogglePause();
    void RequestStop();                // 正常停止并 Finalize
    void Discard();                     // 放弃并删除目标文件
    void WaitUntilFinished();           // 供 CaptureSession::RunRecord 阻塞等待
    bool IsActive() const;
    State GetState() const;
    std::wstring ElapsedText() const;   // HH:MM:SS，按已写入帧数折算（不含暂停段）
    std::wstring LastError() const;
    bool WasDiscarded() const;              // 区分「用户放弃」与「编码失败」，供会话弹不同提示
    const std::wstring& OutputPath() const { return path_; }
    // 最近一次采集到的归一化 0..1 音频电平（原子值，供 UI 线程轮询刷新电平条）
    float GetAudioLevel() const { return audioLevel_.load(); }
    uint64_t WrittenFrames() const;
    uint64_t DroppedFrames() const;
    uint64_t WrittenAudioChunks() const;
    uint64_t DroppedAudioChunks() const;

private:
    void GrabLoop(std::stop_token st);
    void AudioLoop(std::stop_token st);
    void EncodeLoop(std::stop_token st);
    void Shutdown();
    void SetState(State s);
    void SetError(const std::wstring& text);

    mutable std::mutex mu_;
    std::condition_variable_any cv_;
    std::stop_source stopSource_;
    std::jthread grabber_;
    std::jthread audio_;
    std::jthread encoder_;

    State state_ = State::Idle;
    bool stopping_ = false;             // 正常停止：采集线程先退，encoder 排空队列后收尾
    bool discard_ = false;             // 放弃：Abort + 删除文件
    bool grabberDone_ = false;
    bool audioDone_ = true;
    bool audioEnabled_ = false;
    bool pointerHighlight_ = false;     // 是否在录制帧上叠加鼠标指针高亮圈
    AudioMode audioMode_ = AudioMode::Off;
    bool openDone_ = false;
    bool openOk_ = false;
    bool audioOpenDone_ = false;
    bool audioOpenOk_ = false;
    std::wstring openError_;
    std::wstring audioOpenError_;
    std::wstring error_;
    std::wstring path_;
    capture::Rect region_{};
    int fps_ = 30;
    int bitrateMbps_ = 0;
    int audioKbps_ = 128;

    BoundedQueue<capture::Image> queue_;
    BoundedQueue<AudioChunk> audioQueue_{kAudioQueueCapacity};
    std::atomic<uint64_t> written_{0};
    std::atomic<uint64_t> dropped_{0};
    std::atomic<uint64_t> audioChunks_{0};
    std::atomic<uint64_t> audioDropped_{0};
    std::atomic<float> audioLevel_{0.0f};
};

} // namespace snaplite::record
