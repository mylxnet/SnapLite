// v1.0.3 区域录制 · 第 1 步基础能力纯逻辑用例
// 覆盖：默认视频文件名/目录、文件名校验、录制设置字段读写与向后兼容、录制热键校验。
// 注意：Media Foundation 编码与窗口交互不在本机 macOS 验证，由 Windows 端人工验收清单覆盖。
#include <doctest/doctest.h>

#include <climits>
#include <cstdint>
#include <string>
#include <vector>

#include "capture/Geometry.h"
#include "capture/ScreenShot.h"
#include "record/RecordMath.h"
#include "settings/Settings.h"
#include "settings/Validate.h"
#include "util/Paths.h"
#include "util/SaveDialog.h"
#include "test_util.h"

using snaplite::settings::Settings;

namespace {

bool HasField(const std::vector<snaplite::settings::FieldError>& errors,
              snaplite::settings::Field field)
{
    for (const auto& e : errors)
        if (e.field == field)
            return true;
    return false;
}

} // namespace

TEST_CASE("R1 默认视频文件名与图片文件名同格式，仅扩展名不同")
{
    SYSTEMTIME t{};
    t.wYear = 2026;
    t.wMonth = 12;
    t.wDay = 28;
    t.wHour = 9;
    t.wMinute = 7;
    t.wSecond = 3;

    CHECK(snaplite::util::DefaultSaveName(t) == L"SnapLite_20261228_090703.png");
    CHECK(snaplite::util::DefaultVideoSaveName(t) == L"SnapLite_20261228_090703.mp4");
    CHECK(snaplite::util::IsValidFileName(snaplite::util::DefaultVideoSaveName(t)));
}

TEST_CASE("R2 视频文件名非法字符与保留名在校验阶段拦截")
{
    using snaplite::util::IsValidFileName;
    CHECK(IsValidFileName(L"录屏.mp4"));
    CHECK_FALSE(IsValidFileName(L"a/b.mp4"));
    CHECK_FALSE(IsValidFileName(L"a*b.mp4"));
    CHECK_FALSE(IsValidFileName(L"CON.mp4"));
    CHECK_FALSE(IsValidFileName(L".mp4"));
    CHECK_FALSE(IsValidFileName(L"   .mp4"));
}

TEST_CASE("R3 默认视频保存目录可注入且自动化创建")
{
    testutil::TempRoot root(L"record_video_folder");
    const std::wstring videos = root.Root() + L"\\Videos";
    snaplite::util::SetVideosDirForTest(videos);

    const std::wstring folder = snaplite::util::DefaultVideoSaveFolder();
    CHECK(folder == videos);
    CHECK(snaplite::paths::FileExists(folder));

    // 去末尾分隔符（盘符根目录保留）
    snaplite::util::SetVideosDirForTest(videos + L"\\");
    CHECK(snaplite::util::DefaultVideoSaveFolder() == videos);

    snaplite::util::SetVideosDirForTest(L"");   // 恢复系统目录，避免影响其它用例
}

TEST_CASE("R4 读取 v1.0.2 旧配置时录制字段保持默认值")
{
    testutil::TempRoot root(L"record_settings_compat");

    const std::string v102 = R"({
        "Hotkey": "Control|Shift|O",
        "Engine": "Tesseract",
        "Language": "chi_sim+eng",
        "RunAtStartup": true,
        "AnnotateColor": 14981941
    })";
    REQUIRE(testutil::WriteText(snaplite::paths::GetSettingsPath(), v102));

    const Settings s = snaplite::settings::Load();
    CHECK(s.hotkey == L"Control|Shift|O");
    CHECK(s.recordHotkey == L"Control|Shift|R");
    CHECK(s.recordFps == 30);
    CHECK(s.recordBitrateMbps == 0);
    CHECK_FALSE(snaplite::settings::ValidateSettings(s).size());
}

TEST_CASE("R5 录制字段保存后原子落盘并可重新读取")
{
    testutil::TempRoot root(L"record_settings_save");

    Settings s;
    s.recordHotkey = L"Alt|R";
    s.recordFps = 24;
    s.recordBitrateMbps = 8;

    REQUIRE(snaplite::settings::Save(s));
    const Settings loaded = snaplite::settings::Load();
    CHECK(loaded.recordHotkey == L"Alt|R");
    CHECK(loaded.recordFps == 24);
    CHECK(loaded.recordBitrateMbps == 8);
    CHECK_FALSE(snaplite::paths::FileExists(snaplite::paths::GetSettingsPath() + L".tmp"));
}

TEST_CASE("R6 无效录制字段单字段回退默认值")
{
    testutil::TempRoot root(L"record_settings_fallback");

    const std::string bad = R"({
        "Hotkey": "Control|Shift|O",
        "RecordHotkey": "Control|Shift|O",
        "RecordFps": 45,
        "RecordBitrateMbps": 99
    })";
    REQUIRE(testutil::WriteText(snaplite::paths::GetSettingsPath(), bad));

    const Settings s = snaplite::settings::Load();
    // 与截图热键冲突 → 回退默认；帧率非四档 → 回退 30；码率越界 → 回退自动
    CHECK(s.recordHotkey == L"Control|Shift|R");
    CHECK(s.recordFps == 30);
    CHECK(s.recordBitrateMbps == 0);
}

TEST_CASE("R7 录制热键与帧率校验")
{
    using snaplite::settings::Field;
    using snaplite::settings::IsValidRecordFps;
    using snaplite::settings::ValidateSettings;

    CHECK(IsValidRecordFps(15));
    CHECK(IsValidRecordFps(24));
    CHECK(IsValidRecordFps(30));
    CHECK(IsValidRecordFps(60));
    CHECK_FALSE(IsValidRecordFps(0));
    CHECK_FALSE(IsValidRecordFps(45));

    Settings s;
    CHECK_FALSE(HasField(ValidateSettings(s), Field::RecordHotkey));

    s.recordHotkey = s.hotkey;          // 两个全局热键注册必然冲突
    CHECK(HasField(ValidateSettings(s), Field::RecordHotkey));

    s.recordHotkey = L"R";              // 无修饰键，解析失败
    CHECK(HasField(ValidateSettings(s), Field::RecordHotkey));

    s.recordHotkey = L"Alt|R";
    s.recordFps = 45;
    CHECK(HasField(ValidateSettings(s), Field::RecordHotkey));
}

// === 第 2 步核心链路：纯逻辑用例 ==========================================
// 抓帧（GDI）、编码（Media Foundation）、窗口交互均需 Windows 环境，
// 由 doc/TEST.md 第七节的 Windows 端人工验收清单覆盖；以下只测平台无关逻辑。

TEST_CASE("R8 偶数对齐：奇数宽高向下取偶、1 归下限 2、负坐标与极大值不溢出")
{
    using snaplite::record::AlignEvenDim;
    using snaplite::record::AlignEvenRect;
    using snaplite::capture::Rect;

    CHECK(AlignEvenDim(1920) == 1920);
    CHECK(AlignEvenDim(1921) == 1920);
    CHECK(AlignEvenDim(3) == 2);
    CHECK(AlignEvenDim(2) == 2);
    CHECK(AlignEvenDim(1) == 2);
    CHECK(AlignEvenDim(0) == 2);
    CHECK(AlignEvenDim(-7) == 2);
    CHECK(AlignEvenDim(INT_MAX) == INT_MAX - 1);

    // 只规整宽高，x/y 保持屏幕 DC 绝对坐标（可为负）
    const Rect r = AlignEvenRect(Rect{-1920, -1080, 641, 481});
    CHECK(r.x == -1920);
    CHECK(r.y == -1080);
    CHECK(r.w == 640);
    CHECK(r.h == 480);
    CHECK(r.Right() == -1280);
}

TEST_CASE("R9 屏幕 DC 绝对坐标 → 整屏位图局部坐标（虚拟屏左上为负）")
{
    using snaplite::capture::VirtualScreen;
    using snaplite::capture::Rect;
    const VirtualScreen vs{Rect{-1920, -300, 3840, 1080}};

    const Rect local = snaplite::capture::ToVirtualScreenLocal(Rect{-1920, -300, 640, 480}, vs);
    CHECK(local.x == 0);
    CHECK(local.y == 0);
    CHECK(local.w == 640);
    CHECK(local.h == 480);

    const Rect right = snaplite::capture::ToVirtualScreenLocal(Rect{0, 100, 320, 240}, vs);
    CHECK(right.x == 1920);
    CHECK(right.y == 400);
    CHECK(right.w == 320);
    CHECK(right.h == 240);

    // 单显示器（bounds 原点为 0）时结果不变
    const VirtualScreen single{Rect{0, 0, 1920, 1080}};
    const Rect same = snaplite::capture::ToVirtualScreenLocal(Rect{10, 20, 100, 50}, single);
    CHECK(same.x == 10);
    CHECK(same.y == 20);
}

TEST_CASE("R10 帧时间戳按帧序号计算，四档帧率精确且无累积误差")
{
    using snaplite::record::FrameTimestampHns;
    using snaplite::record::FrameDurationHns;
    using snaplite::record::kHnsPerSecond;

    const int fpsList[] = {15, 24, 30, 60};
    for (const int fps : fpsList)
    {
        CHECK(FrameDurationHns(fps) == kHnsPerSecond / fps);
        for (const uint64_t i : {uint64_t(0), uint64_t(1), uint64_t(7), uint64_t(29),
                                 uint64_t(60), uint64_t(1799), uint64_t(100000)})
            CHECK(FrameTimestampHns(i, fps) == static_cast<int64_t>(i * kHnsPerSecond / fps));
    }
    // 暂停不按墙钟跳号：恢复后仍按 written_ 连续，第 N 帧时间戳只由 N 决定
    CHECK(FrameTimestampHns(90, 30) == 3 * kHnsPerSecond);
    CHECK(FrameTimestampHns(91, 30) - FrameTimestampHns(90, 30) == FrameDurationHns(30));
    CHECK(FrameTimestampHns(0, 0) == 0);
    CHECK(FrameTimestampHns(100, -30) == 0);
}

TEST_CASE("R11 有界队列：容量 3、满时丢最旧、FIFO 与 dropped 计数")
{
    using snaplite::record::BoundedQueue;
    using snaplite::record::kQueueCapacity;
    BoundedQueue<int> q;
    CHECK(q.Capacity() == kQueueCapacity);
    CHECK(q.Empty());
    CHECK(q.Dropped() == 0);

    CHECK_FALSE(q.Push(1));
    CHECK_FALSE(q.Push(2));
    CHECK_FALSE(q.Push(3));
    CHECK(q.Size() == 3);
    CHECK(q.Front() != nullptr);
    CHECK(*q.Front() == 1);

    CHECK(q.Push(4));                 // 丢最旧的 1
    CHECK(q.Dropped() == 1);
    CHECK(*q.Front() == 2);
    CHECK(q.Push(5));                 // 丢最旧的 2
    CHECK(q.Dropped() == 2);

    int v = 0;
    CHECK(q.Pop(v)); CHECK(v == 3);
    CHECK(q.Pop(v)); CHECK(v == 4);
    CHECK(q.Pop(v)); CHECK(v == 5);
    CHECK_FALSE(q.Pop(v));
    CHECK(q.Empty());
    CHECK(q.Dropped() == 2);          // Clear 与 Pop 不影响丢帧累计
    q.Clear();
    CHECK(q.Empty());
}

TEST_CASE("R12 录制状态机：正常、暂停恢复、放弃与非法事件")
{
    using snaplite::record::State;
    using snaplite::record::Event;
    using snaplite::record::ApplyEvent;

    CHECK(ApplyEvent(State::Idle, Event::StartOk) == State::Recording);
    CHECK(ApplyEvent(State::Idle, Event::StartFail) == State::Failed);
    CHECK(ApplyEvent(State::Recording, Event::Pause) == State::Paused);
    CHECK(ApplyEvent(State::Paused, Event::Resume) == State::Recording);
    CHECK(ApplyEvent(State::Recording, Event::Stop) == State::Stopping);
    CHECK(ApplyEvent(State::Paused, Event::Discard) == State::Stopping);
    CHECK(ApplyEvent(State::Stopping, Event::Complete) == State::Finished);
    CHECK(ApplyEvent(State::Stopping, Event::CompleteFail) == State::Failed);

    // 非法事件保持原状态：不重复启动、不在停止中再次暂停、终态不变
    CHECK(ApplyEvent(State::Recording, Event::StartOk) == State::Recording);
    CHECK(ApplyEvent(State::Paused, Event::Pause) == State::Paused);
    CHECK(ApplyEvent(State::Stopping, Event::Stop) == State::Stopping);
    CHECK(ApplyEvent(State::Finished, Event::Pause) == State::Finished);
    CHECK(ApplyEvent(State::Idle, Event::Resume) == State::Idle);
}

TEST_CASE("R13 自动码率：2..12 Mbps 钳制，非法参数取下限")
{
    using snaplite::record::AutoBitrate;
    CHECK(AutoBitrate(320, 240, 15) == 2'000'000u);       // 低分辨率取下限
    CHECK(AutoBitrate(1920, 1080, 30) == 9'331'200u);     // 1920*1080*30*0.15
    CHECK(AutoBitrate(3840, 2160, 60) == 12'000'000u);    // 4K 取上限
    CHECK(AutoBitrate(0, 1080, 30) == 2'000'000u);
    CHECK(AutoBitrate(1920, -1, 30) == 2'000'000u);
    CHECK(AutoBitrate(1920, 1080, 0) == 2'000'000u);
}

TEST_CASE("R14 控制条计时文本 HH:MM:SS")
{
    using snaplite::record::FormatElapsed;
    CHECK(FormatElapsed(0) == L"00:00:00");
    CHECK(FormatElapsed(9) == L"00:00:09");
    CHECK(FormatElapsed(61) == L"00:01:01");
    CHECK(FormatElapsed(3661) == L"01:01:01");
    CHECK(FormatElapsed(-5) == L"00:00:00");
}

TEST_CASE("R15 一次录制的配置闭环：对齐 → 码率 → 时间戳 → 计时")
{
    using namespace snaplite::record;
    const snaplite::capture::Rect region = AlignEvenRect({-1920, -300, 1921, 1081});
    CHECK(region.w == 1920);
    CHECK(region.h == 1080);
    CHECK(region.w % 2 == 0 && region.h % 2 == 0);

    constexpr int fps = 30;
    const uint32_t bitrate = AutoBitrate(region.w, region.h, fps);
    CHECK(bitrate >= 2'000'000u && bitrate <= 12'000'000u);

    const uint64_t frames = static_cast<uint64_t>(fps) * 12;   // 录制 12 秒
    CHECK(FrameTimestampHns(frames, fps) == 12 * kHnsPerSecond);
    CHECK(FormatElapsed(FrameTimestampHns(frames, fps) / kHnsPerSecond) == L"00:00:12");
}
