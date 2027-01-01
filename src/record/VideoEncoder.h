#pragma once

// v1.0.3 区域录制 · encoder 线程专属（独立 CoInitializeEx + MFStartup，独占 IMFSinkWriter）
// v1.0.4 增加 AAC 音频流（单 MP4：H.264 视频 + AAC 音频，或关闭声音时仅 H.264）
// 头文件不 include <windows.h> / MF 头：COM 指针放在 .cpp 的 Impl 里，
// hr 用 int32_t 承载（Windows HRESULT 为 32 位有符号），便于纯逻辑目标引用本头文件。

#include <cstdint>
#include <cstddef>
#include <string>

#include "capture/Image.h"

namespace snaplite::record {

struct EncoderConfig
{
    int width = 0, height = 0;       // 已偶数对齐
    int fps = 30;
    int bitrateMbps = 0;             // 0 = 自动
    std::wstring outputPath;
    bool audioEnabled = false;       // true = 写入 AAC 音轨
    int audioBitrateKbps = 128;      // AAC 码率
};

struct EncoderError
{
    int32_t hr = 0;                  // HRESULT；0 = S_OK，非 HRESULT 类错误保持 0
    std::wstring message;            // 直接给用户的中文原因与可操作建议
};

class VideoEncoder
{
public:
    VideoEncoder();
    ~VideoEncoder();                  // 未 Finalize/Abort 时先 Abort，保证 MFShutdown + CoUninitialize

    VideoEncoder(const VideoEncoder&) = delete;
    VideoEncoder& operator=(const VideoEncoder&) = delete;

    bool Open(const EncoderConfig& cfg, EncoderError& err);
    bool WriteFrame(const capture::Image& frame, uint64_t frameIndex, EncoderError& err);
    // 写入一块 48 kHz 双声道 16-bit 交织 PCM；startFrameIndex 为累计采样帧序号
    bool WriteAudio(const int16_t* interleavedStereo, uint32_t frameCount,
                    uint64_t startFrameIndex, EncoderError& err);
    bool Finalize(EncoderError& err);
    void Abort();
    uint64_t WrittenFrames() const;
    uint64_t WrittenAudioFrames() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace snaplite::record
