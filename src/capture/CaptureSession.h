#pragma once

#include <windows.h>

#include "capture/Geometry.h"
#include "capture/Monitor.h"
#include "capture/ScreenShot.h"

namespace snaplite::capture {

class CaptureSession {
public:
    enum class Result { Cancelled, Confirmed, Failed };
    struct Outcome { Result result; Rect selection; };     // selection 为截图坐标
    // 阻塞运行模态消息循环直到会话结束；source / monitors 可注入
    static Outcome Run(HINSTANCE inst, IScreenSource& source, IMonitorProvider* monitors = nullptr);   // 可为 nullptr = 使用系统显示器
    static bool IsRunning();                               // 串行锁：运行中再次调用 Run 直接返回 Failed
};

} // namespace snaplite::capture
