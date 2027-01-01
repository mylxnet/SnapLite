#pragma once

// v1.0.4 录制设置 · 与平台无关的纯逻辑（无 Windows 头 / MF 头，便于 doctest 直接覆盖）
// 覆盖：画质档位表、声音来源、保存位置 / 文件名校验、路径拼接、AAC 音频时间轴。

#include <cstdint>
#include <cwchar>
#include <string>

namespace snaplite::record {

// 录制画质档位（默认最小文件）
enum class QualityPreset { MinFile = 0, Balanced = 1, Hd = 2 };

// 声音来源（开关关闭时 AudioMode::Off，不记忆）
enum class AudioMode { Off = 0, System = 1, Mic = 2, Both = 3 };

// 音频流统一规格：48 kHz 双声道 16-bit PCM → AAC
constexpr int kAudioSampleRate = 48000;
constexpr int kAudioChannels = 2;
constexpr int kAudioBitsPerSample = 16;
constexpr int kAudioBytesPerFrame = kAudioChannels * kAudioBitsPerSample / 8;   // 4 字节
constexpr int kAudioChunkFrames = 480;                                          // 10 ms 一块
constexpr int kAudioBytesPerSecond = kAudioSampleRate * kAudioBytesPerFrame;    // 192000

struct QualityInfo
{
    QualityPreset preset = QualityPreset::MinFile;
    const wchar_t* label = L"最小文件";
    const wchar_t* comboText = L"最小文件（24 FPS · 上限约 2 Mbps · AAC 96 kbps）";
    const wchar_t* detail = L"最小文件：H.264 高压缩 VBR · 24 FPS · 码率上限约 2 Mbps · AAC 96 kbps（推荐）";
    int fps = 24;
    int bitrateCapMbps = 2;
    int aacKbps = 96;
};

inline QualityInfo QualityInfoFor(QualityPreset preset)
{
    switch (preset)
    {
    case QualityPreset::Balanced:
        return QualityInfo{QualityPreset::Balanced, L"均衡",
                           L"均衡（30 FPS · 上限约 4 Mbps · AAC 128 kbps）",
                           L"均衡：H.264 VBR · 30 FPS · 码率上限约 4 Mbps · AAC 128 kbps",
                           30, 4, 128};
    case QualityPreset::Hd:
        return QualityInfo{QualityPreset::Hd, L"高清",
                           L"高清（30 FPS · 上限约 8 Mbps · AAC 160 kbps）",
                           L"高清：H.264 VBR · 30 FPS · 码率上限约 8 Mbps · AAC 160 kbps",
                           30, 8, 160};
    case QualityPreset::MinFile:
    default:
        return QualityInfo{};
    }
}

inline QualityPreset QualityPresetFromIndex(int index)
{
    switch (index)
    {
    case 1: return QualityPreset::Balanced;
    case 2: return QualityPreset::Hd;
    default: return QualityPreset::MinFile;
    }
}

inline int QualityIndexFor(QualityPreset preset)
{
    switch (preset)
    {
    case QualityPreset::Balanced: return 1;
    case QualityPreset::Hd: return 2;
    default: return 0;
    }
}

struct AudioModeInfo
{
    AudioMode mode = AudioMode::Off;
    const wchar_t* label = L"关闭";
    const wchar_t* comboText = L"";
    const wchar_t* detail = L"不录制声音（生成静音 MP4）";
};

inline AudioModeInfo AudioModeInfoFor(AudioMode mode)
{
    switch (mode)
    {
    case AudioMode::System:
        return AudioModeInfo{AudioMode::System, L"系统声音",
                             L"系统声音（默认播放设备回环）",
                             L"系统声音：WASAPI 回环录制默认播放设备的声音"};
    case AudioMode::Mic:
        return AudioModeInfo{AudioMode::Mic, L"麦克风",
                             L"麦克风（默认录音设备）",
                             L"麦克风：WASAPI 录制默认麦克风设备"};
    case AudioMode::Both:
        return AudioModeInfo{AudioMode::Both, L"系统声音 + 麦克风",
                             L"两者混合（系统声音 + 麦克风）",
                             L"两者混合：系统声音 + 麦克风混音后写入 AAC（注意避免扬声器回声）"};
    case AudioMode::Off:
    default:
        return AudioModeInfo{};
    }
}

// 组合框顺序与 AudioMode 一致：系统声音 / 麦克风 / 两者混合
inline AudioMode AudioSourceFromComboIndex(int index)
{
    switch (index)
    {
    case 1: return AudioMode::Mic;
    case 2: return AudioMode::Both;
    default: return AudioMode::System;
    }
}

inline int AudioSourceComboIndex(AudioMode mode)
{
    switch (mode)
    {
    case AudioMode::Mic: return 1;
    case AudioMode::Both: return 2;
    default: return 0;
    }
}

// 录制选项：目录、文件名、画质档位、声音来源；每次打开对话框重新填写，不记忆
struct RecordOptions
{
    std::wstring dir;
    std::wstring fileName;
    QualityPreset quality = QualityPreset::MinFile;
    AudioMode audio = AudioMode::Off;
    bool pointerHighlight = false;   // 新增字段
};

// 默认文件名 SnapLite_yyyyMMdd_HHmmss.mp4（取本地时间）
std::wstring DefaultFileName();

inline bool IsSpaceChar(wchar_t c)
{
    switch (c)
    {
    case L' ':
    case L'\t':
    case L'\n':
    case L'\v':
    case L'\f':
    case L'\r':
    case 0x00A0:
    case 0x3000:
        return true;
    default:
        return false;
    }
}

inline std::wstring TrimText(const std::wstring& text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && IsSpaceChar(text[begin]))
        ++begin;
    while (end > begin && IsSpaceChar(text[end - 1]))
        --end;
    return text.substr(begin, end - begin);
}

// 去掉末尾的 \ 或 /（盘符根目录 C:\ 保留）
inline std::wstring TrimDirSeparators(std::wstring dir)
{
    while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/'))
        dir.pop_back();
    return dir;
}

inline std::wstring JoinRecordPath(const std::wstring& dir, const std::wstring& name)
{
    const std::wstring d = TrimDirSeparators(TrimText(dir));
    const std::wstring n = TrimText(name);
    if (d.empty())
        return n;
    if (d.back() == L'\\' || d.back() == L'/')
        return d + n;
    // 沿用用户输入的分隔符风格：纯正斜杠路径继续用正斜杠，其余用反斜杠
    const bool forwardOnly = d.find(L'/') != std::wstring::npos &&
                             d.find(L'\\') == std::wstring::npos;
    return d + (forwardOnly ? L"/" : L"\\") + n;
}

// 保存目录校验：空串 = 通过，否则返回给用户看的中文原因与修正建议
inline std::wstring ValidateRecordDir(const std::wstring& raw)
{
    const std::wstring dir = TrimText(raw);
    if (dir.empty())
        return L"请填写保存位置，例如 C:\\Users\\Administrator\\Videos";

    const bool driveAbs = dir.size() >= 3 &&
                          ((dir[0] >= L'A' && dir[0] <= L'Z') || (dir[0] >= L'a' && dir[0] <= L'z')) &&
                          dir[1] == L':' && (dir[2] == L'\\' || dir[2] == L'/');
    const bool unc = dir.size() >= 3 && dir[0] == L'\\' && dir[1] == L'\\' &&
                     dir[2] != L'\\' && dir[2] != L'/';
    if (!driveAbs && !unc)
        return L"保存位置需为合法 Windows 绝对路径（以盘符开头，如 C:\\Users\\Administrator\\Videos）";

    for (wchar_t c : dir)
    {
        if (c < 0x20 || c == 0x7F)
            return L"保存位置不能包含控制字符";
        switch (c)
        {
        case L'<':
        case L'>':
        case L'"':
        case L'|':
        case L'?':
        case L'*':
            return L"保存位置不能包含 < > \" | ? * 等字符";
        default:
            break;
        }
    }
    // 盘符后面的冒号只允许出现在位置 1
    for (size_t i = 2; i < dir.size(); ++i)
    {
        if (dir[i] == L':')
            return L"保存位置需为合法 Windows 绝对路径（盘符后不要再出现冒号）";
    }
    // 路径里出现 \\ 连续分隔符（UNC 开头除外）通常是笔误
    const size_t startCheck = unc ? 2 : 0;
    for (size_t i = startCheck + 1; i < dir.size(); ++i)
    {
        if ((dir[i] == L'\\' || dir[i] == L'/') && (dir[i - 1] == L'\\' || dir[i - 1] == L'/'))
        {
            // 允许 UNC 开头的 \\；其余连续分隔符拒绝
            if (!(unc && i == 1))
                return L"保存位置不能包含连续的路径分隔符";
        }
    }
    return {};
}

inline bool EqualsIgnoreCase(const std::wstring& a, const wchar_t* b)
{
    if (!b)
        return a.empty();
    const size_t n = std::wcslen(b);
    if (a.size() != n)
        return false;
    for (size_t i = 0; i < n; ++i)
    {
        wchar_t x = a[i];
        wchar_t y = b[i];
        if (x >= L'A' && x <= L'Z') x = static_cast<wchar_t>(x - L'A' + L'a');
        if (y >= L'A' && y <= L'Z') y = static_cast<wchar_t>(y - L'A' + L'a');
        if (x != y)
            return false;
    }
    return true;
}

inline bool EndsWithMp4IgnoreCase(const std::wstring& name)
{
    if (name.size() < 5)
        return false;
    return EqualsIgnoreCase(name.substr(name.size() - 4), L".mp4");
}

// 文件名校验：空串 = 通过，否则返回中文原因；必须合法且以 .mp4 结尾
inline std::wstring ValidateRecordFileName(const std::wstring& raw)
{
    const std::wstring name = TrimText(raw);
    if (name.empty())
        return L"请填写文件名，例如 SnapLite_20261231_193631.mp4";

    for (wchar_t c : name)
    {
        if (c < 0x20 || c == 0x7F)
            return L"文件名不能包含控制字符";
        switch (c)
        {
        case L'\\':
        case L'/':
        case L':':
        case L'*':
        case L'?':
        case L'"':
        case L'<':
        case L'>':
        case L'|':
            return L"文件名不能包含 \\ / : * ? \" < > | 等字符";
        default:
            break;
        }
    }

    if (!EndsWithMp4IgnoreCase(name))
        return L"文件名需以 .mp4 结尾，例如 SnapLite_20261231_193631.mp4";
    if (name.back() == L'.' || name.back() == L' ')
        return L"文件名不能以点或空格结尾";

    // 点号前必须有非空白字符（拒绝 ".mp4"、"   .mp4"）
    const size_t dot = name.find(L'.');
    bool hasStem = false;
    for (size_t i = 0; i < dot; ++i)
    {
        if (!IsSpaceChar(name[i]))
        {
            hasStem = true;
            break;
        }
    }
    if (!hasStem)
        return L"文件名不能为空或只有扩展名，例如 SnapLite_20261231_193631.mp4";

    // 保留名（不区分大小写，按第一个点前的主名判断）
    static const wchar_t* const reserved[] = {
        L"CON", L"PRN", L"AUX", L"NUL",
        L"COM1", L"COM2", L"COM3", L"COM4", L"COM5", L"COM6", L"COM7", L"COM8", L"COM9",
        L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5", L"LPT6", L"LPT7", L"LPT8", L"LPT9",
    };
    const std::wstring stem = name.substr(0, dot);
    for (const wchar_t* r : reserved)
    {
        if (EqualsIgnoreCase(stem, r))
            return L"文件名不能使用 CON、PRN、AUX、NUL、COM1–9、LPT1–9 等系统保留名";
    }
    return {};
}

// 完整校验保存目标：目录 / 文件名语法 + 目标文件是否已存在。
// 已存在时返回中文错误（禁止静默覆盖或误删已有文件），通过返回空串。
std::wstring ValidateRecordTarget(const std::wstring& dir, const std::wstring& fileName);

// 第 frameIndex 个音频帧（48 kHz 采样帧）的时间戳（100ns）。
// 与视频帧一致：按已写入采样帧数计算而非墙钟，暂停段自动不计入。
inline int64_t AudioTimestampHns(uint64_t frameIndex, int sampleRate = kAudioSampleRate)
{
    if (sampleRate <= 0)
        return 0;
    const uint64_t rate = static_cast<uint64_t>(sampleRate);
    const uint64_t hns = 10'000'000ULL;
    const uint64_t whole = frameIndex / rate;
    if (whole > static_cast<uint64_t>(INT64_MAX) / hns)
        return INT64_MAX;
    const uint64_t frac = (frameIndex % rate) * hns / rate;
    return static_cast<int64_t>(whole * hns + frac);
}

// 双声道 16-bit 采样混音饱和：把两个 float [-1,1] 采样相加并钳制到 int16
inline int16_t MixPcmSample(float a, float b)
{
    const float sum = a + b;
    if (sum >= 1.0f)
        return 32767;
    if (sum <= -1.0f)
        return -32768;
    return static_cast<int16_t>(sum * 32767.0f);
}

} // namespace snaplite::record
