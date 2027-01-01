#include "record/VideoEncoder.h"

#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <utility>

#include "record/RecordMath.h"
#include "record/RecordOptions.h"
#include "util/Logger.h"

namespace snaplite::record {
namespace {

// 极简 COM RAII：只在栈上持有，不拷贝不 AddRef，析构统一 Release
template <class T>
class ComPtr
{
public:
    ComPtr() = default;
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    T** Out() { return &ptr_; }
    T* Get() const { return ptr_; }
    T* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }
    void Reset()
    {
        if (ptr_) { ptr_->Release(); ptr_ = nullptr; }
    }
private:
    T* ptr_ = nullptr;
};

std::wstring Hex(int32_t hr)
{
    wchar_t buf[20]{};
    std::swprintf(buf, 20, L"0x%08X", static_cast<unsigned>(static_cast<uint32_t>(hr)));
    return buf;
}

void Fill(EncoderError& err, const std::wstring& step, int32_t hr)
{
    err.hr = hr;
    err.message = step + L"（错误码 " + Hex(hr) + L"）";
    log::ErrorW(err.message);
}

// H.264 MFT 缺失在精简版 Windows（N/KN）上很常见；不依赖 mferror.h 的具体常量，
// 在「设置输入媒体类型 / 开始写入」这两步统一给出可操作的中文提示并记录原始 HRESULT。
std::wstring CodecHint(const std::wstring& step, int32_t hr)
{
    return step + L"：当前 Windows 缺少 H.264 编码器或不支持所选参数，"
                  L"请安装媒体功能包（Media Feature Pack）后重试（错误码 " + Hex(hr) + L"）";
}

bool SetTypeGuid(IMFMediaType* type, REFGUID key, REFGUID value, EncoderError& err, const std::wstring& step)
{
    const HRESULT hr = type->SetGUID(key, value);
    if (FAILED(hr)) { Fill(err, step, static_cast<int32_t>(hr)); return false; }
    return true;
}

bool SetTypeU64(IMFMediaType* type, REFGUID key, uint64_t value, EncoderError& err, const std::wstring& step)
{
    const HRESULT hr = type->SetUINT64(key, value);
    if (FAILED(hr)) { Fill(err, step, static_cast<int32_t>(hr)); return false; }
    return true;
}

bool SetTypeU32(IMFMediaType* type, REFGUID key, uint32_t value, EncoderError& err, const std::wstring& step)
{
    const HRESULT hr = type->SetUINT32(key, value);
    if (FAILED(hr)) { Fill(err, step, static_cast<int32_t>(hr)); return false; }
    return true;
}

// MinGW 低版本 Windows 头未导出这两个 AAC 属性 GUID，手写数值避免依赖头文件条件编译
constexpr GUID kMfMtAacPayloadType = {
    0xbfbabe79, 0x7434, 0x4d1c, {0x94, 0xf0, 0x72, 0xa3, 0xb9, 0xe1, 0x71, 0x88}};
constexpr GUID kMfMtAacProfileLevel = {
    0x7632f0e6, 0x9538, 0x4d61, {0xac, 0xda, 0xea, 0x29, 0xc8, 0xc1, 0x44, 0x56}};

uint64_t PackPair(uint32_t hi, uint32_t lo)
{
    return (static_cast<uint64_t>(hi) << 32) | lo;
}

} // namespace

struct VideoEncoder::Impl
{
    IMFSinkWriter* writer = nullptr;
    DWORD streamIndex = 0;
    DWORD audioStreamIndex = 0;
    bool hasAudio = false;
    EncoderConfig cfg{};
    bool com = false, mf = false, finalized = false, aborted = false;
    uint64_t written = 0;
    uint64_t audioWritten = 0;

    ~Impl() { ReleaseAll(); }

    void ReleaseWriter()
    {
        if (writer) { writer->Release(); writer = nullptr; }
    }

    void ReleaseAll()
    {
        ReleaseWriter();
        if (mf) { MFShutdown(); mf = false; }
        if (com) { CoUninitialize(); com = false; }
    }
};

VideoEncoder::VideoEncoder() : impl_(new Impl) {}
VideoEncoder::~VideoEncoder()
{
    if (impl_ && !impl_->finalized && !impl_->aborted)
        Abort();
    delete impl_;
}

bool VideoEncoder::Open(const EncoderConfig& cfg, EncoderError& err)
{
    err = EncoderError{};
    Impl& s = *impl_;
    s.ReleaseAll();               // 允许复用同一对象重新 Open
    s.streamIndex = 0;
    s.audioStreamIndex = 0;
    s.hasAudio = false;
    s.cfg = EncoderConfig{};
    s.finalized = false;
    s.aborted = false;
    s.written = 0;
    s.audioWritten = 0;
    s.cfg = cfg;
    if (cfg.width < 2 || cfg.height < 2 || cfg.fps <= 0 || cfg.outputPath.empty())
    {
        err.message = L"编码参数无效：宽高、帧率或输出路径为空";
        log::ErrorW(err.message);
        return false;
    }

    // 1. encoder 线程内独立初始化 COM / MF
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (hr == S_OK || hr == S_FALSE)
        s.com = true;
    else
    {
        Fill(err, L"初始化 COM 失败", static_cast<int32_t>(hr));
        return false;
    }
    hr = MFStartup(MF_VERSION);
    if (FAILED(hr))
    {
        Fill(err, L"初始化 Media Foundation 失败", static_cast<int32_t>(hr));
        s.ReleaseWriter();
        return false;
    }
    s.mf = true;

    // 2. 创建 Sink Writer。
    // MSVC SDK 可显式开启硬件 MFT；MinGW-w64 交叉工具链未导出
    // MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS 的 GUID，按默认（软件 MFT）路径创建，
    // 功能等价且不引入新依赖，差异已记入 doc/PROJECT_STATE.md。
    ComPtr<IMFAttributes> attrs;
#if !defined(__MINGW32__) && !defined(__MINGW64__)
    hr = MFCreateAttributes(attrs.Out(), 1);
    if (SUCCEEDED(hr) && attrs)
        hr = attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    if (FAILED(hr))
        log::WarnW(L"启用硬件 MFT 失败，回退软件编码 " + Hex(static_cast<int32_t>(hr)));
#else
    log::InfoW(L"交叉编译工具链使用 Sink Writer 默认（软件 MFT）编码路径");
#endif
    hr = MFCreateSinkWriterFromURL(cfg.outputPath.c_str(), nullptr, attrs.Get(), &s.writer);
    if (FAILED(hr) || !s.writer)
    {
        Fill(err, L"创建视频输出文件失败，请检查保存路径与权限", static_cast<int32_t>(hr));
        s.ReleaseWriter();
        return false;
    }

    // 3. 输入媒体类型：BGRA32 顶行在前，stride 为 +width*4，与 Image.pixels 行序一致
    ComPtr<IMFMediaType> inputType;
    hr = MFCreateMediaType(inputType.Out());
    if (FAILED(hr) || !inputType)
    {
        Fill(err, L"创建输入媒体类型失败", static_cast<int32_t>(hr));
        s.ReleaseWriter();
        return false;
    }
    const uint32_t w = static_cast<uint32_t>(cfg.width);
    const uint32_t h = static_cast<uint32_t>(cfg.height);
    const uint32_t f = static_cast<uint32_t>(cfg.fps);
    if (!SetTypeGuid(inputType.Get(), MF_MT_MAJOR_TYPE, MFMediaType_Video, err, L"设置输入主类型失败")
        || !SetTypeGuid(inputType.Get(), MF_MT_SUBTYPE, MFVideoFormat_RGB32, err, L"设置输入子类型失败")
        || !SetTypeU64(inputType.Get(), MF_MT_FRAME_SIZE, PackPair(w, h), err, L"设置画面尺寸失败")
        || !SetTypeU64(inputType.Get(), MF_MT_FRAME_RATE, PackPair(f, 1), err, L"设置帧率失败")
        || !SetTypeU64(inputType.Get(), MF_MT_PIXEL_ASPECT_RATIO, PackPair(1, 1), err, L"设置像素宽高比失败")
        || !SetTypeU32(inputType.Get(), MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive, err, L"设置逐行模式失败")
        || !SetTypeU32(inputType.Get(), MF_MT_DEFAULT_STRIDE, w * 4, err, L"设置行跨距失败"))
    {
        s.ReleaseWriter();
        return false;
    }

    // 4. 输出媒体类型：H.264
    ComPtr<IMFMediaType> outputType;
    hr = MFCreateMediaType(outputType.Out());
    if (FAILED(hr) || !outputType)
    {
        Fill(err, L"创建输出媒体类型失败", static_cast<int32_t>(hr));
        s.ReleaseWriter();
        return false;
    }
    const uint32_t bitrate = cfg.bitrateMbps > 0
        ? static_cast<uint32_t>(cfg.bitrateMbps) * 1'000'000u
        : AutoBitrate(cfg.width, cfg.height, cfg.fps);
    if (!SetTypeGuid(outputType.Get(), MF_MT_MAJOR_TYPE, MFMediaType_Video, err, L"设置输出主类型失败")
        || !SetTypeGuid(outputType.Get(), MF_MT_SUBTYPE, MFVideoFormat_H264, err, L"设置 H.264 子类型失败")
        || !SetTypeU64(outputType.Get(), MF_MT_FRAME_SIZE, PackPair(w, h), err, L"设置输出尺寸失败")
        || !SetTypeU64(outputType.Get(), MF_MT_FRAME_RATE, PackPair(f, 1), err, L"设置输出帧率失败")
        || !SetTypeU64(outputType.Get(), MF_MT_PIXEL_ASPECT_RATIO, PackPair(1, 1), err, L"设置输出像素宽高比失败")
        || !SetTypeU32(outputType.Get(), MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive, err, L"设置输出逐行模式失败")
        || !SetTypeU32(outputType.Get(), MF_MT_AVG_BITRATE, bitrate, err, L"设置码率失败"))
    {
        s.ReleaseWriter();
        return false;
    }

    // 5. AddStream 接收的是【输出】媒体类型，不是输入类型；
    //    先把所有输出流（视频 + 可选 AAC 音频）都 AddStream，再绑定输入类型
    hr = s.writer->AddStream(outputType.Get(), &s.streamIndex);
    if (FAILED(hr))
    {
        Fill(err, L"添加 H.264 视频流失败", static_cast<int32_t>(hr));
        s.ReleaseWriter();
        return false;
    }

    ComPtr<IMFMediaType> audioIn;
    if (cfg.audioEnabled)
    {
        ComPtr<IMFMediaType> audioOut;
        hr = MFCreateMediaType(audioOut.Out());
        if (FAILED(hr) || !audioOut)
        {
            Fill(err, L"创建音频输出媒体类型失败", static_cast<int32_t>(hr));
            s.ReleaseWriter();
            return false;
        }
        const uint32_t aacBytesPerSec =
            static_cast<uint32_t>(std::max(32, cfg.audioBitrateKbps)) * 1000u / 8u;
        if (!SetTypeGuid(audioOut.Get(), MF_MT_MAJOR_TYPE, MFMediaType_Audio, err, L"设置音频输出主类型失败")
            || !SetTypeGuid(audioOut.Get(), MF_MT_SUBTYPE, MFAudioFormat_AAC, err, L"设置 AAC 子类型失败")
            || !SetTypeU32(audioOut.Get(), MF_MT_AUDIO_BITS_PER_SAMPLE, 16, err, L"设置 AAC 位深失败")
            || !SetTypeU32(audioOut.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND,
                           static_cast<uint32_t>(kAudioSampleRate), err, L"设置音频采样率失败")
            || !SetTypeU32(audioOut.Get(), MF_MT_AUDIO_NUM_CHANNELS,
                           static_cast<uint32_t>(kAudioChannels), err, L"设置音频声道数失败")
            || !SetTypeU32(audioOut.Get(), MF_MT_AUDIO_AVG_BYTES_PER_SECOND, aacBytesPerSec,
                           err, L"设置 AAC 码率失败")
            || !SetTypeU32(audioOut.Get(), kMfMtAacPayloadType, 0, err, L"设置 AAC 负载类型失败")
            || !SetTypeU32(audioOut.Get(), kMfMtAacProfileLevel, 0x29, err, L"设置 AAC 档次失败"))
        {
            s.ReleaseWriter();
            return false;
        }
        hr = s.writer->AddStream(audioOut.Get(), &s.audioStreamIndex);
        if (FAILED(hr))
        {
            err.hr = static_cast<int32_t>(hr);
            err.message = L"添加 AAC 音频流失败：当前 Windows 缺少 AAC 编码器（错误码 " + Hex(err.hr) + L"）";
            log::ErrorW(err.message);
            s.ReleaseWriter();
            return false;
        }
        s.hasAudio = true;

        hr = MFCreateMediaType(audioIn.Out());
        if (FAILED(hr) || !audioIn)
        {
            Fill(err, L"创建音频输入媒体类型失败", static_cast<int32_t>(hr));
            s.ReleaseWriter();
            return false;
        }
        if (!SetTypeGuid(audioIn.Get(), MF_MT_MAJOR_TYPE, MFMediaType_Audio, err, L"设置音频输入主类型失败")
            || !SetTypeGuid(audioIn.Get(), MF_MT_SUBTYPE, MFAudioFormat_PCM, err, L"设置 PCM 子类型失败")
            || !SetTypeU32(audioIn.Get(), MF_MT_AUDIO_BITS_PER_SAMPLE,
                           static_cast<uint32_t>(kAudioBitsPerSample), err, L"设置 PCM 位深失败")
            || !SetTypeU32(audioIn.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND,
                           static_cast<uint32_t>(kAudioSampleRate), err, L"设置 PCM 采样率失败")
            || !SetTypeU32(audioIn.Get(), MF_MT_AUDIO_NUM_CHANNELS,
                           static_cast<uint32_t>(kAudioChannels), err, L"设置 PCM 声道数失败")
            || !SetTypeU32(audioIn.Get(), MF_MT_AUDIO_BLOCK_ALIGNMENT,
                           static_cast<uint32_t>(kAudioBytesPerFrame), err, L"设置 PCM 块对齐失败")
            || !SetTypeU32(audioIn.Get(), MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                           static_cast<uint32_t>(kAudioBytesPerSecond), err, L"设置 PCM 平均字节率失败"))
        {
            s.ReleaseWriter();
            return false;
        }
    }

    // 6. 绑定视频输入类型；最容易暴露 N/KN 版缺 H.264 MFT
    hr = s.writer->SetInputMediaType(s.streamIndex, inputType.Get(), nullptr);
    if (FAILED(hr))
    {
        err.hr = static_cast<int32_t>(hr);
        err.message = CodecHint(L"设置输入媒体类型失败", err.hr);
        log::ErrorW(err.message);
        s.ReleaseWriter();
        return false;
    }

    // 7. 绑定音频输入类型（16-bit PCM 48 kHz 立体声，Sink Writer 自动插入 AAC 编码器）
    if (cfg.audioEnabled && audioIn)
    {
        hr = s.writer->SetInputMediaType(s.audioStreamIndex, audioIn.Get(), nullptr);
        if (FAILED(hr))
        {
            err.hr = static_cast<int32_t>(hr);
            err.message = L"设置 AAC 输入媒体类型失败：请确认系统已安装 AAC 编码器（错误码 " +
                          Hex(err.hr) + L"）";
            log::ErrorW(err.message);
            s.ReleaseWriter();
            return false;
        }
    }

    hr = s.writer->BeginWriting();
    if (FAILED(hr))
    {
        err.hr = static_cast<int32_t>(hr);
        err.message = CodecHint(L"开始写入失败", err.hr);
        log::ErrorW(err.message);
        s.ReleaseWriter();
        return false;
    }

    log::InfoW(L"编码器就绪：" + std::to_wstring(cfg.width) + L"x" + std::to_wstring(cfg.height) +
               L" @ " + std::to_wstring(cfg.fps) + L" FPS，码率 " + std::to_wstring(bitrate / 1'000'000) +
               L" Mbps" + (s.hasAudio ? L"，AAC " + std::to_wstring(cfg.audioBitrateKbps) + L" kbps" : L"，无声音"));
    return true;
}

bool VideoEncoder::WriteFrame(const capture::Image& frame, uint64_t frameIndex, EncoderError& err)
{
    err = EncoderError{};
    Impl& s = *impl_;
    if (!s.writer)
    {
        err.message = L"编码器未打开，无法写帧";
        return false;
    }
    if (frame.width != s.cfg.width || frame.height != s.cfg.height || frame.pixels.empty())
    {
        err.message = L"帧尺寸与编码配置不一致，已跳过该帧";
        log::ErrorW(err.message);
        return false;
    }

    const DWORD size = static_cast<DWORD>(s.cfg.width) * static_cast<DWORD>(s.cfg.height) * 4u;
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(size, buffer.Out());
    if (FAILED(hr) || !buffer)
    {
        Fill(err, L"创建编码缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    BYTE* data = nullptr;
    hr = buffer->Lock(&data, nullptr, nullptr);
    if (FAILED(hr) || !data)
    {
        Fill(err, L"锁定编码缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    std::memcpy(data, frame.pixels.data(), size);
    hr = buffer->Unlock();
    if (FAILED(hr))
    {
        Fill(err, L"解锁编码缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    hr = buffer->SetCurrentLength(size);
    if (FAILED(hr))
    {
        Fill(err, L"设置缓冲区长度失败", static_cast<int32_t>(hr));
        return false;
    }

    ComPtr<IMFSample> sample;
    hr = MFCreateSample(sample.Out());
    if (FAILED(hr) || !sample)
    {
        Fill(err, L"创建采样失败", static_cast<int32_t>(hr));
        return false;
    }
    hr = sample->AddBuffer(buffer.Get());
    if (FAILED(hr))
    {
        Fill(err, L"挂载采样缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    // 时间戳严格按帧序号计算，暂停后由调用方按 written_ 续接，绝不按墙钟跳号
    const int64_t timestamp = FrameTimestampHns(frameIndex, s.cfg.fps);
    const int64_t duration = FrameDurationHns(s.cfg.fps);
    hr = sample->SetSampleTime(timestamp);
    if (SUCCEEDED(hr))
        hr = sample->SetSampleDuration(duration);
    if (FAILED(hr))
    {
        Fill(err, L"设置帧时间戳失败", static_cast<int32_t>(hr));
        return false;
    }

    hr = s.writer->WriteSample(s.streamIndex, sample.Get());
    if (FAILED(hr))
    {
        Fill(err, L"写入视频帧失败", static_cast<int32_t>(hr));
        return false;
    }
    s.written = frameIndex + 1;
    return true;
}

bool VideoEncoder::WriteAudio(const int16_t* interleavedStereo, uint32_t frameCount,
                              uint64_t startFrameIndex, EncoderError& err)
{
    err = EncoderError{};
    Impl& s = *impl_;
    if (!s.writer || !s.hasAudio)
    {
        err.message = L"音频编码流未打开，无法写入音频";
        return false;
    }
    if (!interleavedStereo || frameCount == 0)
        return true;

    const DWORD bytes = static_cast<DWORD>(frameCount) * static_cast<DWORD>(kAudioBytesPerFrame);
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(bytes, buffer.Out());
    if (FAILED(hr) || !buffer)
    {
        Fill(err, L"创建音频编码缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    BYTE* data = nullptr;
    hr = buffer->Lock(&data, nullptr, nullptr);
    if (FAILED(hr) || !data)
    {
        Fill(err, L"锁定音频编码缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    std::memcpy(data, interleavedStereo, bytes);
    hr = buffer->Unlock();
    if (FAILED(hr))
    {
        Fill(err, L"解锁音频编码缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    hr = buffer->SetCurrentLength(bytes);
    if (FAILED(hr))
    {
        Fill(err, L"设置音频缓冲区长度失败", static_cast<int32_t>(hr));
        return false;
    }

    ComPtr<IMFSample> sample;
    hr = MFCreateSample(sample.Out());
    if (FAILED(hr) || !sample)
    {
        Fill(err, L"创建音频采样失败", static_cast<int32_t>(hr));
        return false;
    }
    hr = sample->AddBuffer(buffer.Get());
    if (FAILED(hr))
    {
        Fill(err, L"挂载音频采样缓冲区失败", static_cast<int32_t>(hr));
        return false;
    }
    const int64_t timestamp = AudioTimestampHns(startFrameIndex, kAudioSampleRate);
    const int64_t end = AudioTimestampHns(startFrameIndex + frameCount, kAudioSampleRate);
    const int64_t duration = end > timestamp ? end - timestamp : 0;
    hr = sample->SetSampleTime(timestamp);
    if (SUCCEEDED(hr))
        hr = sample->SetSampleDuration(duration);
    if (FAILED(hr))
    {
        Fill(err, L"设置音频采样时间戳失败", static_cast<int32_t>(hr));
        return false;
    }
    hr = s.writer->WriteSample(s.audioStreamIndex, sample.Get());
    if (FAILED(hr))
    {
        Fill(err, L"写入音频采样失败", static_cast<int32_t>(hr));
        return false;
    }
    s.audioWritten = startFrameIndex + frameCount;
    return true;
}

bool VideoEncoder::Finalize(EncoderError& err)
{
    err = EncoderError{};
    Impl& s = *impl_;
    if (!s.writer)
    {
        err.message = L"编码器未打开，无法完成视频";
        return false;
    }
    const HRESULT hr = s.writer->Finalize();
    s.finalized = true;
    if (FAILED(hr))
    {
        Fill(err, L"完成视频封装失败（现场文件与日志已保留供排查）", static_cast<int32_t>(hr));
        s.ReleaseAll();
        return false;
    }

    // 检查目标文件存在且非空，避免「提示成功但产出空文件」
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    const BOOL got = GetFileAttributesExW(s.cfg.outputPath.c_str(), GetFileExInfoStandard, &attr);
    if (!got || (attr.nFileSizeHigh == 0 && attr.nFileSizeLow == 0))
    {
        err.message = L"生成的视频文件为空，请检查磁盘空间与保存路径";
        log::ErrorW(err.message + L"（错误码 " + std::to_wstring(GetLastError()) + L"）");
        s.ReleaseAll();
        return false;
    }
    log::InfoW(L"视频封装完成，已写入 " + std::to_wstring(s.written) + L" 帧" +
               (s.hasAudio ? L"，音频 " + std::to_wstring(s.audioWritten) + L" 个采样" : L""));
    s.ReleaseAll();       // 逆序回收 writer / MF / COM
    return true;
}

void VideoEncoder::Abort()
{
    Impl& s = *impl_;
    s.aborted = true;
    // 不调 Finalize：未完成文件由调用方（RecordController::Discard）删除
    s.ReleaseAll();
}

uint64_t VideoEncoder::WrittenFrames() const { return impl_ ? impl_->written : 0; }
uint64_t VideoEncoder::WrittenAudioFrames() const { return impl_ ? impl_->audioWritten : 0; }

} // namespace snaplite::record
