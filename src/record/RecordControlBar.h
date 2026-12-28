#pragma once

// v1.0.3 区域录制 · 悬浮控制条（主线程专属，不得跨线程访问）
// 反自录：SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)，不可用时移出选区并提示。

#include <windows.h>

#include <functional>
#include <string>

#include "capture/Geometry.h"

namespace snaplite::record {

class RecordControlBar
{
public:
    RecordControlBar() = default;
    ~RecordControlBar();

    RecordControlBar(const RecordControlBar&) = delete;
    RecordControlBar& operator=(const RecordControlBar&) = delete;

    // selection 为截图位图局部坐标；内部自行加上虚拟屏原点换算为屏幕绝对坐标定位。
    // 三个回调在 WM_COMMAND 中同步调用（只切状态，不做编码）。
    bool Create(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                std::function<void()> onPause, std::function<void()> onStop,
                std::function<void()> onDiscard);
    void Destroy();
    void UpdateElapsed(const std::wstring& text);
    void SetPaused(bool paused);
    void SetProgress(int percent);      // -1 = 不确定态（Finalize 期间），0..100 = 进度
    bool IsWindow() const { return hwnd_ != nullptr; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void Place(const capture::Rect& selection, unsigned dpi);
    bool AffinityOk() const { return affinityOk_; }

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND state_ = nullptr;
    HWND timer_ = nullptr;
    HWND pause_ = nullptr;
    HWND stop_ = nullptr;
    HWND discard_ = nullptr;
    HWND signature_ = nullptr;
    HWND progress_ = nullptr;
    bool classRegistered_ = false;
    bool affinityOk_ = false;
    bool paused_ = false;
    std::function<void()> onPause_;
    std::function<void()> onStop_;
    std::function<void()> onDiscard_;
};

} // namespace snaplite::record
