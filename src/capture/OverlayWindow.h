#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "annotate/AnnotationStack.h"
#include "annotate/Style.h"
#include "capture/Geometry.h"
#include "capture/Image.h"
#include "capture/Monitor.h"
#include "capture/ScreenShot.h"
#include "capture/Selection.h"
#include "ui/D2D.h"
#include "ui/Toolbar.h"
#include "ui/ToolbarView.h"
#include "util/Clipboard.h"
#include "util/SaveDialog.h"

namespace snaplite::capture {

// 遮罩窗口：覆盖虚拟屏的置顶弹出窗口，负责冻结截图 / 遮罩 / 选区 / 工具栏绘制和键鼠交互。
// 坐标全部是截图坐标（物理像素，原点 = 窗口左上角 = 截图位图 (0,0)）。
class OverlayWindow {
public:
    enum class EndReason { None, Cancelled, Confirmed, Copied, Saved };

    // clipboard / saveDialog 为 nullptr 时使用系统实现
    OverlayWindow(HINSTANCE instance, Image shot, const VirtualScreen& vs,
                  std::vector<MonitorDesc> monitors,
                  util::IClipboard* clipboard = nullptr, util::ISaveDialog* saveDialog = nullptr);
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    // 注册窗口类、建窗口、建 D2D 目标与截图位图；任何一步失败返回 false
    bool Create();
    // 显示窗口并运行模态消息循环，直到用户复制 / 保存 / 确认或取消
    void Run();

    EndReason Reason() const { return reason_; }
    Rect Selection() const { return result_; }
    const std::wstring& SavedPath() const { return savedPath_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void OnMouseDown(Point p, bool doubleClick);
    void OnMouseUp(Point p);
    void OnMouseMove(Point p);
    void OnTimer(UINT_PTR id);
    void Finish(EndReason reason);
    void Shutdown();

    // ---- 工具栏（2b）----
    // 只在 Adjust 状态显示；拖动 / 缩放过程中隐藏
    bool ToolbarShown() const;
    // 工具栏的尺寸和位置：按选区所在显示器的 DPI 和工作区计算
    ui::ToolbarMetrics ToolbarMetricsFor(Rect sel) const;
    ui::ToolbarLayout ToolbarLayoutFor(Rect sel, const ui::ToolbarMetrics& metrics) const;
    // p 是否落在工具栏矩形内；*index 为按钮下标（分隔线、内边距为 -1）
    bool PointOnToolbar(Point p, int* index) const;
    void SetHover(int index);
    void TriggerTool(int index);
    void DoCopy();      // 复制到剪贴板，成功即结束会话；失败在遮罩顶部提示 3 秒
    void DoSave();      // 另存为，成功即结束会话；取消或失败回到工具栏

    // ---- 标注（3a）----
    void SyncToolbar();                              // 撤销可用状态 / 工具选中态
    void ToggleTool(annotate::Tool tool);
    void BeginDraw(Point p);
    void UpdateDraw(Point p);
    void EndDraw();
    Point ClampToSelection(Point p) const;
    double SelectionDpi() const;
    void ShowTopHint(const wchar_t* text);           // 顶部提示 3 秒

    void RequestPaint(bool force = false);           // 仅在画面状态变化时 InvalidateRect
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

    // 可注入的服务（为 nullptr 时用系统实现）
    util::IClipboard* clipboard_ = nullptr;
    util::ISaveDialog* saveDialog_ = nullptr;

    ui::D2DContext d2d_;
    ID2D1Bitmap* bitmap_ = nullptr;

    HWND hwnd_ = nullptr;
    bool classRegistered_ = false;
    bool ended_ = false;
    bool quitPending_ = false;          // 会话期间收到 WM_QUIT：结束后补发
    EndReason reason_ = EndReason::None;
    Rect result_{};               // 结束时的选区（确认 / 复制 / 保存时作为结果）
    std::wstring savedPath_;     // 保存成功时的完整路径

    // ---- 工具栏状态 ----
    std::vector<ui::ToolItem> tools_;
    ui::ToolbarView toolbarView_;
    int hoverTool_ = -1;              // 悬停的按钮下标；-1 = 无
    bool toolbarPressed_ = false;     // 鼠标在工具栏上按下且未松开
    bool tooltipVisible_ = false;     // 悬停 400 ms 后显示提示
    const wchar_t* hintText_ = nullptr;  // 顶部提示文字（复制失败 / 保存对话框打不开）
    bool copyHintVisible_ = false;    // 复制失败的顶部提示（3 秒）

    // ---- 标注状态（3a）----
    annotate::AnnotationStack annotations_;
    annotate::StyleState style_;
    annotate::Tool activeTool_ = annotate::Tool::None;
    bool drawing_ = false;
    annotate::Annotation drafting_;

    // 上次重绘时的画面状态，用来判断是否需要重绘
    SelMode drawnMode_ = SelMode::Idle;
    Rect drawnRect_{};
    int drawnHover_ = -1;
    bool drawnTooltip_ = false;
    bool drawnHint_ = false;
    annotate::Tool drawnTool_ = annotate::Tool::None;
    size_t drawnAnnoCount_ = 0;

    Point lastMouse_{};
    HCURSOR currentCursor_ = nullptr;
};

} // namespace snaplite::capture
