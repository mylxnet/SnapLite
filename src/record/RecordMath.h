#pragma once

// v1.0.3 区域录制 · 与平台无关的纯逻辑
// ---------------------------------------------------------------------------
// 本头文件刻意不 include <windows.h> / MF 头：抓帧、编码、窗口相关的实现放在各自 .cpp，
// 纯逻辑（对齐、时间戳、码率、有界队列、状态机、计时文本）留在这里，便于 doctest 直接覆盖，
// 也让 TRAE 独立复核工程无需链接 Media Foundation 系统库即可编译。
// 同步由调用方（RecordController）的 mutex/condition_variable_any 负责，本文件的容器不加锁。

#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <limits>
#include <string>
#include <utility>

#include "capture/Geometry.h"

namespace snaplite::record {

// 有界帧队列容量：满时丢最旧帧，保实时、不让内存无限增长
constexpr std::size_t kQueueCapacity = 3;

constexpr int64_t kHnsPerSecond = 10'000'000LL;     // 100ns 单位 / 秒

// 向下取偶（H.264 yuv420p 要求宽高为偶数），最小 2。
// INT_MAX(2147483647) 返回 2147483646，不溢出；负数/0/1 一律归到下限 2。
inline int AlignEvenDim(int v)
{
    if (v <= 2)
        return 2;
    return v - (v & 1);
}

// 只规整宽高，x/y 保持虚拟屏物理像素不动（可为负，多显示器左/上侧屏幕）
inline capture::Rect AlignEvenRect(const capture::Rect& sel)
{
    return capture::Rect{sel.x, sel.y, AlignEvenDim(sel.w), AlignEvenDim(sel.h)};
}

// 帧时长（100ns），fps 非法时返回 0；与 WriteFrame 的 SetSampleDuration 一致
inline int64_t FrameDurationHns(int fps)
{
    return fps > 0 ? kHnsPerSecond / fps : 0;
}

// 第 index 帧的时间戳（100ns）。按帧序号计算而非墙钟累加：
// ① 没有累积误差；② 暂停后按 written_ 续接，暂停段不进视频时长。
// 分步长除避免 index*kHnsPerSecond 溢出 uint64，超出 int64 时饱和到 INT64_MAX。
inline int64_t FrameTimestampHns(uint64_t index, int fps)
{
    if (fps <= 0)
        return 0;
    const uint64_t f = static_cast<uint64_t>(fps);
    const uint64_t whole = index / f;
    if (whole > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) / static_cast<uint64_t>(kHnsPerSecond))
        return std::numeric_limits<int64_t>::max();
    // index % f 一定小于 f（<= 60），乘 kHnsPerSecond 不会溢出
    const uint64_t frac = (index % f) * static_cast<uint64_t>(kHnsPerSecond) / f;
    return static_cast<int64_t>(whole * static_cast<uint64_t>(kHnsPerSecond) + frac);
}

// 自动码率估算：w*h*fps*0.15，钳制在 2..12 Mbps（与 PROJECT.md §4.2 输出媒体类型表一致）
inline uint32_t AutoBitrate(int w, int h, int fps)
{
    constexpr int64_t kMin = 2'000'000LL;
    constexpr int64_t kMax = 12'000'000LL;
    if (w <= 0 || h <= 0 || fps <= 0)
        return static_cast<uint32_t>(kMin);
    const int64_t raw = static_cast<int64_t>(w) * static_cast<int64_t>(h)
                        * static_cast<int64_t>(fps) * 15 / 100;
    if (raw < kMin) return static_cast<uint32_t>(kMin);
    if (raw > kMax) return static_cast<uint32_t>(kMax);
    return static_cast<uint32_t>(raw);
}

// HH:MM:SS；负数按 0 处理，小时不截断（超过 99 小时自然进位为 3 位）
inline std::wstring FormatElapsed(int64_t seconds)
{
    if (seconds < 0)
        seconds = 0;
    const int64_t h = seconds / 3600;
    const int64_t m = (seconds % 3600) / 60;
    const int64_t s = seconds % 60;
    wchar_t buf[32]{};
    std::swprintf(buf, 32, L"%02lld:%02lld:%02lld",
                  static_cast<long long>(h), static_cast<long long>(m), static_cast<long long>(s));
    return buf;
}

// 有界 FIFO 队列：满时丢最旧帧并记 dropped_，由调用方决定日志节流。
// Push 返回本轮是否丢帧；容器本身无锁（RecordController 在 mu_ 保护下调用）。
template <class T>
class BoundedQueue
{
public:
    explicit BoundedQueue(std::size_t capacity = kQueueCapacity)
        : capacity_(capacity > 0 ? capacity : 1) {}

    bool Push(T item)
    {
        bool dropped = false;
        if (items_.size() >= capacity_)
        {
            items_.pop_front();
            ++dropped_;
            dropped = true;
        }
        items_.push_back(std::move(item));
        return dropped;
    }

    bool Pop(T& out)
    {
        if (items_.empty())
            return false;
        out = std::move(items_.front());
        items_.pop_front();
        return true;
    }

    const T* Front() const { return items_.empty() ? nullptr : &items_.front(); }
    std::size_t Size() const { return items_.size(); }
    std::size_t Capacity() const { return capacity_; }
    bool Empty() const { return items_.empty(); }
    uint64_t Dropped() const { return dropped_; }
    void Clear() { items_.clear(); }

private:
    std::deque<T> items_;
    std::size_t capacity_ = kQueueCapacity;
    uint64_t dropped_ = 0;
};

enum class State { Idle, Recording, Paused, Stopping, Finished, Failed };
enum class Event { StartOk, StartFail, Pause, Resume, Stop, Discard, Complete, CompleteFail };

// 状态机转移表（PROJECT.md §4.3）；非法事件保持原状态，便于单测与日志核对
inline State ApplyEvent(State s, Event e)
{
    switch (e)
    {
    case Event::StartOk:
        return s == State::Idle ? State::Recording : s;
    case Event::StartFail:
        return s == State::Idle ? State::Failed : s;
    case Event::Pause:
        return s == State::Recording ? State::Paused : s;
    case Event::Resume:
        return s == State::Paused ? State::Recording : s;
    case Event::Stop:
    case Event::Discard:
        return (s == State::Recording || s == State::Paused) ? State::Stopping : s;
    case Event::Complete:
        return s == State::Stopping ? State::Finished : s;
    case Event::CompleteFail:
        return (s == State::Stopping || s == State::Idle) ? State::Failed : s;
    }
    return s;
}

} // namespace snaplite::record
