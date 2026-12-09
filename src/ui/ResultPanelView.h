#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "capture/Geometry.h"
#include "ocr/OcrTypes.h"
#include "qr/QrDecoder.h"

namespace snaplite::util { class IClipboard; }

namespace snaplite::ui {

// 面板要求父窗口关闭自己时投递的消息（不能在自己的窗口过程里销毁自己）
constexpr UINT kResultPanelCloseMessage = WM_APP + 61;
// 面板操作成功、需要结束截图会话：WPARAM = 1 文字已复制 / 2 二维码内容已复制 / 3 已在浏览器打开（用户 2026-12-09 决定）
constexpr UINT kResultPanelDoneMessage = WM_APP + 62;

// 结果面板：OverlayWindow 的子窗口（WS_CHILD），对照 demo.html 的 .pn。
// 白底圆角、标题栏 34 DIP（#F6F7F9，可拖动）、关闭 ×；
// 内容区使用系统控件：多行 EDIT + 自绘按钮（回复 demo 的按钮样式）；
// 「识别中…」用 80 ms 定时器驱动自绘转圈。坐标为物理像素，内部按 scale（DIP → 物理像素）换算。
class ResultPanelView {
public:
    enum class Kind { Text, Qr };

    using NoticeFn = std::function<void(const wchar_t* text)>;
    using MovedFn = std::function<void(capture::Rect oldRect, capture::Rect newRect)>;

    ResultPanelView() = default;
    ~ResultPanelView();

    ResultPanelView(const ResultPanelView&) = delete;
    ResultPanelView& operator=(const ResultPanelView&) = delete;

    // scale：DIP → 物理像素的缩放（96 DPI → 1.0）。失败返回 false 并写 error（可为 nullptr）。
    bool Create(HWND parent, HINSTANCE instance, double scale, std::wstring* error);
    void Destroy();

    bool Visible() const { return visible_; }
    HWND Hwnd() const { return hwnd_; }
    capture::Rect Rect() const { return rect_; }
    bool Moved() const { return moved_; }

    // 当前内容需要的面板尺寸（物理像素）；宽度固定 320 DIP。
    // maxHeight > 0 时（父窗口传入工作区高度）二维码列表会截断并出现滚动条。
    capture::Size PixelSize() const;
    void SetMaxHeight(int px) { maxHeight_ = px; }

    void ShowBusy(Kind kind, const std::wstring& message);
    void ShowProgress(const ocr::Progress& progress);
    void ShowText(const ocr::OcrResult& result);
    void ShowQr(const std::vector<qr::QrItem>& items);
    void ShowError(Kind kind, const std::wstring& error);
    void Hide();

    // 设置窗口位置与尺寸（物理像素）并显示；父窗口在内容变化后重新调用以重新定位
    void Place(capture::Rect rect);

    void SetClipboard(util::IClipboard* clipboard) { clipboard_ = clipboard; }
    void SetOnNotice(NoticeFn cb) { onNotice_ = std::move(cb); }
    void SetOnMoved(MovedFn cb) { onMoved_ = std::move(cb); }

private:
    enum class State { Hidden, Busy, Text, TextEmpty, TextError, QrList, QrEmpty, QrError };
    struct QrRow {
        std::wstring text;
        bool openable = false;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK ContainerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    LRESULT Handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleContainer(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void BuildChildren();          // 按 state_ 创建系统控件（不清位置）
    void DestroyChildren();
    void LayoutChildren();         // 按 rect_ 计算子控件位置
    void UpdateRegion();           // 白底圆角窗口区域
    void PaintPanel(HDC dc);
    void PaintQrContainer(HWND container, HDC dc);
    void PaintBusy(HDC dc, const RECT& body);
    void DrawOwnerButton(const DRAWITEMSTRUCT& item);
    void ScrollQrBy(int deltaPx);

    bool CopyText(const std::wstring& text, WPARAM doneCode);
    void CopyOcrText();
    void CopyQrRow(size_t index);
    void OpenQrRow(size_t index);
    void Notify(const wchar_t* text);
    void RequestClose();

    int D(double dip) const;                       // DIP → 物理像素（四舍五入）
    capture::Size CalculateSize() const;
    int MeasureWrapped(HWND reference, HFONT font, const std::wstring& text, int width, int maxHeight) const;
    HWND CreateChildButton(HWND parent, int id, const std::wstring& text, HFONT font);
    std::wstring EditText(HWND edit) const;        // EDIT 内容，CRLF → LF
    static std::wstring ToCrlf(const std::wstring& text);

    HWND parent_ = nullptr;
    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    double scale_ = 1.0;
    bool classRegistered_ = false;
    bool visible_ = false;
    bool moved_ = false;
    capture::Rect rect_{};
    int maxHeight_ = 0;

    State state_ = State::Hidden;
    Kind kind_ = Kind::Text;
    std::wstring busyText_ = L"识别中…";
    std::wstring progressText_;
    std::wstring text_;
    std::wstring error_;
    std::vector<QrRow> rows_;

    HWND edit_ = nullptr;                          // 文字结果 / 空结果的 EDIT
    HWND footer_[2] = {nullptr, nullptr};          // 0 关闭 / 1 复制
    int footerCount_ = 0;
    HWND container_ = nullptr;                     // 二维码列表的滚动容器
    std::vector<HWND> rowEdits_;
    std::vector<HWND> rowCopy_;
    std::vector<HWND> rowOpen_;
    std::vector<RECT> rowRects_;                   // 容器坐标
    std::vector<RECT> rowEditRects_;
    std::vector<RECT> rowButtonRects_;
    std::vector<int> rowTextHeights_;
    int contentHeight_ = 0;
    int scrollY_ = 0;
    WNDPROC editProc_ = nullptr;

    HFONT fontTitle_ = nullptr;                    // 标题：Microsoft YaHei UI 13 DIP 粗体
    HFONT fontText_ = nullptr;                     // 正文：Microsoft YaHei UI 13 DIP
    HFONT fontSmall_ = nullptr;                    // 进度 / 空提示：Microsoft YaHei UI 12 DIP
    HFONT fontMono_ = nullptr;                     // 二维码内容：Consolas 13 DIP
    HFONT fontButton_ = nullptr;                   // 按钮文字：Microsoft YaHei UI 12 DIP

    int spinAngle_ = 0;                            // 转圈起始角（度）
    bool dragging_ = false;
    bool closePressed_ = false;                    // 在 × 上按下且未松开
    POINT dragOffset_{};                           // 鼠标相对窗口左上角（物理像素）

    util::IClipboard* clipboard_ = nullptr;
    NoticeFn onNotice_;
    MovedFn onMoved_;
};

} // namespace snaplite::ui
