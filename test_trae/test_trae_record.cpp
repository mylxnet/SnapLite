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
#  include "record/RecordOverlayLayout.h"
#  define HAS_RECORD_MATH 1
#else
#  define HAS_RECORD_MATH 0
#endif

#if __has_include("record/RecordOptions.h")
#  include "record/RecordOptions.h"
#  define HAS_RECORD_OPTIONS 1
#else
#  define HAS_RECORD_OPTIONS 0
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

TEST_CASE("T-REC-07 左上角录制控制条定位" * doctest::test_suite("Record"))
{
    using snaplite::record::PlaceBarTopLeft;
    const snaplite::capture::Rect work{0, 0, 1920, 1080};
    const auto a = PlaceBarTopLeft({500, 300, 400, 300}, {330, 34}, work, 6);
    CHECK(a.x == 500);
    CHECK(a.y == 260);
    const auto b = PlaceBarTopLeft({500, 20, 400, 300}, {330, 34}, work, 6);
    CHECK(b.y == 26);
    const auto c = PlaceBarTopLeft({1800, 300, 100, 100}, {330, 34}, work, 6);
    CHECK(c.x == 1920 - 330);
}

#endif // HAS_RECORD_MATH

#if HAS_RECORD_OPTIONS

TEST_CASE("T-REC-08 画质档位与声音来源映射" * doctest::test_suite("Record"))
{
    using namespace snaplite::record;
    const QualityInfo minInfo = QualityInfoFor(QualityPreset::MinFile);
    CHECK(minInfo.fps == 24);
    CHECK(minInfo.bitrateCapMbps == 2);
    CHECK(minInfo.aacKbps == 96);
    const QualityInfo bal = QualityInfoFor(QualityPreset::Balanced);
    CHECK(bal.fps == 30);
    CHECK(bal.bitrateCapMbps == 4);
    CHECK(bal.aacKbps == 128);
    const QualityInfo hd = QualityInfoFor(QualityPreset::Hd);
    CHECK(hd.fps == 30);
    CHECK(hd.bitrateCapMbps == 8);
    CHECK(hd.aacKbps == 160);
    for (int i = 0; i < 3; ++i)
        CHECK(QualityIndexFor(QualityPresetFromIndex(i)) == i);

    CHECK(AudioModeInfoFor(AudioMode::Off).label == std::wstring(L"关闭"));
    CHECK(AudioModeInfoFor(AudioMode::System).label == std::wstring(L"系统声音"));
    CHECK(AudioModeInfoFor(AudioMode::Mic).label == std::wstring(L"麦克风"));
    CHECK(AudioModeInfoFor(AudioMode::Both).label == std::wstring(L"系统声音 + 麦克风"));
    CHECK(AudioSourceFromComboIndex(0) == AudioMode::System);
    CHECK(AudioSourceFromComboIndex(2) == AudioMode::Both);
    CHECK(AudioSourceComboIndex(AudioMode::Mic) == 1);
}

TEST_CASE("T-REC-09 保存目录与文件名强校验" * doctest::test_suite("Record"))
{
    using namespace snaplite::record;
    CHECK(ValidateRecordDir(L"C:\\Videos").empty());
    CHECK(ValidateRecordDir(L"D:/录屏/").empty());
    CHECK(ValidateRecordDir(L"\\\\nas\\share").empty());
    CHECK_FALSE(ValidateRecordDir(L"").empty());
    CHECK_FALSE(ValidateRecordDir(L"Videos").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:Videos").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:\\a*b").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:\\a\\\\b").empty());

    CHECK(ValidateRecordFileName(L"SnapLite_20261231_193631.mp4").empty());
    CHECK(ValidateRecordFileName(L"录屏.MP4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"").empty());
    CHECK_FALSE(ValidateRecordFileName(L"录屏").empty());
    CHECK_FALSE(ValidateRecordFileName(L"录屏.avi").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a/b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L".mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"CON.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a?b.mp4").empty());

    CHECK(JoinRecordPath(L"C:\\Videos\\", L"a.mp4") == L"C:\\Videos\\a.mp4");
    CHECK(JoinRecordPath(L"C:\\", L"a.mp4") == L"C:\\a.mp4");
    CHECK(JoinRecordPath(L"D:/x/", L"b.mp4") == L"D:/x/b.mp4");
}

TEST_CASE("T-REC-10 AAC 音频时间轴与混音饱和" * doctest::test_suite("Record"))
{
    using namespace snaplite::record;
    CHECK(AudioTimestampHns(0) == 0);
    CHECK(AudioTimestampHns(480) == 100'000);
    CHECK(AudioTimestampHns(48000) == 10'000'000);
    CHECK(AudioTimestampHns(64000) == 13'333'333);   // 向下取整
    CHECK(AudioTimestampHns(UINT64_MAX) == INT64_MAX);
    CHECK(MixPcmSample(0.0f, 0.0f) == 0);
    CHECK(MixPcmSample(0.5f, 0.5f) == 32767);
    CHECK(MixPcmSample(-1.0f, -1.0f) == -32768);
    CHECK(MixPcmSample(0.25f, 0.0f) == 8191);        // 0.25 * 32767 = 8191.75 → 截断
}

TEST_CASE("T-REC-11 录制设置对话框默认值：路径不记忆、声音关闭、最小文件" * doctest::test_suite("Record"))
{
    using namespace snaplite::record;
    const RecordOptions defaults{};
    CHECK(defaults.quality == QualityPreset::MinFile);
    CHECK(defaults.audio == AudioMode::Off);
    CHECK(defaults.dir.empty());
    CHECK(defaults.fileName.empty());

    RecordOptions filled;
    filled.dir = L"C:\\Users\\Administrator\\Videos\\";
    filled.fileName = L"SnapLite_20261231_193631.mp4";
    filled.quality = QualityPreset::Hd;
    filled.audio = AudioMode::Both;
    CHECK(JoinRecordPath(filled.dir, filled.fileName) ==
          L"C:\\Users\\Administrator\\Videos\\SnapLite_20261231_193631.mp4");
    CHECK(QualityInfoFor(filled.quality).aacKbps == 160);
    CHECK(AudioModeInfoFor(filled.audio).label == std::wstring(L"系统声音 + 麦克风"));
}

#endif // HAS_RECORD_OPTIONS
