#pragma once

// v1.0.4 录制声音 · WASAPI 采集（音频线程专属，独立 CoInitializeEx）
// 头文件不 include <windows.h> / WASAPI 头：COM 指针与设备状态放在 .cpp 的 Impl 里。
// 统一输出 48 kHz 双声道 16-bit 交织 PCM，可直接送给 Media Foundation AAC 编码流。

#include <cstdint>
#include <string>

#include "record/RecordOptions.h"

namespace snaplite::record {

class AudioCapture
{
public:
    AudioCapture();
    ~AudioCapture();

    AudioCapture(const AudioCapture&) = delete;
    AudioCapture& operator=(const AudioCapture&) = delete;

    // 在当前线程完成 CoInitializeEx / 打开设备 / Start；
    // mode 为 Off 时返回 false（调用方不应创建音频采集）。
    // 失败时填中文原因（设备缺失 / 权限 / 打开失败）并返回 false。
    bool Open(AudioMode mode, std::wstring& err);

    // 读取恰好 frames 个 48 kHz 立体声采样帧（交织 int16）；
    // 设备暂时没有数据时用静音补齐以保持与视频时间轴同步。
    // 只有设备读取出错才返回 false。
    bool Read(int frames, int16_t* outInterleavedStereo, std::wstring& err);

    // 暂停期间调用：丢弃设备缓冲里的旧数据，恢复后不把暂停段的声音录进去
    void Discard();
    void Close();

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace snaplite::record
