#pragma once

// v1.0.3 区域录制 · 抓帧线程专属（不得创建窗口、不得写文件）
// 头文件不 include <windows.h>：GDI 句柄用 void* 等价的不透明类型在 .cpp 内定义，
// 便于 RecordController.h 只依赖标准库，纯逻辑单测不受 Windows 头影响。

#include <string>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "record/RecordMath.h"

namespace snaplite::record {

class FrameGrabber
{
public:
    // region 为屏幕 DC 绝对坐标（可为负）；构造时按 AlignEvenRect 向下取偶并一次性建好 DIB。
    FrameGrabber(const capture::Rect& region, int fps);
    ~FrameGrabber();

    FrameGrabber(const FrameGrabber&) = delete;
    FrameGrabber& operator=(const FrameGrabber&) = delete;

    bool Valid() const;                     // DIB/DC 是否创建成功
    bool Grab(capture::Image& out);          // 抓取已对齐的 region；失败写 lastError_
    const std::wstring& LastError() const;
    int Fps() const;
    capture::Rect Region() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;                  // .cpp 内持有 HDC/HBITMAP 等 Windows 句柄
};

} // namespace snaplite::record
