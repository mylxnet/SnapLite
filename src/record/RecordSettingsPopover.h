#pragma once

// v1.0.7 录制设置浮层（非模态、紧贴待录制控制条，无确定 / 取消按钮，每项改动即时写回 RecordOptions）

#include <windows.h>
#include <string>

#include "capture/Geometry.h"
#include "record/RecordOptions.h"

namespace snaplite::record {

class RecordSettingsPopover
{
public:
    RecordSettingsPopover() = default;
    ~RecordSettingsPopover();

    RecordSettingsPopover(const RecordSettingsPopover&) = delete;
    RecordSettingsPopover& operator=(const RecordSettingsPopover&) = delete;

    // anchorScreenRect 为待录制控制条的屏幕绝对坐标矩形；options 为引用，浮层内每次改动即时写回。
    bool Create(HINSTANCE inst, HWND owner, const capture::Rect& anchorScreenRect, unsigned dpi,
                RecordOptions& options);
    void Destroy();
    // 选区移动/缩放导致控制条位置变化时调用，浮层跟随重新定位
    void MoveNear(const capture::Rect& anchorScreenRect, unsigned dpi);
    // 开始录制时校验失败的兜底入口：聚焦到第一个不合法字段
    void FocusFirstError();
    bool IsWindow() const { return hwnd_ != nullptr; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                             UINT_PTR subclassId, DWORD_PTR refData);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void CreateControls();
    void RecreateFonts();
    void LayoutControls();
    void InitValues();
    void DeleteResources();
    void UpdateAudioUi();
    void ApplyValidation();
    void BrowseFolder();
    void RegenerateFileName();
    void Reposition(const capture::Rect& anchorScreenRect, unsigned dpi);
    int S(int value) const;
    std::wstring GetText(HWND hwnd) const;

    HWND hwnd_ = nullptr;
    RecordOptions* options_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HWND owner_ = nullptr;
    bool classRegistered_ = false;
    bool ready_ = false;
    unsigned dpi_ = 96;

    HWND dir_ = nullptr;
    HWND browse_ = nullptr;
    HWND name_ = nullptr;
    HWND regen_ = nullptr;
    HWND quality_ = nullptr;
    HWND qualityDetail_ = nullptr;
    HWND audioCheck_ = nullptr;
    HWND audioState_ = nullptr;
    HWND audioSource_ = nullptr;
    HWND pointerCheck_ = nullptr;
    HWND pointerState_ = nullptr;
    HWND error_ = nullptr;
    HWND title_ = nullptr;
    HWND subtitle_ = nullptr;
    HWND labelDir_ = nullptr;
    HWND labelName_ = nullptr;
    HWND labelQuality_ = nullptr;
    HWND labelAudio_ = nullptr;
    HWND labelAudioSource_ = nullptr;
    HWND labelPointer_ = nullptr;

    HFONT font_ = nullptr;
    HFONT boldFont_ = nullptr;
    HFONT smallFont_ = nullptr;
    HBRUSH whiteBrush_ = nullptr;
    HBRUSH errBrush_ = nullptr;

    int width_ = 0;
    int height_ = 0;
    bool dirInvalid_ = false;
    bool nameInvalid_ = false;
    std::wstring errorText_;
};

} // namespace snaplite::record
