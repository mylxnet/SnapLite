#pragma once

#include <windows.h>

#include <string>

#include "capture/Geometry.h"
#include "capture/Monitor.h"
#include "capture/ScreenShot.h"
#include "settings/Settings.h"
#include "util/Clipboard.h"
#include "util/SaveDialog.h"

namespace snaplite::capture {

class CaptureSession {
public:
    // Confirmed 是 2a 的结果（Enter 确认）；2b 起 Enter 改为复制，不再出现，保留枚举值兼容
    enum class Result { Cancelled, Confirmed, Failed, Copied, Saved, PanelDone, Recorded, RecordFailed };
    struct Outcome {                                     // selection 为截图坐标
        Result result = Result::Cancelled;
        Rect selection;
        std::wstring savedPath;                          // Saved 时的完整路径
        std::wstring error;                              // Failed 的原因
        std::wstring notice;                             // PanelDone 时的托盘提示
    };
    struct Services {                                    // 全部可为 nullptr = 系统实现
        util::IClipboard* clipboard = nullptr;
        util::ISaveDialog* saveDialog = nullptr;
    };
    // 阻塞运行模态消息循环直到会话结束；source / monitors / services 可注入，省略即用系统实现。
    // settings 非空时读取标注样式，会话结束样式有变化则保存（nullptr = 不读不写，测试用）。
    // 接口原文是 Run(inst, source, monitors = nullptr, services = {})；Services 带默认成员初始值，
    // GCC 不允许在类内部把它用作默认实参，因此拆成两个重载，可用的调用形式不变。
    static Outcome Run(HINSTANCE inst, IScreenSource& source, IMonitorProvider* monitors = nullptr,
                       settings::Settings* settings = nullptr);
    static Outcome Run(HINSTANCE inst, IScreenSource& source, IMonitorProvider* monitors,
                       Services services, settings::Settings* settings = nullptr);

    // v1.0.3 录制流程的可注入控制：把「另存为对话框」与状态通知从会话里剥离，便于单测用假实现。
    class IRecordControl {
    public:
        virtual ~IRecordControl() = default;
        // 遮罩销毁后调用；返回 false = 用户取消（或打不开，error 由调用方记录）
        virtual bool ConfirmSavePath(HWND owner, const std::wstring& defaultName, std::wstring& path) = 0;
        // 录制状态变化（开始 / 暂停 / 收尾），默认忽略
        virtual void OnState(const std::wstring& text) { (void)text; }
    };

    // 录制会话：框选 → 遮罩销毁 → 另存为 → 开录 → 控制条 → 结束；模态阻塞直到录制结束。
    // 与 Run 共享 g_running 串行锁；control = nullptr 时用系统另存为对话框。
    static Outcome RunRecord(HINSTANCE inst, IScreenSource& source,
                              const settings::Settings& settings,
                              IRecordControl* control = nullptr);
    static bool IsRunning();                             // 串行锁：运行中再次调用 Run 直接返回 Failed
};

} // namespace snaplite::capture
