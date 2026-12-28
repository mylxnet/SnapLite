#pragma once

#include <windows.h>

#include <string>
#include <vector>
#include <memory>

#include "annotate/AnnotationStack.h"
#include "annotate/Mosaic.h"
#include "annotate/Style.h"
#include "capture/Geometry.h"
#include "capture/Image.h"
#include "capture/Monitor.h"
#include "capture/ScreenShot.h"
#include "capture/Selection.h"
#include "ocr/RecognizeJob.h"
#include "settings/Settings.h"
#include "ui/D2D.h"
#include "ui/ResultPanelView.h"
#include "ui/StyleBar.h"
#include "ui/StyleBarView.h"
#include "ui/Toolbar.h"
#include "ui/ToolbarView.h"
#include "util/Clipboard.h"
#include "util/SaveDialog.h"

namespace snaplite::capture {

// 遮罩窗口：覆盖虚拟屏的置顶弹出窗口，负责冻结截图 / 遮罩 / 选区 / 工具栏绘制和键鼠交互。
// 坐标全部是截图坐标（物理像素，原点 = 窗口左上角 = 截图位图 (0,0)）。
class OverlayWindow {
public:
    enum class EndReason { None, Cancelled, Confirmed, Copied, Saved, PanelDone, Record };

    // clipboard / saveDialog / settings 为 nullptr 时使用系统实现 / 不读写设置。
    // v1.0.3：recordMode = true 时进入区域录制框选（精简两项工具栏、Enter/双击确认、不写标注样式）。
    // 默认 false，既有截图会话与 115 个单测调用签名不变。
    OverlayWindow(HINSTANCE instance, Image shot, const VirtualScreen& vs,
                  std::vector<MonitorDesc> monitors,
                  util::IClipboard* clipboard = nullptr, util::ISaveDialog* saveDialog = nullptr,
                  settings::Settings* settings = nullptr, bool recordMode = false);
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    // 注册窗口类、建窗口、建 D2D 目标与截图位图；任何一步失败返回 false
    bool Create();
    // 显示窗口并运行模态消息循环，直到用户复制 / 保存 / 确认或取消
    void Run();

    EndReason Reason() const { return reason_; }
    const std::wstring& DoneNotice() const { return doneNotice_; }   // PanelDone 时托盘提示文字
    Rect Selection() const { return result_; }
    const std::wstring& SavedPath() const { return savedPath_; }
    // 会话期间标注样式是否被属性栏改过（用于结束后决定是否保存设置）
    bool StyleChanged() const { return styleChanged_; }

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

    // ---- 属性栏（3b）----
    bool StyleBarShown() const;                      // 工具选中且有选区时显示，取消选中隐藏
    ui::StyleBarMetrics StyleMetricsFor(Rect sel) const;
    Rect StyleBarRectFor(Rect sel, const ui::ToolbarLayout& toolbar,
                         const ui::StyleBarMetrics& metrics) const;
    bool PointOnStyleBar(Point p, int* index) const; // 分隔线 / 空白 index = -1
    void SyncStyleBar();                             // 按当前工具与样式重建属性栏模型
    void DoCopy();      // 复制到剪贴板，成功即结束会话；失败在遮罩顶部提示 3 秒
    void DoSave();      // 另存为，成功即结束会话；取消或失败回到工具栏

    // ---- 识别结果面板（4b）----
    void StartRecognition(ocr::JobKind kind);        // 关旧面板 / 取消旧任务 → token+1 → 启动新任务
    void CloseResultPanel(bool cancelJob);           // 取消任务、销毁面板、token+1
    void PlacePanel(bool initial);                   // 按内容大小定位（拖动过之后不再自动定位）
    void OnJobResult(std::unique_ptr<ocr::JobResult> result);
    void InvalidatePanelShadow();                    // 让遮罩重绘面板背后的阴影区域
    void DrawPanelShadow(ID2D1HwndRenderTarget* target);

    // ---- 标注（3a）----
    void SyncToolbar();                              // 撤销可用状态 / 工具选中态
    void ToggleTool(annotate::Tool tool);
    void SetStyle(const annotate::StyleState& style);        // 属性栏改动；写回内存设置并标记变化
    void BeginDraw(Point p);
    void UpdateDraw(Point p);
    void EndDraw();
    Point ClampToSelection(Point p) const;
    double SelectionDpi() const;
    void ShowTopHint(const wchar_t* text);           // 顶部提示 3 秒

    // ---- 文字标注（3b）----
    void BeginText(Point p);                         // 在点击处创建子 EDIT 控件
    void CommitText();                               // 去空白后非空则入栈并删除编辑框
    void ResizeEdit();                               // 宽度随内容增长，不超出选区右边
    void DestroyEditControl();                       // 只删控件与字体，不入栈
    static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleEditMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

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
    std::wstring doneNotice_;
    Rect result_{};               // 结束时的选区（确认 / 复制 / 保存时作为结果）
    std::wstring savedPath_;     // 保存成功时的完整路径

    // ---- 工具栏状态 ----
    std::vector<ui::ToolItem> tools_;
    ui::ToolbarView toolbarView_;
    ui::StyleBarView styleBarView_;                  // 属性栏绘制（3b）
    std::vector<ui::StyleItem> styleItems_;
    Rect styleBarRect_{};
    int hoverTool_ = -1;              // 悬停的按钮下标；-1 = 无
    bool toolbarPressed_ = false;     // 鼠标在工具栏上按下且未松开
    bool styleBarPressed_ = false;    // 鼠标在属性栏上按下且未松开
    bool tooltipVisible_ = false;     // 悬停 400 ms 后显示提示
    const wchar_t* hintText_ = nullptr;  // 顶部提示文字（复制失败 / 保存对话框打不开）
    bool copyHintVisible_ = false;    // 复制失败的顶部提示（3 秒）

    // ---- 标注状态（3a）----
    annotate::AnnotationStack annotations_;
    annotate::StyleState style_;
    annotate::StyleState initialStyle_;               // 会话开始时的样式，用于判断是否需要保存
    settings::Settings* settings_ = nullptr;          // 可为空（测试）：不读不写设置
    bool styleChanged_ = false;
    bool recordMode_ = false;                        // v1.0.3 录制框选模式
    annotate::Tool activeTool_ = annotate::Tool::None;
    bool drawing_ = false;
    annotate::Annotation drafting_;

    // ---- 马赛克（3b）----
    std::unique_ptr<annotate::MosaicBuilder> mosaic_;   // 拖动期间有效
    annotate::MosaicMode mosaicMode_ = annotate::MosaicMode::Brush;   // 按下时捕获

    // ---- 文字编辑框（3b）----
    HWND edit_ = nullptr;                // 子 EDIT 控件；非空表示正在编辑
    WNDPROC editProc_ = nullptr;         // EDIT 原始窗口过程（子类化后转回它）
    HFONT editFont_ = nullptr;           // 与当前字号一致的字体
    annotate::PointF editPos_{};         // 文字左上角（截图坐标）
    float editFontPx_ = 0;               // 字号（物理像素）
    uint32_t editColor_ = 0;             // 0xRRGGBB

    // ---- 识别结果面板（4b）----
    std::unique_ptr<ui::ResultPanelView> panel_;   // 无面板时不创建
    std::unique_ptr<ocr::RecognizeJob> job_;       // 同一时间只有一个识别任务
    unsigned jobToken_ = 0;                        // 每次新识别递增，过期结果丢弃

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
