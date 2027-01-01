#pragma once
#include <cstdint>
#include <cmath>

namespace snaplite::record {

// 对 16-bit 交织立体声 PCM 计算归一化 0..1 的 RMS 电平。frameCount<=0 返回 0.0。
inline float ComputeRms(const int16_t* samples, int frameCount)
{
    if (frameCount <= 0 || !samples) return 0.0f;
    double sum = 0.0;
    const int total = frameCount * 2;   // kAudioChannels = 2
    for (int i = 0; i < total; ++i)
    {
        const double v = samples[i] / 32768.0;
        sum += v * v;
    }
    return static_cast<float>(std::sqrt(sum / total));
}

} // namespace snaplite::record
