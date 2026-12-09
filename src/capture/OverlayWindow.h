#pragma once

#include <windows.h>

#include <vector>

#include "capture/Geometry.h"
#include "capture/Image.h"
#include "capture/Monitor.h"
#include "capture/ScreenShot.h"
#include "capture/Selection.h"
#include "ui/D2D.h"

namespace snaplite::capture {

// 遮罩窗口：覆盖虚拟屏的置顶弹出窗口，负责冻结截图 / 遮罩 / 选区绘制和键鼠交互。
// 坐标全部是截图坐标（物理像素，原点 = 窗口左上角 = 截图位图 (0,0)）。
class OverlayWindow {
public:
    enum class EndReason { None, Cancelled, Confirmed };

    OverlayWindow(HINSTANCE instance, Image shot, const VirtualScreen& vs,
                  std::vector<MonitorDesc> monitors);
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    // 注册窗口类、建窗口、建 D2D 目标与截图位图；任何一步失败返回 false
    bool Create();
    // 显示窗口并运行模态消息循环，直到用户确认（Confirmed）或取消（Cancelled）
    void Run();

    EndReason Reason() const { return reason_; }
    Rect Selection() const { return result_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void OnMouseDown(Point p, bool doubleClick);
    void OnMouseUp(Point p);
    void OnMouseMove(Point p);
    void Finish(EndReason reason);
    void Shutdown();

    void RequestPaint();                 // 仅在画面状态变化时 InvalidateRect
    void RenderFrame();
    void Draw(ID2D1HwndRenderTarget* target);
    double ScaleFor(Rect r) const;      // 选区所在显示器的 DPI 缩放（96 → 1.0）
    void UpdateCursor(Point p);

    HINSTANCE instance_ = nullptr;
    Image shot_;                        // 冻结的截图
    Rect virtualRect_{};                // 虚拟屏在桌面上的物理像素矩形（窗口位置）
    Rect screen_{};                     // 截图范围 {0,0,W,H}
    std::vector<MonitorDesc> monitors_;
    SelectionModel selection_;

    ui::D2DContext d2d_;
    ID2D1Bitmap* bitmap_ = nullptr;

    HWND hwnd_ = nullptr;
    bool classRegistered_ = false;
    bool ended_ = false;
    bool quitPending_ = false;          // 会话期间收到 WM_QUIT：结束后补发
    EndReason reason_ = EndReason::None;
    Rect result_{};               // 确认时的选区

    // 上次重绘时的画面状态，用来判断是否需要重绘
    SelMode drawnMode_ = SelMode::Idle;
    Rect drawnRect_{};

    Point lastMouse_{};
    HCURSOR currentCursor_ = nullptr;
};

} // namespace snaplite::capture
