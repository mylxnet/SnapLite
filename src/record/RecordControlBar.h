#pragma once

// v1.0.3 区域录制 · 选区边框 + 左上角录制控制条（主线程专属，不得跨线程访问）
// 边框窗口：仅画选区白 / 红边框，内部透明（色键）且鼠标穿透，选区里透出实时桌面；
// 控制条窗口：锚定选区左上角，显示「正在录制 / 已暂停 / 正在生成视频」、计时与暂停 / 停止 / 放弃。
// 反自录：两个窗口都调用 SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)。

#include <windows.h>

#include <atomic>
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
    // 三个回调在鼠标抬起（点中按钮）时同步调用（只切状态，不做编码）。
    bool Create(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                std::function<void()> onPause, std::function<void()> onStop,
                std::function<void()> onDiscard, bool audioLevelEnabled = false);
    // 待录制阶段：只创建左上角「● 待录制｜齿轮｜开始录制｜取消」控制条（无选区边框窗口）；
    // 选区由 OverlayWindow 保持可调整，移动 / 缩放后调用 MoveTo 跟随。
    bool CreateReady(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                     std::function<void()> onStart, std::function<void()> onCancel,
                     std::function<void()> onToggleSettings);
    void MoveTo(const capture::Rect& selection, unsigned dpi);
    void Destroy();
    void UpdateElapsed(const std::wstring& text);
    void SetPaused(bool paused);
    void SetProgress(int percent);      // -1 = 不确定态（Finalize 期间），0..100 = 进度
    // 归一化 0..1 音量电平；可在音频线程调用，仅写原子值并触发控制条重绘
    void SetAudioLevel(float level01);
    // 控制条当前的屏幕绝对坐标矩形，供 OverlayWindow 定位录制设置浮层使用
    capture::Rect ScreenRect() const;
    bool IsWindow() const { return hwnd_ != nullptr; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK BorderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleBorderMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void BuildMetrics(unsigned dpi);
    void DeleteFonts();
    capture::Rect BarRectFor(const capture::Rect& selection, unsigned dpi) const;
    void PaintBar(HDC dc);
    void PaintBorder(HWND hwnd, HDC dc);
    void DrawButton(HDC dc, const RECT& rc, const wchar_t* text, int id);
    void DrawGearIcon(HDC dc, const RECT& rc);
    int HitButton(int x, int y) const;
    void Trigger(int id);
    bool AffinityOk() const { return affinityOk_; }

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;               // 左上角控制条
    HWND border_ = nullptr;             // 选区边框（透明、穿透）
    bool classRegistered_ = false;
    bool borderClassRegistered_ = false;
    bool affinityOk_ = false;
    bool readyMode_ = false;            // 待录制控制条（仅「录制 / 取消」）
    bool paused_ = false;
    bool finalizing_ = false;
    int progress_ = 0;
    bool dotPhase_ = false;
    bool trackingMouse_ = false;
    int hover_ = -1;
    int pressed_ = -1;
    std::wstring elapsed_ = L"00:00:00";
    bool audioLevelEnabled_ = false;    // 录制中是否显示电平条（声音关闭时不显示、不占宽度）
    std::atomic<float> audioLevel_{0.0f};

    unsigned dpi_ = 96;
    HFONT uiFont_ = nullptr;
    HFONT timerFont_ = nullptr;
    HFONT btnFont_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int padX_ = 0;
    int gap_ = 0;
    int dotX_ = 0;
    int dotSize_ = 0;
    int dotGap_ = 0;
    int stateX_ = 0;
    int stateW_ = 0;
    int timerX_ = 0;
    int timerW_ = 0;
    int vuX_ = 0;
    int vuW_ = 0;
    int sepX_ = 0;
    int sepW_ = 1;
    int sepGap_ = 0;
    int btnH_ = 0;
    int btnPad_ = 0;
    int pauseW_ = 0;
    int stopW_ = 0;
    int discardW_ = 0;
    int gearW_ = 0;
    RECT pauseRc_{};
    RECT stopRc_{};
    RECT discardRc_{};
    RECT gearRc_{};
    UINT_PTR timerId_ = 0;

    std::function<void()> onPause_;
    std::function<void()> onStop_;
    std::function<void()> onDiscard_;
    std::function<void()> onStart_;
    std::function<void()> onCancel_;
    std::function<void()> onToggleSettings_;
};

} // namespace snaplite::record
