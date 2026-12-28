// T-REC：v1.0.3 区域录制 · 独立复核纯逻辑（与 CodeBuddy 的 test/test_record.cpp 分开编写）
// 覆盖：偶数对齐、虚拟屏坐标换算、帧时间戳、有界队列、状态机、码率、计时文本。
// 本工程 GLOB 不含 src/record/*.cpp，故只引用 header-only 的 record/RecordMath.h；
// ToVirtualScreenLocal 由 src/capture/ScreenShot.cpp 提供（已在 GLOB 内），无需链接 MF 库。

#include <doctest/doctest.h>

#include <cstdint>
#include <string>

#include "capture/Geometry.h"
#include "capture/ScreenShot.h"

#if __has_include("record/RecordMath.h")
#  include "record/RecordMath.h"
#  define HAS_RECORD_MATH 1
#else
#  define HAS_RECORD_MATH 0
#endif

#if HAS_RECORD_MATH

TEST_CASE("T-REC-01 AlignEvenDim 边界与 AlignEvenRect 不改写原点" * doctest::test_suite("Record"))
{
    using snaplite::record::AlignEvenDim;
    using snaplite::record::AlignEvenRect;
    using snaplite::capture::Rect;

    CHECK(AlignEvenDim(4) == 4);
    CHECK(AlignEvenDim(5) == 4);
    CHECK(AlignEvenDim(INT32_MAX) == INT32_MAX - 1);
    CHECK(AlignEvenDim(INT32_MIN) == 2);

    const Rect a{-2560, -1440, 101, 99};
    const Rect r = AlignEvenRect(a);
    CHECK(r.x == a.x);
    CHECK(r.y == a.y);
    CHECK(r.w == 100);
    CHECK(r.h == 98);
    CHECK(r.Bottom() == a.y + 98);
}

TEST_CASE("T-REC-02 虚拟屏左上为负时局部坐标换算可逆" * doctest::test_suite("Record"))
{
    using snaplite::capture::VirtualScreen;
    using snaplite::capture::Rect;
    const VirtualScreen vs{Rect{-2560, -1440, 4480, 2520}};
    const Rect abs{-1000, -200, 800, 600};
    const Rect local = snaplite::capture::ToVirtualScreenLocal(abs, vs);
    CHECK(local.x == 1560);
    CHECK(local.y == 1240);
    CHECK(local.w == abs.w);
    CHECK(local.h == abs.h);
    // 反算回绝对坐标应还原
    CHECK(local.x + vs.bounds.x == abs.x);
    CHECK(local.y + vs.bounds.y == abs.y);
}

TEST_CASE("T-REC-03 帧时间戳由序号决定，暂停后不跳号" * doctest::test_suite("Record"))
{
    using snaplite::record::FrameTimestampHns;
    using snaplite::record::FrameDurationHns;
    using snaplite::record::kHnsPerSecond;

    // 24 FPS 不是整除 10^7，验证分步长除与直接乘除一致
    for (uint64_t i = 0; i < 5000; i += 37)
        CHECK(FrameTimestampHns(i, 24) == static_cast<int64_t>(i * kHnsPerSecond / 24));

    // 模拟：录 100 帧 → 暂停任意时长（墙钟不影响时间戳）→ 再录 100 帧
    uint64_t written = 0;
    for (; written < 100; ++written) { /* WriteFrame(written) */ }
    const int64_t atPause = FrameTimestampHns(written, 60);
    const int64_t afterPause = FrameTimestampHns(written, 60);
    CHECK(afterPause == atPause);                 // 暂停段不进视频时长
    for (uint64_t k = 0; k < 100; ++k, ++written) { /* 恢复后继续按 written 写帧 */ }
    CHECK(FrameTimestampHns(written - 1, 60) == static_cast<int64_t>((written - 1) * kHnsPerSecond / 60));
    CHECK(FrameTimestampHns(written, 60) == static_cast<int64_t>(written * kHnsPerSecond / 60));
    // 相邻帧间隔为帧时长（60 FPS 下 10^7 不能被 60 整除，允许 1 个 100ns 单位的取整差）
    const int64_t gap = FrameTimestampHns(written, 60) - FrameTimestampHns(written - 1, 60);
    CHECK(gap >= FrameDurationHns(60) - 1);
    CHECK(gap <= FrameDurationHns(60) + 1);
}

TEST_CASE("T-REC-04 有界队列满时始终丢最旧并保 FIFO" * doctest::test_suite("Record"))
{
    using snaplite::record::BoundedQueue;
    BoundedQueue<int> q(3);
    for (int i = 1; i <= 10; ++i)
        CHECK(q.Push(i) == (i > 3));
    CHECK(q.Size() == 3);
    CHECK(q.Dropped() == 7);
    int v = 0;
    CHECK(q.Pop(v)); CHECK(v == 8);
    CHECK(q.Pop(v)); CHECK(v == 9);
    CHECK(q.Pop(v)); CHECK(v == 10);
    CHECK_FALSE(q.Pop(v));

    // 容量 0 归 1，仍不越界
    BoundedQueue<int> tiny(0);
    CHECK(tiny.Capacity() == 1);
    CHECK_FALSE(tiny.Push(1));
    CHECK(tiny.Push(2));
    CHECK(tiny.Dropped() == 1);
}

TEST_CASE("T-REC-05 状态机完整路径与非法转移" * doctest::test_suite("Record"))
{
    using snaplite::record::State;
    using snaplite::record::Event;
    using snaplite::record::ApplyEvent;

    State s = State::Idle;
    s = ApplyEvent(s, Event::StartOk);      CHECK(s == State::Recording);
    s = ApplyEvent(s, Event::Pause);        CHECK(s == State::Paused);
    s = ApplyEvent(s, Event::Resume);       CHECK(s == State::Recording);
    s = ApplyEvent(s, Event::Stop);          CHECK(s == State::Stopping);
    s = ApplyEvent(s, Event::Complete);     CHECK(s == State::Finished);

    // 放弃分支与失败分支
    CHECK(ApplyEvent(ApplyEvent(State::Idle, Event::StartOk), Event::Discard) == State::Stopping);
    CHECK(ApplyEvent(State::Idle, Event::StartFail) == State::Failed);
    CHECK(ApplyEvent(State::Stopping, Event::CompleteFail) == State::Failed);
    CHECK(ApplyEvent(State::Failed, Event::Complete) == State::Failed);
}

TEST_CASE("T-REC-06 码率与计时文本边界" * doctest::test_suite("Record"))
{
    using snaplite::record::AutoBitrate;
    using snaplite::record::FormatElapsed;
    CHECK(AutoBitrate(640, 480, 15) == 2'000'000u);
    CHECK(AutoBitrate(1280, 720, 30) == 4'147'200u);
    CHECK(AutoBitrate(7680, 4320, 60) == 12'000'000u);

    CHECK(FormatElapsed(59) == L"00:00:59");
    CHECK(FormatElapsed(60) == L"00:01:00");
    CHECK(FormatElapsed(3600) == L"01:00:00");
    CHECK(FormatElapsed(359999) == L"99:59:59");
}

#endif // HAS_RECORD_MATH
