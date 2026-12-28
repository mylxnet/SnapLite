#pragma once

// v1.0.3 区域录制 · 状态机 + 双 jthread 生命周期
// 主线程只做状态切换与统计读取，绝不访问 IMFSinkWriter、不同步等待编码；
// grabber_ 负责抓帧入队，encoder_ 独占 COM/MF 并写帧/收尾。

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "record/RecordMath.h"

namespace snaplite::record {

class RecordController
{
public:
    RecordController();
    ~RecordController();               // RequestStop() + join，确保无悬空线程

    RecordController(const RecordController&) = delete;
    RecordController& operator=(const RecordController&) = delete;

    // region 为屏幕 DC 绝对坐标（可为负）；Start 内部做偶数对齐。
    // 阻塞到编码器 Open 完成（不等待编码），失败时填中文原因并返回 false。
    bool Start(const capture::Rect& region, int fps, int bitrateMbps,
               const std::wstring& path, std::wstring& err);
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
    uint64_t WrittenFrames() const;
    uint64_t DroppedFrames() const;

private:
    void GrabLoop(std::stop_token st);
    void EncodeLoop(std::stop_token st);
    void Shutdown();
    void SetState(State s);
    void SetError(const std::wstring& text);

    mutable std::mutex mu_;
    std::condition_variable_any cv_;
    std::stop_source stopSource_;
    std::jthread grabber_;
    std::jthread encoder_;

    State state_ = State::Idle;
    bool stopping_ = false;             // 正常停止：grabber 先退，encoder 排空队列后收尾
    bool discard_ = false;             // 放弃：Abort + 删除文件
    bool grabberDone_ = false;
    bool openDone_ = false;
    bool openOk_ = false;
    std::wstring openError_;
    std::wstring error_;
    std::wstring path_;
    capture::Rect region_{};
    int fps_ = 30;
    int bitrateMbps_ = 0;

    BoundedQueue<capture::Image> queue_;
    std::atomic<uint64_t> written_{0};
    std::atomic<uint64_t> dropped_{0};
};

} // namespace snaplite::record
