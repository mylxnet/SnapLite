#include "record/AudioCapture.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <windows.h>

#include <mmdeviceapi.h>
#include <audioclient.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "util/Logger.h"

// 说明：本文件只包含 WASAPI 头，不包含 Media Foundation 头。
// MinGW-w64 的 ksmedia.h（被 audioclient.h 引入）与 MF 的 strmif.h/ddraw.h
// 在同一翻译单元中会重复定义 TAG 结构，因此采集与编码必须分属不同 .cpp。

namespace snaplite::record {
namespace {

// 手写 GUID，避免依赖 MinGW libuuid 对 WASAPI 接口 / CLSID 符号的导出
constexpr GUID kClsidMMDeviceEnumerator = {
    0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
constexpr GUID kIidIMMDeviceEnumerator = {
    0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
constexpr GUID kIidIAudioClient = {
    0x1cb9ad4c, 0xdbfa, 0x4c32, {0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2}};
constexpr GUID kIidIAudioCaptureClient = {
    0xc8adbd64, 0xe71e, 0x48a0, {0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17}};
constexpr GUID kSubTypeIeeeFloat = {
    0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
constexpr GUID kSubTypePcm = {
    0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

std::wstring HexHr(HRESULT hr)
{
    wchar_t buf[24]{};
    std::swprintf(buf, 24, L"0x%08lX", static_cast<unsigned long>(hr));
    return buf;
}

bool SameGuid(const GUID& a, const GUID& b)
{
    return a.Data1 == b.Data1 && a.Data2 == b.Data2 && a.Data3 == b.Data3 &&
           std::memcmp(a.Data4, b.Data4, sizeof(a.Data4)) == 0;
}

// 单个设备源的采集与重采样（把设备混音格式 → 48 kHz 立体声 float 缓冲）
struct PcmSource
{
    bool loopback = false;               // true = 系统声音回环（默认播放设备）
    IAudioClient* client = nullptr;
    IAudioCaptureClient* capture = nullptr;
    WAVEFORMATEX* mixFormat = nullptr;
    bool started = false;
    bool formatFloat = false;            // IEEE float32
    bool formatPcm16 = false;            // 16-bit PCM
    int channels = 0;
    int rate = 0;
    std::wstring label;                  // 日志 / 错误提示名称

    std::vector<float> pending;          // 立体声交织，按设备采样率
    double pos = 0.0;                    // 下一次输出在 pending 中的读位置（单位：帧）
    bool overflowLogged = false;

    UINT32 PendingFrames() const { return static_cast<UINT32>(pending.size() / 2); }

    void Release()
    {
        if (client && started)
            client->Stop();
        started = false;
        if (capture)
        {
            capture->Release();
            capture = nullptr;
        }
        if (client)
        {
            client->Release();
            client = nullptr;
        }
        if (mixFormat)
        {
            CoTaskMemFree(mixFormat);
            mixFormat = nullptr;
        }
        pending.clear();
        pos = 0.0;
    }

    void AppendSilence(UINT32 frames)
    {
        pending.insert(pending.end(), static_cast<size_t>(frames) * 2, 0.0f);
        TrimOverflow();
    }

    void TrimOverflow()
    {
        // 最多缓存 2 秒；异常积压时丢最旧数据，避免内存无限增长
        const size_t maxFrames = static_cast<size_t>(rate > 0 ? rate : 48000) * 2;
        const size_t frames = pending.size() / 2;
        if (frames <= maxFrames)
            return;
        const size_t drop = frames - maxFrames;
        pending.erase(pending.begin(), pending.begin() + static_cast<size_t>(drop) * 2);
        pos -= static_cast<double>(drop);
        if (pos < 0.0)
            pos = 0.0;
        if (!overflowLogged)
        {
            overflowLogged = true;
            log::WarnW(label + L" 音频缓冲积压超过 2 秒，已丢弃最旧数据");
        }
    }

    void AppendPacket(const BYTE* data, UINT32 frames, DWORD flags)
    {
        if (frames == 0)
            return;
        const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr ||
                            (channels <= 0) || (rate <= 0);
        if (silent || (!formatFloat && !formatPcm16))
        {
            AppendSilence(frames);
            return;
        }

        pending.reserve(pending.size() + static_cast<size_t>(frames) * 2);
        const int ch = channels;
        if (formatFloat)
        {
            const float* in = reinterpret_cast<const float*>(data);
            for (UINT32 i = 0; i < frames; ++i)
            {
                const float l = in[static_cast<size_t>(i) * ch];
                const float r = ch >= 2 ? in[static_cast<size_t>(i) * ch + 1] : l;
                pending.push_back(l);
                pending.push_back(r);
            }
        }
        else
        {
            const int16_t* in = reinterpret_cast<const int16_t*>(data);
            for (UINT32 i = 0; i < frames; ++i)
            {
                const float l = static_cast<float>(in[static_cast<size_t>(i) * ch]) / 32768.0f;
                const float r = ch >= 2 ? static_cast<float>(in[static_cast<size_t>(i) * ch + 1]) / 32768.0f : l;
                pending.push_back(l);
                pending.push_back(r);
            }
        }
        TrimOverflow();
    }

    // 从设备读走所有待处理数据包；失败返回 false 并填 err
    bool Drain(std::wstring& err)
    {
        if (!capture)
            return true;
        for (;;)
        {
            UINT32 packetFrames = 0;
            const HRESULT hrSize = capture->GetNextPacketSize(&packetFrames);
            if (FAILED(hrSize))
            {
                err = label + L" 读取数据失败（错误码 " + HexHr(hrSize) + L"）";
                return false;
            }
            if (packetFrames == 0)
                break;

            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            const HRESULT hr = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(hr))
            {
                // AUDCLNT_S_BUFFER_EMPTY 等状态按无数据跳过，真正的错误才报错
                if (hr == AUDCLNT_S_BUFFER_EMPTY)
                    break;
                err = label + L" 获取音频数据失败（错误码 " + HexHr(hr) + L"）";
                return false;
            }
            const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
            AppendPacket(silent ? nullptr : data, frames, flags);
            capture->ReleaseBuffer(frames);
        }
        return true;
    }

    // 输出 1 帧 48 kHz 立体声 float；没有足够数据时返回 false（由混音器补静音）
    bool TakeSample(float& l, float& r)
    {
        const size_t frames = pending.size() / 2;
        if (frames == 0)
            return false;
        const double step = static_cast<double>(rate > 0 ? rate : kAudioSampleRate) /
                            static_cast<double>(kAudioSampleRate);
        const double idxD = std::floor(pos);
        if (idxD < 0.0)
            return false;
        const size_t idx = static_cast<size_t>(idxD);
        if (idx >= frames)
            return false;
        const double frac = pos - idxD;
        if (idx + 1 < frames)
        {
            const float l0 = pending[idx * 2];
            const float r0 = pending[idx * 2 + 1];
            const float l1 = pending[(idx + 1) * 2];
            const float r1 = pending[(idx + 1) * 2 + 1];
            l = static_cast<float>(l0 + (l1 - l0) * frac);
            r = static_cast<float>(r0 + (r1 - r0) * frac);
        }
        else if (frac < 1e-9)
        {
            // 正好落在最后一个采样且不需要插值（如 48 kHz 源）
            l = pending[idx * 2];
            r = pending[idx * 2 + 1];
        }
        else
        {
            return false;
        }
        pos += step;
        return true;
    }

    void Compact()
    {
        const size_t frames = pending.size() / 2;
        if (pos <= 1.0 || frames == 0)
            return;
        size_t drop = static_cast<size_t>(std::floor(pos));
        if (drop > frames)
            drop = frames;
        if (drop == 0)
            return;
        pending.erase(pending.begin(), pending.begin() + drop * 2);
        pos -= static_cast<double>(drop);
        if (pos < 0.0)
            pos = 0.0;
    }

    bool Open(IMMDeviceEnumerator* enumerator, bool isLoopback, std::wstring& err)
    {
        loopback = isLoopback;
        label = loopback ? L"系统声音" : L"麦克风";
        const ERole role = eConsole;
        const EDataFlow flow = loopback ? eRender : eCapture;

        IMMDevice* device = nullptr;
        HRESULT hr = enumerator->GetDefaultAudioEndpoint(flow, role, &device);
        if (FAILED(hr) || !device)
        {
            err = loopback
                ? L"未找到默认播放设备，无法录制系统声音，请检查声音输出设备后重试"
                : L"未找到默认麦克风设备，无法录制麦克风，请检查录音设备与系统隐私权限后重试";
            if (hr != E_NOTFOUND && hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
                err += L"（错误码 " + HexHr(hr) + L"）";
            log::ErrorW(err);
            return false;
        }

        hr = device->Activate(kIidIAudioClient, CLSCTX_ALL, nullptr,
                              reinterpret_cast<void**>(&client));
        device->Release();
        if (FAILED(hr) || !client)
        {
            err = label + L" 设备不可用（激活失败，错误码 " + HexHr(hr) +
                  L"），请检查声音设备后重试";
            log::ErrorW(err);
            Release();
            return false;
        }

        hr = client->GetMixFormat(&mixFormat);
        if (FAILED(hr) || !mixFormat)
        {
            err = label + L" 读取设备音频格式失败（错误码 " + HexHr(hr) + L"）";
            log::ErrorW(err);
            Release();
            return false;
        }
        channels = mixFormat->nChannels;
        rate = static_cast<int>(mixFormat->nSamplesPerSec);
        const int bits = mixFormat->wBitsPerSample;
        const WORD tag = mixFormat->wFormatTag;
        formatFloat = false;
        formatPcm16 = false;
        if (tag == WAVE_FORMAT_IEEE_FLOAT && bits == 32)
        {
            formatFloat = true;
        }
        else if (tag == WAVE_FORMAT_PCM && bits == 16)
        {
            formatPcm16 = true;
        }
        else if (tag == WAVE_FORMAT_EXTENSIBLE && mixFormat->cbSize >= 22)
        {
            // WAVEFORMATEXTENSIBLE 的 SubFormat 紧跟 WAVEFORMATEX 之后
            const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mixFormat);
            if (SameGuid(ext->SubFormat, kSubTypeIeeeFloat) && bits == 32)
                formatFloat = true;
            else if (SameGuid(ext->SubFormat, kSubTypePcm) && bits == 16)
                formatPcm16 = true;
        }
        if (channels < 1 || rate <= 0 || (!formatFloat && !formatPcm16))
        {
            err = label + L" 音频格式不受支持（仅支持 32-bit 浮点 / 16-bit PCM），"
                          L"请在系统声音设置中改用标准格式后重试";
            log::ErrorW(err);
            Release();
            return false;
        }

        DWORD flags = 0;
        if (loopback)
            flags |= AUDCLNT_STREAMFLAGS_LOOPBACK;
        // 1 秒共享缓冲，够主线程轮询平滑取数
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 10'000'000, 0, mixFormat, nullptr);
        if (FAILED(hr))
        {
            err = loopback
                ? L"打开系统声音失败（错误码 " + HexHr(hr) + L"），请检查默认播放设备是否可用"
                : L"打开麦克风失败（错误码 " + HexHr(hr) +
                  L"），请检查录音设备是否被占用或系统隐私权限是否允许麦克风";
            log::ErrorW(err);
            Release();
            return false;
        }

        hr = client->GetService(kIidIAudioCaptureClient, reinterpret_cast<void**>(&capture));
        if (FAILED(hr) || !capture)
        {
            err = label + L" 获取采集接口失败（错误码 " + HexHr(hr) + L"）";
            log::ErrorW(err);
            Release();
            return false;
        }

        hr = client->Start();
        if (FAILED(hr))
        {
            err = label + L" 启动采集失败（错误码 " + HexHr(hr) + L"）";
            log::ErrorW(err);
            Release();
            return false;
        }
        started = true;
        log::InfoW(label + L" 采集就绪：" + std::to_wstring(rate) + L" Hz，" +
                   std::to_wstring(channels) + L" 声道，" +
                   (formatFloat ? L"32-bit 浮点" : L"16-bit PCM") +
                   (loopback ? L"（WASAPI 回环）" : L"（WASAPI 麦克风）"));
        return true;
    }
};

} // namespace

struct AudioCapture::Impl
{
    bool com = false;
    IMMDeviceEnumerator* enumerator = nullptr;
    std::vector<PcmSource> sources;
    bool failed = false;

    ~Impl() { Close(); }

    void Close()
    {
        for (PcmSource& s : sources)
            s.Release();
        sources.clear();
        if (enumerator)
        {
            enumerator->Release();
            enumerator = nullptr;
        }
        if (com)
        {
            CoUninitialize();
            com = false;
        }
        failed = false;
    }

    bool Open(AudioMode mode, std::wstring& err)
    {
        Close();
        err.clear();
        if (mode == AudioMode::Off)
        {
            err = L"音频模式为关闭，不应打开采集";
            return false;
        }

        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hr == S_OK || hr == S_FALSE)
            com = true;
        else if (hr != RPC_E_CHANGED_MODE)
        {
            err = L"初始化音频 COM 失败（错误码 " + HexHr(hr) + L"）";
            log::ErrorW(err);
            return false;
        }

        hr = CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_INPROC_SERVER,
                              kIidIMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator));
        if (FAILED(hr) || !enumerator)
        {
            err = L"初始化音频设备枚举器失败（错误码 " + HexHr(hr) + L"）";
            log::ErrorW(err);
            Close();
            return false;
        }

        bool ok = true;
        if (mode == AudioMode::System || mode == AudioMode::Both)
        {
            sources.emplace_back();
            ok = sources.back().Open(enumerator, true, err);
        }
        if (ok && (mode == AudioMode::Mic || mode == AudioMode::Both))
        {
            sources.emplace_back();
            ok = sources.back().Open(enumerator, false, err);
        }
        if (!ok)
        {
            Close();
            return false;
        }
        failed = false;
        return true;
    }

    bool Read(int frames, int16_t* out, std::wstring& err)
    {
        err.clear();
        if (failed)
        {
            err = L"音频采集已失效";
            return false;
        }
        if (frames <= 0 || !out)
            return true;

        for (PcmSource& s : sources)
        {
            if (!s.Drain(err))
            {
                failed = true;
                return false;
            }
        }

        for (int i = 0; i < frames; ++i)
        {
            float l = 0.0f;
            float r = 0.0f;
            for (PcmSource& s : sources)
            {
                float sl = 0.0f;
                float sr = 0.0f;
                if (s.TakeSample(sl, sr))
                {
                    l += sl;
                    r += sr;
                }
            }
            out[static_cast<size_t>(i) * 2] = MixPcmSample(l, 0.0f);
            out[static_cast<size_t>(i) * 2 + 1] = MixPcmSample(r, 0.0f);
        }
        for (PcmSource& s : sources)
            s.Compact();
        return true;
    }

    void Discard()
    {
        if (failed)
            return;
        std::wstring ignored;
        for (PcmSource& s : sources)
        {
            if (!s.Drain(ignored))
            {
                failed = true;
                return;
            }
            s.pending.clear();
            s.pos = 0.0;
        }
    }
};

AudioCapture::AudioCapture() : impl_(new Impl) {}

AudioCapture::~AudioCapture()
{
    delete impl_;
}

bool AudioCapture::Open(AudioMode mode, std::wstring& err)
{
    return impl_ && impl_->Open(mode, err);
}

bool AudioCapture::Read(int frames, int16_t* outInterleavedStereo, std::wstring& err)
{
    return impl_ && impl_->Read(frames, outInterleavedStereo, err);
}

void AudioCapture::Discard()
{
    if (impl_)
        impl_->Discard();
}

void AudioCapture::Close()
{
    if (impl_)
        impl_->Close();
}

} // namespace snaplite::record
