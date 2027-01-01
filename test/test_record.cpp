// v1.0.3 区域录制 · 第 1 步基础能力纯逻辑用例（v1.0.4 增补录制设置 / 音频时间轴用例）
// 覆盖：默认视频文件名/目录、文件名校验、录制设置字段读写与向后兼容、录制热键校验、
// 画质档位、声音来源、保存路径与文件名强校验、AAC 时间轴与混音饱和。
// 注意：Media Foundation 编码、WASAPI 采集与窗口交互需 Windows 实机验收（见 doc/TEST.md）。
#include <doctest/doctest.h>

#include <climits>
#include <cstdint>
#include <string>
#include <vector>

#include "capture/Geometry.h"
#include "capture/ScreenShot.h"
#include "record/AudioLevel.h"
#include "record/PointerHighlight.h"
#include "record/RecordMath.h"
#include "record/RecordOptions.h"
#include "record/RecordOverlayLayout.h"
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
    CHECK(region.w % 2 == 0);
    CHECK(region.h % 2 == 0);

    constexpr int fps = 30;
    const uint32_t bitrate = AutoBitrate(region.w, region.h, fps);
    CHECK(bitrate >= 2'000'000u);
    CHECK(bitrate <= 12'000'000u);

    const uint64_t frames = static_cast<uint64_t>(fps) * 12;   // 录制 12 秒
    CHECK(FrameTimestampHns(frames, fps) == 12 * kHnsPerSecond);
    CHECK(FormatElapsed(FrameTimestampHns(frames, fps) / kHnsPerSecond) == L"00:00:12");
}

TEST_CASE("R16 录制控制条左上角定位：上方外侧、贴顶时放内侧、右边钳制、多屏负坐标")
{
    using namespace snaplite::record;
    const snaplite::capture::Rect work{0, 0, 1920, 1080};

    const auto above = PlaceBarTopLeft({500, 300, 400, 300}, {330, 34}, work, 6);
    CHECK(above.x == 500);
    CHECK(above.y == 260);
    CHECK(above.w == 330);
    CHECK(above.h == 34);

    const auto inside = PlaceBarTopLeft({500, 20, 400, 300}, {330, 34}, work, 6);
    CHECK(inside.x == 500);
    CHECK(inside.y == 26);

    const auto clamped = PlaceBarTopLeft({1800, 300, 100, 100}, {330, 34}, work, 6);
    CHECK(clamped.x == 1920 - 330);

    const snaplite::capture::Rect workLeft{-1920, 0, 1920, 1080};
    const auto negative = PlaceBarTopLeft({-1000, 300, 400, 300}, {330, 34}, workLeft, 6);
    CHECK(negative.x == -1000);
    CHECK(negative.y == 260);
}

// === v1.0.4 录制设置与声音：纯逻辑用例 =====================================

TEST_CASE("R17 画质档位：三档帧率 / 码率上限 / AAC 码率与默认最小文件")
{
    using namespace snaplite::record;
    const QualityInfo minInfo = QualityInfoFor(QualityPreset::MinFile);
    CHECK(minInfo.label == std::wstring(L"最小文件"));
    CHECK(minInfo.fps == 24);
    CHECK(minInfo.bitrateCapMbps == 2);
    CHECK(minInfo.aacKbps == 96);
    CHECK(std::wstring(minInfo.comboText).find(L"最小文件") != std::wstring::npos);

    const QualityInfo balanced = QualityInfoFor(QualityPreset::Balanced);
    CHECK(balanced.fps == 30);
    CHECK(balanced.bitrateCapMbps == 4);
    CHECK(balanced.aacKbps == 128);

    const QualityInfo hd = QualityInfoFor(QualityPreset::Hd);
    CHECK(hd.fps == 30);
    CHECK(hd.bitrateCapMbps == 8);
    CHECK(hd.aacKbps == 160);

    // 枚举与下拉下标互逆
    for (int i = 0; i <= 2; ++i)
        CHECK(QualityIndexFor(QualityPresetFromIndex(i)) == i);
    CHECK(QualityPresetFromIndex(0) == QualityPreset::MinFile);
    CHECK(QualityIndexFor(QualityPreset::MinFile) == 0);   // 默认档位
}

TEST_CASE("R18 声音来源：标签 / 说明与下拉顺序映射")
{
    using namespace snaplite::record;
    const AudioModeInfo off = AudioModeInfoFor(AudioMode::Off);
    CHECK(off.label == std::wstring(L"关闭"));
    CHECK(std::wstring(off.detail).find(L"不录制声音") != std::wstring::npos);

    const AudioModeInfo sys = AudioModeInfoFor(AudioMode::System);
    CHECK(sys.label == std::wstring(L"系统声音"));
    CHECK(std::wstring(sys.comboText).find(L"默认播放设备回环") != std::wstring::npos);

    const AudioModeInfo mic = AudioModeInfoFor(AudioMode::Mic);
    CHECK(mic.label == std::wstring(L"麦克风"));
    CHECK(std::wstring(mic.detail).find(L"默认麦克风设备") != std::wstring::npos);

    const AudioModeInfo both = AudioModeInfoFor(AudioMode::Both);
    CHECK(both.label == std::wstring(L"系统声音 + 麦克风"));
    CHECK(std::wstring(both.detail).find(L"回声") != std::wstring::npos);

    CHECK(AudioSourceFromComboIndex(0) == AudioMode::System);
    CHECK(AudioSourceFromComboIndex(1) == AudioMode::Mic);
    CHECK(AudioSourceFromComboIndex(2) == AudioMode::Both);
    CHECK(AudioSourceComboIndex(AudioMode::System) == 0);
    CHECK(AudioSourceComboIndex(AudioMode::Mic) == 1);
    CHECK(AudioSourceComboIndex(AudioMode::Both) == 2);
}

TEST_CASE("R19 保存位置校验：只接受合法 Windows 绝对路径")
{
    using namespace snaplite::record;
    CHECK(ValidateRecordDir(L"C:\\Users\\Administrator\\Videos").empty());
    CHECK(ValidateRecordDir(L"  D:\\录屏  ").empty());          // 两端空白自动去除
    CHECK(ValidateRecordDir(L"D:/录屏").empty());
    CHECK(ValidateRecordDir(L"\\\\server\\share\\dir").empty()); // UNC 路径

    CHECK_FALSE(ValidateRecordDir(L"").empty());
    CHECK_FALSE(ValidateRecordDir(L"   ").empty());
    CHECK_FALSE(ValidateRecordDir(L"Videos").empty());          // 相对路径
    CHECK_FALSE(ValidateRecordDir(L"C:Videos").empty());        // 缺分隔符
    CHECK_FALSE(ValidateRecordDir(L"C:\\a<b").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:\\a?b").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:\\a\"b").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:\\a|b").empty());
    CHECK_FALSE(ValidateRecordDir(L"C:\\a:b").empty());         // 盘符后不允许冒号
    CHECK_FALSE(ValidateRecordDir(L"C:\\\\a").empty());         // 连续分隔符
    CHECK_FALSE(ValidateRecordDir(std::wstring(L"C:\\a") + wchar_t(1)).empty());
}

TEST_CASE("R20 文件名校验：非法字符 / 缺少 .mp4 / 保留名 / 仅扩展名均在设置阶段拦截")
{
    using namespace snaplite::record;
    CHECK(ValidateRecordFileName(L"SnapLite_20261231_193631.mp4").empty());
    CHECK(ValidateRecordFileName(L"录屏.mp4").empty());
    CHECK(ValidateRecordFileName(L"  a.b.MP4  ").empty());      // 扩展名不区分大小写

    CHECK_FALSE(ValidateRecordFileName(L"").empty());
    CHECK_FALSE(ValidateRecordFileName(L"   ").empty());
    CHECK_FALSE(ValidateRecordFileName(L"录屏").empty());       // 缺少 .mp4
    CHECK_FALSE(ValidateRecordFileName(L"录屏.avi").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a/b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a\\b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a*b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a?b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a:b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a\"b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a|b.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L".mp4").empty());       // 只有扩展名
    CHECK_FALSE(ValidateRecordFileName(L"   .mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"CON.mp4").empty());    // 保留名
    CHECK_FALSE(ValidateRecordFileName(L"con.MP4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"COM1.mp4").empty());
    CHECK_FALSE(ValidateRecordFileName(L"a.mp4.").empty());     // 末尾多点
    CHECK_FALSE(ValidateRecordFileName(std::wstring(L"a.mp4") + wchar_t(7)).empty());
}

TEST_CASE("R21 路径拼接：去末尾分隔符、保留盘符根目录、支持正斜杠")
{
    using namespace snaplite::record;
    CHECK(JoinRecordPath(L"C:\\Users\\Administrator\\Videos\\", L"a.mp4") ==
          L"C:\\Users\\Administrator\\Videos\\a.mp4");
    CHECK(JoinRecordPath(L"C:\\", L"a.mp4") == L"C:\\a.mp4");
    CHECK(JoinRecordPath(L"D:/录屏/", L"b.mp4") == L"D:/录屏/b.mp4");
    CHECK(JoinRecordPath(L"  C:\\V  ", L"  c.mp4  ") == L"C:\\V\\c.mp4");
    CHECK(JoinRecordPath(L"", L"x.mp4") == L"x.mp4");
    CHECK(TrimDirSeparators(L"C:\\") == L"C:\\");
    CHECK(TrimDirSeparators(L"C:\\a\\b\\\\") == L"C:\\a\\b");
    CHECK(TrimText(L"  abc  ") == L"abc");
}

TEST_CASE("R22 AAC 音频时间轴按采样帧计算，暂停不跳号；混音饱和不溢出")
{
    using namespace snaplite::record;
    CHECK(kAudioSampleRate == 48000);
    CHECK(kAudioChunkFrames == 480);
    CHECK(AudioTimestampHns(0) == 0);
    CHECK(AudioTimestampHns(480) == 100'000);             // 10 ms = 100,000 * 100ns
    CHECK(AudioTimestampHns(48000) == 10'000'000);        // 1 s
    CHECK(AudioTimestampHns(48001) - AudioTimestampHns(48000) == 208);  // 10^7/48000 = 208.33
    CHECK(AudioTimestampHns(1000, 0) == 0);
    CHECK(AudioTimestampHns(1000, -48000) == 0);
    // 极大采样序号饱和到 INT64_MAX，不溢出为负数
    CHECK(AudioTimestampHns(UINT64_MAX) == INT64_MAX);

    CHECK(MixPcmSample(0.0f, 0.0f) == 0);
    CHECK(MixPcmSample(0.5f, 0.25f) == 24575);            // 0.75 * 32767
    CHECK(MixPcmSample(1.5f, 0.0f) == 32767);             // 正溢出钳制
    CHECK(MixPcmSample(-2.0f, 0.0f) == -32768);           // 负溢出钳制
    CHECK(MixPcmSample(0.8f, 0.8f) == 32767);             // 双声道混合后仍饱和
}

TEST_CASE("R23 RecordOptions 默认值与默认文件名格式（v1.0.7 入口分离）")
{
    using namespace snaplite::record;
    const RecordOptions defaults;
    CHECK(defaults.dir.empty());
    CHECK(defaults.fileName.empty());
    CHECK(defaults.quality == QualityPreset::MinFile);
    CHECK(defaults.audio == AudioMode::Off);
    CHECK_FALSE(defaults.pointerHighlight);

    const std::wstring name = DefaultFileName();
    REQUIRE(name.size() == 28u);                          // SnapLite_yyyyMMdd_HHmmss.mp4
    CHECK(name.rfind(L"SnapLite_", 0) == 0);
    CHECK(name.substr(name.size() - 4) == L".mp4");
    for (size_t i = 9; i < name.size() - 4; ++i)
    {
        if (i == 17)
            CHECK(name[i] == L'_');
        else
        {
            CHECK(name[i] >= L'0');
            CHECK(name[i] <= L'9');
        }
    }
    CHECK(ValidateRecordFileName(name).empty());
}

// === v1.0.7 录制设置浮层定位：纯逻辑用例 R25–R27 =====================

TEST_CASE("R25 PlacePopoverNear 优先放在控制条下方，下方空间不足转上方")
{
    using namespace snaplite::record;
    const snaplite::capture::Rect work{0, 0, 1920, 1080};
    const snaplite::capture::Size pop{380, 420};

    // 控制条在左上方、下方空间充足 → 紧贴下方，间距默认 8
    const auto below = PlacePopoverNear({500, 300, 330, 34}, pop, work);
    CHECK(below.x == 500);
    CHECK(below.y == 300 + 34 + 8);
    CHECK(below.w == 380);
    CHECK(below.h == 420);

    // 下方放不下（742 + 420 > 1080）→ 转到控制条上方
    const auto above = PlacePopoverNear({500, 700, 330, 34}, pop, work);
    CHECK(above.x == 500);
    CHECK(above.y == 700 - 420 - 8);
    CHECK(above.w == 380);
    CHECK(above.h == 420);
}

TEST_CASE("R26 PlacePopoverNear 横坐标在工作区内夹取（左右边界与浮层过宽）")
{
    using namespace snaplite::record;
    const snaplite::capture::Rect work{0, 0, 1920, 1080};
    const snaplite::capture::Size pop{380, 420};

    // 靠右：控制条 x=1800 → x 夹到 1920-380=1540
    const auto clampedRight = PlacePopoverNear({1800, 300, 330, 34}, pop, work);
    CHECK(clampedRight.x == 1920 - 380);
    CHECK(clampedRight.y == 300 + 34 + 8);

    // 靠左：控制条 x=-100 → x 夹到工作区左边界 0
    const auto clampedLeft = PlacePopoverNear({-100, 300, 100, 34}, pop, work);
    CHECK(clampedLeft.x == 0);

    // 浮层比工作区还宽：贴左边，不产生负坐标
    const snaplite::capture::Rect narrow{100, 0, 200, 600};
    const auto tooWide = PlacePopoverNear({120, 100, 80, 34}, {380, 420}, narrow);
    CHECK(tooWide.x == 100);

    // 多屏负坐标工作区
    const snaplite::capture::Rect workLeft{-1920, 0, 1920, 1080};
    const auto negative = PlacePopoverNear({-1000, 300, 330, 34}, pop, workLeft);
    CHECK(negative.x == -1000);
    CHECK(negative.y == 300 + 34 + 8);
}

TEST_CASE("R27 PlacePopoverNear 支持自定义间距与贴底判定边界")
{
    using namespace snaplite::record;
    const snaplite::capture::Rect work{0, 0, 1920, 1080};
    const snaplite::capture::Size pop{380, 420};

    // 自定义 gap=16
    const auto gap16 = PlacePopoverNear({100, 100, 330, 34}, pop, work, 16);
    CHECK(gap16.y == 100 + 34 + 16);

    // 刚好贴底（y+gap+h == work.Bottom()）仍算下方可放
    const auto exactFit = PlacePopoverNear({100, 1080 - 420 - 8 - 34, 330, 34}, pop, work, 8);
    CHECK(exactFit.y == 1080 - 420);

    // 再低 1 像素就转上方
    const int yJustLow = 1080 - 420 - 8 - 34 + 1;
    const auto fallbackAbove = PlacePopoverNear({100, yJustLow, 330, 34}, pop, work, 8);
    CHECK(fallbackAbove.y == yJustLow - 420 - 8);
}


// === v1.0.7 音量电平与指针高亮：纯逻辑用例 R28–R29 =======================

TEST_CASE("R28 ComputeRms 归一化电平：静音为 0、满幅约为 1、空输入返回 0")
{
    using namespace snaplite::record;
    CHECK(ComputeRms(nullptr, 0) == 0.0f);
    CHECK(ComputeRms(nullptr, 10) == 0.0f);
    const int16_t silent[4] = {0, 0, 0, 0};
    CHECK(ComputeRms(silent, 0) == 0.0f);
    CHECK(ComputeRms(silent, 2) == 0.0f);

    // 双声道各 2 帧全满幅 → RMS = 1.0
    const int16_t full[4] = {32767, 32767, -32768, -32768};
    const float fullRms = ComputeRms(full, 2);
    CHECK(fullRms > 0.99f);
    CHECK(fullRms <= 1.0f);

    // 半幅正弦近似：电平落在 0..1 且随幅度增大
    const int16_t half[4] = {8192, 8192, 8192, 8192};
    const float halfRms = ComputeRms(half, 2);
    CHECK(halfRms > 0.0f);
    CHECK(halfRms < fullRms);
}

TEST_CASE("R29 DrawPointerRing 真实像素混合：中心变化、四角不变、越界裁剪安全")
{
    using namespace snaplite::record;
    // 8x8 BGRA32 全 0 缓冲区，stride = 8*4 = 32 字节
    constexpr int w = 8, h = 8, stride = w * 4;
    std::vector<uint8_t> buf(static_cast<size_t>(stride) * h, 0);

    // radius=3（<=3 时内半径取 0，中心像素也会被混合）
    DrawPointerRing(buf.data(), w, h, stride, 4, 4, 3, 0.5f);

    auto at = [](std::vector<uint8_t>& b, int rowStride, int x, int y) -> const uint8_t* {
        return b.data() + static_cast<size_t>(y) * static_cast<size_t>(rowStride) +
               static_cast<size_t>(x) * 4;
    };
    // 中心像素已从 0 变为混合色（B=0xE3, G=0x3F, R=0x4B 的一半）
    CHECK(at(buf, stride, 4, 4)[0] > 0);
    CHECK(at(buf, stride, 4, 4)[1] > 0);
    CHECK(at(buf, stride, 4, 4)[2] > 0);
    // 四角距中心平方距离 32 > 9，必须保持全 0
    for (const auto& corner : {std::pair{0, 0}, std::pair{7, 0}, std::pair{0, 7}, std::pair{7, 7}})
    {
        const uint8_t* p = at(buf, stride, corner.first, corner.second);
        CHECK(p[0] == 0);
        CHECK(p[1] == 0);
        CHECK(p[2] == 0);
        CHECK(p[3] == 0);
    }

    // 大半径且圆心贴近画面角落：自动裁剪，不越界崩溃；环只覆盖界内部分
    constexpr int bigW = 40, bigH = 40, bigStride = bigW * 4;
    std::vector<uint8_t> big(static_cast<size_t>(bigStride) * bigH, 0);
    DrawPointerRing(big.data(), bigW, bigH, bigStride, 2, 2, 16, 0.5f);
    // 圆心 (2,2) 距离平方 0 < 内半径 13²，内孔保持全 0
    CHECK(at(big, bigStride, 2, 2)[0] == 0);
    // (2, 2+15) 距圆心 15 ∈ [13,16]，位于界内环上，应被混合
    CHECK(at(big, bigStride, 2, 17)[0] > 0);
    // 环上但超出画面左边的像素不存在于缓冲区：最左侧一列未越界访问且距圆心恰在环上的
    // (0, 13) 距圆心 sqrt(4+121)≈11.18 < 13 为内孔，不应被改写
    CHECK(at(big, bigStride, 0, 13)[0] == 0);

    // 空指针 / 非法尺寸 / 非正参数安全返回
    DrawPointerRing(nullptr, bigW, bigH, bigStride, 0, 0, 3, 0.5f);
    DrawPointerRing(big.data(), 0, bigH, bigStride, 0, 0, 3, 0.5f);
    DrawPointerRing(big.data(), bigW, bigH, bigStride, 0, 0, 0, 0.5f);
    DrawPointerRing(big.data(), bigW, bigH, bigStride, 0, 0, 3, 0.0f);
}

// === v1.0.7 审查修复：目标文件存在性拦截 & 快捷键语义重复校验 R30–R31 ============

TEST_CASE("R30 ValidateRecordTarget 拦截已存在目标文件，仅语法合法且不存在时通过")
{
    using namespace snaplite::record;
    testutil::TempRoot root(L"record_target");

    const std::wstring dir = root.Root() + L"\\Videos";
    REQUIRE(snaplite::paths::EnsureDir(dir));

    // 语法错误优先返回对应错误
    CHECK_FALSE(ValidateRecordTarget(L"", L"a.mp4").empty());
    CHECK_FALSE(ValidateRecordTarget(dir, L"a.avi").empty());

    // 目标不存在 → 通过
    CHECK(ValidateRecordTarget(dir, L"new.mp4").empty());

    // 目标已存在（0 字节也要拦截，避免启动失败时被误删）→ 返回明确错误
    const std::wstring existing = dir + L"\\exists.mp4";
    REQUIRE(testutil::WriteText(existing, ""));
    const std::wstring err = ValidateRecordTarget(dir, L"exists.mp4");
    CHECK_FALSE(err.empty());
    CHECK(err.find(L"已存在") != std::wstring::npos);
    CHECK(snaplite::paths::FileExists(existing));
}

TEST_CASE("R31 ValidateSettings 快捷键重复按语义（大小写/别名）判断")
{
    using namespace snaplite::settings;
    Settings s;
    s.hotkey = L"Control|Shift|O";
    s.recordHotkey = L"Control|Shift|R";
    CHECK_FALSE(HasField(ValidateSettings(s), Field::RecordHotkey));

    // 仅大小写不同，语义相同 → 必须报重复
    s.recordHotkey = L"control|shift|o";
    const auto lowerDup = ValidateSettings(s);
    CHECK(HasField(lowerDup, Field::RecordHotkey));
}
