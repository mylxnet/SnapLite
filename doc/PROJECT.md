# SnapLite v1.0.3 区域录屏功能开发技术文档（PROJECT.md）

> 阶段：四阶段流程之 ④ 详细技术文档（依据已确认的 `doc/DESIGN.md` 与 `prototype/record-demo.html` 编写）
> 基线版本：`v1.0.2`（`https://github.com/mylxnet/SnapLite`，tag `31342d2`）
> 目标版本：`v1.0.3`
> 编码后端：Media Foundation Sink Writer（H.264 / MP4）
> 交付路径：C — 源码、构建脚本与文档；本机 macOS 不构建/运行/测试，用户在 Windows 端编译与验收
> 署名：by Mr lin

---

## 1. 范围与硬约束

### 1.1 实现范围

新增「划定区域内录制屏幕并生成视频」，与现有截图主流程并行存在、互不干扰：

- 独立入口（热键 `Control|Shift|R` + 托盘菜单「录制区域」），复用现有遮罩与选区交互；
- 选区确认后销毁遮罩，只抓选区矩形，按目标帧率编码为 H.264/MP4；
- 悬浮控制条提供计时、暂停/继续、停止并生成、放弃；
- 录制前弹另存为确定目标路径，停止后托盘气泡提示结果，失败给出可读原因。

### 1.2 不可突破的硬约束

| 约束 | 落实方式 |
|---|---|
| 零新增第三方依赖 | 只链接 Windows 系统库 `mfplat`、`mfreadwrite`、`mfuuid`；`vcpkg.json` 保持 `1.0.0` 不动 |
| 单文件、免装依赖 | 不引入外部 DLL；不改动 `-Os / -Wl,--gc-sections / -Wl,--strip-all` 链接策略 |
| 许可宽松可商用 | 全部代码为本项目自研 MIT；MF 属 Windows 系统组件 |
| 中文一致 | 沟通、代码注释、提交信息、错误提示、文档一律中文 |
| 版本号三处一致 | `CMakeLists.txt` `project(... VERSION 1.0.3)` 为唯一来源，`version.h` 派生，界面/文档/产物同号 |
| 防重复启动 | 录制会话与截图会话共用 `CaptureSession::g_running` 原子串行锁 |
| 不记忆旧路径 | 每次另存为 `SetClientGuid + ClearClientData + SetFolder(视频)` |
| 署名 | 界面保留 `by Mr lin`，版本号写在署名前 |
| 测试与文档同步 | 新增纯逻辑用例进 `test/` 与 `test_trae/`，同步 `doc/TEST.md`、`doc/PROJECT_STATE.md`、`README.md`、`CHANGELOG.md` |

### 1.3 明确不做（写入已知限制）

音频采集与 AAC 混流、鼠标高亮/点击动画、FFmpeg、WGC（Windows Graphics Capture）、Windows N/KN 媒体功能包自动安装、本机 macOS 构建与运行。

---

## 2. 总体架构与模块边界

### 2.1 分层

```
┌─────────────────────────────────────────────────────────────┐
│ app 层：App（隐藏消息窗、双热键、WM_COMMAND）、TrayIcon      │
│         负责入口触发、串行锁判断、托盘气泡、设置对话框联动   │
├─────────────────────────────────────────────────────────────┤
│ capture 层：CaptureSession（模态会话与串行锁）              │
│             OverlayWindow（框选遮罩，录制模式精简工具栏）   │
│             GdiScreenSource::CaptureRect（只抓选区矩形）    │
├─────────────────────────────────────────────────────────────┤
│ record 层（新增）：RecordControlBar（UI 窗口，主线程）      │
│                    RecordController（状态机 + 双 jthread）  │
│                    FrameGrabber（GDI 抓帧，grabber 线程）  │
│                    VideoEncoder（MF Sink Writer，encoder）  │
├─────────────────────────────────────────────────────────────┤
│ 基础层：Settings / Validate / SaveDialog / Logger / Paths   │
└─────────────────────────────────────────────────────────────┘
```

线程归属（严格禁止跨线程操作窗口与 COM）：

| 线程 | 职责 | 禁止事项 |
|---|---|---|
| 主 UI 线程 | 遮罩、另存为对话框、控制条窗口、托盘气泡、状态切换 | 不得访问 `IMFSinkWriter`、不得同步等待编码 |
| `grabber_`（`std::jthread`） | 复用 DIB section 抓选区帧，按帧率节流入队 | 不得创建窗口、不得写文件 |
| `encoder_`（`std::jthread`） | 独立 `CoInitializeEx` + `MFStartup`，独占 `IMFSinkWriter` 写帧与 `Finalize` | 不得访问 HWND、不得直接触发 UI |

### 2.2 新增目录结构

```
src/record/
├── FrameGrabber.h/.cpp        # 选区坐标规整、帧抓取、DIB 复用
├── VideoEncoder.h/.cpp        # MF Sink Writer 封装、COM RAII
├── RecordController.h/.cpp    # 有界队列、状态机、双线程生命周期
└── RecordControlBar.h/.cpp    # 悬浮控制条窗口、DPI、防自录
```

`prototype/record-demo.html` 为③阶段已确认的交互原型，随源码一并保留（README 结构树同步登记）。

---

## 3. 现有模块接口改造规格

### 3.1 `capture/ScreenShot.h/.cpp`

新增纯函数与抓选区实现：

```cpp
class IScreenSource {
public:
    virtual ~IScreenSource() = default;
    virtual bool Capture(Image& out, VirtualScreen& vs) = 0;
    // 新增：只抓虚拟屏物理像素矩形 region；失败返回 false
    virtual bool CaptureRect(const Rect& region, Image& out) { (void)region; (void)out; return false; }
};
class GdiScreenSource : public IScreenSource {
public:
    bool Capture(Image& out, VirtualScreen& vs) override;
    bool CaptureRect(const Rect& region, Image& out) override;
};

// 纯函数（供单测）：把虚拟屏坐标换算为整屏位图内局部坐标
// local.x = virtual.x - vs.bounds.x，local.y = virtual.y - vs.bounds.y
Rect ToVirtualScreenLocal(const Rect& virtualRect, const VirtualScreen& vs);
```

`CaptureRect` 实现要点：
1. 校验 `region.w > 0 && region.h > 0`，且不超过 `SM_CXVIRTUALSCREEN / SM_CYVIRTUALSCREEN`；
2. `GetDC(nullptr)` 取屏幕 DC（`BitBlt` 源坐标直接用 `region.x/y`，天然支持负坐标）；
3. 创建兼容 DC + `CreateDIBSection`，`biWidth = region.w`、`biHeight = -region.h`、`biBitCount = 32`、`BI_RGB`；
4. `BitBlt(mem, 0, 0, region.w, region.h, screen, region.x, region.y, SRCCOPY | CAPTUREBLT)`；
5. 失败时按 `GetLastError()` 写 `log::ErrorW`，返回 `false`；成功则拷贝 `region.w*region.h*4` 字节到 `Image`，Alpha 补 `0xFF`；
6. 按 `SelectObject` 恢复 → `DeleteObject(dib)` → `DeleteDC(mem)` → `ReleaseDC(nullptr, screen)` 严格逆序释放，任何早退分支都不泄漏 GDI 对象。

### 3.2 `capture/OverlayWindow.h/.cpp`

```cpp
enum class EndReason { None, Cancelled, Confirmed, Copied, Saved, PanelDone, Record };
```

- 构造参数新增 `bool recordMode = false`（默认 `false`，既有截图与单测调用不破签名）。
- `recordMode == true` 时：
  - `tools_` 使用精简的 `RecordToolbar()`（仅「开始录制」「取消」两项），隐藏标注/属性栏/结果面板相关交互；
  - 顶部提示为 `L"拖动划定录制区域，Enter / 双击开始录制，ESC 取消"`；
  - 确认选区 → `Finish(EndReason::Record)`；取消 → `EndReason::Cancelled`；
  - 不写标注样式回设置（与截图会话一致，`styleChanged_` 保持 `false`）。
- `EndReason::Record` 时 `result_ = selection_`，随后 `overlay` 作用域结束，**先销毁遮罩窗口**再把选区交给录制流程（关键防自录约束）。

### 3.3 `capture/CaptureSession.h/.cpp`

```cpp
enum class Result { Cancelled, Confirmed, Failed, Copied, Saved, PanelDone, Recorded, RecordFailed };
struct Outcome {
    Result result = Result::Cancelled;
    Rect selection;
    std::wstring savedPath;
    std::wstring error;
    std::wstring notice;
};
```

- 新增静态入口（保留原两个 `Run` 重载不变，避免破坏 115 个既有用例）：

```cpp
// 录制会话：选区确认后接管录制，模态阻塞到录制结束
static Outcome RunRecord(HINSTANCE inst, IScreenSource& source,
                         const settings::Settings& settings,
                         IRecordControl* control = nullptr);
```

- `RunRecord` 与 `Run` 共享 `g_running` 原子锁与 `RunningGuard`；`RunRecord` 内部完成：
  1. `source.Capture(shot, vs)` 取冻结底图；
  2. `OverlayWindow(..., recordMode = true)` 框选 → `EndReason::Record`；
  3. **遮罩析构后**调用 `control->ConfirmSavePath(...)`（由 `App` 提供 `ISaveDialog` 实现）拿目标路径；取消则返回 `Result::Cancelled`；
  4. 构造 `record::RecordController`，调用 `Start(...)`，阻塞直到 `WaitUntilFinished()`；
  5. 成功返回 `Result::Recorded` + `savedPath`，失败返回 `Result::RecordFailed` + `error`。
- `IRecordControl` 抽象出保存对话框与托盘回调，便于单测注入假实现（不弹真对话框）。

### 3.4 `ui/Toolbar.h/.cpp`、`ToolbarView.cpp`

**不改动**。录制入口在框选前触发，框选内使用 `OverlayWindow` 的精简两项工具栏，原截图工具栏 15 项与图标表完全不变（对应 DESIGN.md 推荐项 1）。

### 3.5 `settings/Settings.h/.cpp`、`Validate.cpp`、`SettingsDialog.cpp`

`Settings` 新增字段与 JSON 键（ PascalCase 沿用既有风格）：

| 字段 | 默认值 | JSON 键 | 校验 |
|---|---|---|---|
| `recordHotkey` | `L"Control\|Shift\|R"` | `RecordHotkey` | 复用 `ParseHotkey`；不得与 `Hotkey` 相同；`HotkeyService::Register` 失败时回滚 |
| `recordFps` | `30` | `RecordFps` | 仅允许 15 / 24 / 30 / 60；非法值 `WarnField` 后回退 30 |
| `recordBitrateMbps` | `0` | `RecordBitrateMbps` | 0 = 自动；范围 1..50，越界回退 0 |

- `Validate.cpp` 增 `ValidateRecordSettings(Settings&)`；`SettingsDialog.cpp` 增录制热键编辑控件（复用 `HotkeyEdit`）与帧率下拉。
- 旧配置文件缺少这三个键时保持原值不动，**向后兼容 v1.0.2 的 `settings.json`**；写回仍用既有 `settings.json.tmp + MoveFileExW` 原子替换。

### 3.6 `util/SaveDialog.h/.cpp`

为不动 `ImageFormat { Png, Jpeg }`（避免波及 `EncodeImage` 等既有分支），在 `ISaveDialog` 增虚方法：

```cpp
class ISaveDialog {
public:
    virtual ~ISaveDialog() = default;
    virtual bool Show(HWND owner, const std::wstring& defaultName,
                      std::wstring& path, ImageFormat& fmt) = 0;
    // 新增：录制用 MP4 另存为；默认实现返回 false（测试桩可覆盖）
    virtual bool ShowVideo(HWND owner, const std::wstring& defaultName,
                           std::wstring& path) { (void)owner; (void)defaultName; (void)path; return false; }
    virtual bool LastFailed() const { return false; }
};
```

`SaveDialogImpl` 抽出私有 `ShowCommon(...)` 复用 COM 样板：
- `FOS_STRICTFILETYPES | FOS_OVERWRITEPROMPT | FOS_NOCHANGEDIR | FOS_FORCEFILESYSTEM`；
- `SetClientGuid(kClientGuid)` + `ClearClientData()`；
- 视频过滤器 `{L"MP4 视频（H.264）", L"*.mp4"}`，`SetFileTypeIndex(1)`、`SetDefaultExtension(L"mp4")`；
- 默认目录：`FOLDERID_Videos`（`SHGetKnownFolderPath`），不存在时退回桌面；**不设记忆路径**；
- 返回路径后由调用方复用 `util::IsValidFileName` 做最后校验（不带路径的文件名部分）。

### 3.7 `app/App.h/.cpp`、`TrayIcon.h/.cpp`

| 文件 | 改动 |
|---|---|
| `TrayIcon.h` | 新增 `kCmdRecord` 菜单命令 ID；托盘 tip 由硬编码改为读取生成的 `version.h`（`SNAPLITE_VERSION` 字符串） |
| `TrayIcon.cpp` | `ShowMenu()` 在「立即截图」下插入「录制区域」；tip 为 `SnapLite v1.0.3` |
| `App.h` | 新增 `app::HotkeyService recordHotkeys_`（与既有 `hotkeys_` 两个实例）；`kRecordHotkeyId = 2`；`StartRecord()` |
| `App.cpp` | 启动时按 `settings.recordHotkey` 注册第二热键（失败回滚并提示）；`WM_HOTKEY` 按 `wp==1/2` 分发 `StartCapture()/StartRecord()`；`WM_COMMAND` 增 `kCmdRecord`；`StartRecord()` 复用 `CaptureSession::IsRunning()` 判断并调用 `RunRecord`；`Result::Recorded` → 气泡「已生成视频：路径」，`RecordFailed` → 气泡「录制失败：原因」；设置保存后重注册两个热键时检测互相冲突 |

---

## 4. 新增 `src/record/` 详细设计

### 4.1 `FrameGrabber`

```cpp
namespace snaplite::record {

// 纯函数：向下取偶（H.264 yuv420p 要求宽高为偶数），最小 2
int  AlignEvenDim(int v);
Rect AlignEvenRect(const Rect& sel);

class FrameGrabber {
public:
    FrameGrabber(const Rect& region, int fps);
    ~FrameGrabber();
    FrameGrabber(const FrameGrabber&) = delete;
    FrameGrabber& operator=(const FrameGrabber&) = delete;

    bool Grab(capture::Image& out);      // 抓取已对齐的 region；失败写 lastError_
    const std::wstring& LastError() const { return lastError_; }
    int Fps() const { return fps_; }
    Rect Region() const { return region_; }
private:
    Rect region_{};
    int fps_ = 30;
    HDC screen_ = nullptr, mem_ = nullptr;
    HBITMAP dib_ = nullptr;
    void* bits_ = nullptr;
    std::wstring lastError_;
};
} // namespace snaplite::record
```

实现细节：
- 构造时调用 `AlignEvenRect(region)` 得到 `region_`，并一次性创建 `CreateDIBSection`（`biHeight = -region_.h`）与兼容 DC，全程复用，避免每帧创建/销毁 GDI 对象；`region_.w/h < 2` 时构造失败（`Grab` 直接返回 `false`）。
- `Grab`：`BitBlt(mem_, 0,0, region_.w, region_.h, screen_, region_.x, region_.y, SRCCOPY|CAPTUREBLT)` → `memcpy` 到 `Image` → Alpha 补 `0xFF`；`screen_` 在构造时 `GetDC(nullptr)`、析构时 `ReleaseDC(nullptr, screen_)`。
- 帧节流由 `RecordController::GrabLoop` 用 `std::chrono::steady_clock` 完成，不用 `SetTimer`（避免 UI 消息队列拥塞）。
- DPI：全程物理像素，`BitBlt` 源 DC 与选区坐标同一坐标系；不做 DIP↔像素换算。

### 4.2 `VideoEncoder`（MF Sink Writer）

```cpp
struct EncoderConfig {
    int width = 0, height = 0;      // 已偶数对齐
    int fps = 30;
    int bitrateMbps = 0;            // 0 = 自动
    std::wstring outputPath;
};
struct EncoderError { HRESULT hr = S_OK; std::wstring message; };

class VideoEncoder {
public:
    VideoEncoder() = default;
    ~VideoEncoder();                // 若未 Finalize/Abort，先 Abort；保证 MFShutdown + CoUninitialize
    bool Open(const EncoderConfig& cfg, EncoderError& err);
    bool WriteFrame(const capture::Image& frame, uint64_t frameIndex, EncoderError& err);
    bool Finalize(EncoderError& err);
    void Abort();
private:
    IMFSinkWriter* writer_ = nullptr;
    DWORD streamIndex_ = 0;
    EncoderConfig cfg_{};
    bool com_ = false, mf_ = false, finalized_ = false;
    uint64_t written_ = 0;
};
```

`Open` 的顺序与错误检查（每步单独判 `HRESULT`，失败即填 `EncoderError` 并返回）：

1. `CoInitializeEx(nullptr, COINIT_MULTITHREADED)`；`MFStartup(MF_VERSION)`；
2. `MFCreateSinkWriterFromURL(outputPath.c_str(), nullptr, nullptr, &writer_)`；
3. 输入媒体类型 `MFCreateMediaType`：

| 属性 | 值 |
|---|---|
| `MF_MT_MAJOR_TYPE` | `MFMediaType_Video` |
| `MF_MT_SUBTYPE` | `MFVideoFormat_RGB32` |
| `MF_MT_FRAME_SIZE` | `(uint64_t(w) << 32) \| h` |
| `MF_MT_FRAME_RATE` | `(uint64_t(fps) << 32) \| 1` |
| `MF_MT_PIXEL_ASPECT_RATIO` | `(1ULL << 32) \| 1` |
| `MF_MT_INTERLACE_MODE` | `MFVideoInterlace_Progressive` |
| `MF_MT_DEFAULT_STRIDE` | `+(LONG)(w * 4)`（顶行在前，匹配 `Image.pixels`） |

4. **第 2 步修正**：原稿此步误写为 `writer_->AddStream(inputType, &streamIndex_)`。MF Sink Writer 的 `AddStream` 接收的是**输出**媒体类型，输入类型由 `SetInputMediaType` 绑定；正确顺序为「输入类型 → 输出类型 → `AddStream(outputType, &streamIndex_)` → `SetInputMediaType` → `BeginWriting`」，传错会导致无法生成 MP4。
5. 输出媒体类型：

| 属性 | 值 |
|---|---|
| `MF_MT_MAJOR_TYPE` | `MFMediaType_Video` |
| `MF_MT_SUBTYPE` | `MFVideoFormat_H264` |
| `MF_MT_FRAME_SIZE` / `MF_MT_FRAME_RATE` / `MF_MT_PIXEL_ASPECT_RATIO` / `MF_MT_INTERLACE_MODE` | 同输入 |
| `MF_MT_AVG_BITRATE` | `bitrateMbps > 0 ? bitrateMbps*1'000'000 : clamp(w*h*fps*0.15, 2'000'000, 12'000'000)` |

6. `MFCreateAttributes(&attrs, 1)` → `MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS = TRUE` → 传 `attrs` 给 `MFCreateSinkWriterFromURL`；若硬件 MFT 初始化失败，去除该属性用软件 MFT 重试一次并 `log::WarnW`。
   **第 2 步落地差异**：该 GUID 由 MSVC SDK 的 `mfuuid` 导出，MinGW-w64 交叉工具链不保证有声明；实现用 `#if !defined(__MINGW32__) && !defined(__MINGW64__)` 条件启用，交叉编译直接走 Sink Writer 默认（软件 MFT）路径。功能等价、体积不变，已记入 `PROJECT_STATE.md` 踩坑表。
7. `writer_->SetInputMediaType(streamIndex_, inputType, nullptr)`、`writer_->BeginWriting()`。

`WriteFrame`：
- 校验 `frame.w == cfg_.width && frame.h == cfg_.height`；
- `MFCreateMemoryBuffer(cfg_.width * cfg_.height * 4, &buf)` → `Lock(&data, nullptr, nullptr)` → `memcpy(data, frame.pixels.data(), size)` → `Unlock()` → `SetCurrentLength(size)`；
- `MFCreateSample(&sample)` → `AddBuffer(buf)` → `SetSampleTime(frameIndex * 10'000'000LL / fps)`、`SetSampleDuration(10'000'000LL / fps)`；
- `writer_->WriteSample(streamIndex_, sample)`；失败填 `hr` 与中文说明并释放 COM 指针。

`Finalize`：`writer_->Finalize()` → 检查目标文件存在且大小 > 0 → 释放 `writer_` → `MFShutdown()` → `CoUninitialize()`；失败不删文件（保留供排查）并返回可读错误。

`Abort`：不调 `Finalize`，直接释放 `writer_` 并逆序回收 COM/MF；调用方随后删除未完成文件。

**N/KN 版本检测**：`SetInputMediaType` / `BeginWriting` 返回 `MF_E_TOPO_CODEC_NOT_FOUND` 或 `MF_E_TRANSFORM_TYPE_NOT_SET` 时，转中文提示「当前 Windows 缺少 H.264 编码器，请安装媒体功能包（Media Feature Pack）」，记入 `doc/PROJECT_STATE.md` 踩坑表。

**画面方向核对点**：`MF_MT_DEFAULT_STRIDE` 为正表示顶行在前；Windows 端首帧验收若发现上下颠倒，改为负 stride 或写帧前逐行翻转，并把结论回填本节与 `PROJECT_STATE.md`。

### 4.3 `RecordController`

```cpp
enum class State { Idle, Recording, Paused, Stopping, Finished, Failed };

class RecordController {
public:
    RecordController() = default;
    ~RecordController();            // RequestStop() + join，确保无悬空线程
    bool Start(const Rect& region, int fps, int bitrateMbps,
               const std::wstring& path, std::wstring& err);
    void TogglePause();
    void RequestStop();             // 正常停止并 Finalize
    void Discard();                 // 放弃并删除目标文件
    void WaitUntilFinished();       // 供 CaptureSession::RunRecord 阻塞等待
    bool IsActive() const;          // Recording / Paused / Stopping
    State GetState() const;
    std::wstring ElapsedText() const;
    // 同步给控制条的只读统计
    uint64_t WrittenFrames() const;
    uint64_t DroppedFrames() const;
};
```

状态机：

| 当前 | 事件 | 下一状态 | 动作 |
|---|---|---|---|
| `Idle` | `Start` 成功 | `Recording` | 启动 `grabber_` 与 `encoder_` |
| `Idle` | `Start` 失败 | `Failed` | 填错误，清理资源 |
| `Recording` | `TogglePause` | `Paused` | grabber 停止入队，计时冻结 |
| `Paused` | `TogglePause` | `Recording` | 重置 `steady_clock` 基准，时间戳按 `written_` 续接 |
| `Recording`/`Paused` | `RequestStop` | `Stopping` | grabber 退出 → 队列排空 → `Finalize` |
| `Recording`/`Paused` | `Discard` | `Stopping`(放弃标记) | `Abort` → 删除文件 |
| `Stopping` | 完成 | `Finished` 或 `Failed` | 通知主线程弹气泡/结果 |

队列与同步：
- `std::deque<capture::Image> queue_`，容量 `kQueueCapacity = 3`；满时 `pop_front()` 丢最旧帧并 `++dropped_`，日志每累计 10 帧记一次，避免刷屏；
- `std::mutex mu_`、`std::condition_variable_any cv_`、`std::stop_source stopSource_`；`grabber_` 与 `encoder_` 使用 `std::stop_token` 启动，配合 `stop_callback` 唤醒 `cv_.wait`；
- 暂停用 `state_ == Paused` + `cv_.notify_all()`，grabber 跳过该轮抓取并 `std::this_thread::sleep_for(10ms)`，不占 CPU；
- 时间戳单调递增按 `written_` 帧序号计算（暂停绝不按墙钟跳号），保证暂停段不计入视频时长。

关闭顺序（严格）：`RequestStop` → `grabber` 停止入队并退出 → 队列排空 → `encoder` 执行 `Finalize` 或 `Abort` → 置终态 → `cv_.notify_all()` 唤醒 `WaitUntilFinished()`。

**第 2 步落地形式**：不在主线程 `join`（会卡住控制条与 `Finalize` 期间的真实进度条），改为 `RequestStop` 置 `stopping_` / `Stopping`，`grabber` 退出后置 `grabberDone_`，`encoder` 在 `grabberDone_ && queue_` 空时自行收尾并置终态；`stop_token` 与 `stopSource_.request_stop()` 仅用于紧急停止与析构兜底。语义顺序与「主线程不得同步等待编码」均保持不变。

### 4.4 `RecordControlBar`

```cpp
class RecordControlBar {
public:
    RecordControlBar() = default;
    ~RecordControlBar();
    bool Create(HINSTANCE inst, HWND owner, const Rect& selection, unsigned dpi,
                std::function<void()> onPause, std::function<void()> onStop,
                std::function<void()> onDiscard);
    void Destroy();
    void UpdateElapsed(const std::wstring& text);
    void SetPaused(bool paused);
    void SetProgress(int percent);      // Finalize 期间真实进度条
    bool IsWindow() const { return hwnd_ != nullptr; }
};
```

- 窗口类 `SnapLiteRecordBar`，样式 `WS_POPUP`，扩展样式 `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE`；
- 反自录：`SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE)`（`_WIN32_WINNT >= 0x0A00` 条件编译）；失败时 `log::WarnW` 并把控制条定位到选区外，按钮区显示「控制条不入画不可用，请勿移入选区」；
- DPI：复用 `ui::ScaleMetrics(dpi)` 缩放按钮与间距；定位复用 `ui::PlaceToolbar` 规则（选区下方外侧、水平钳制在显示器工作区），支持按住拖动；
- 控件顺序（左→右）：红点/黄色暂停点 → `HH:MM:SS` 计时 → 暂停/继续 → 停止并生成 → 放弃 → `by Mr lin · SnapLite v1.0.3`；无多余列；
- 消息：`WM_COMMAND` 回调三个 `std::function`，进度条用 `SetProgress` 由主线程按 `Finalize` 阶段推进；录制中只保留「退出」等必要系统入口，禁止再次触发截图/录制。

**第 3 步落地差异**：`Finalize` 期间没有可测的真实百分比，用 `PBS_MARQUEE` 不确定态（`SetProgress(-1)`）+「正在生成视频」提示，不伪造数字；定位先在截图局部坐标系用 `PlaceToolbar` 计算，再加 `SM_X/YVIRTUALSCREEN` 换算成屏幕绝对坐标，避免多显示器负坐标错位。

---

## 5. 端到端时序与错误路径

```
[热键 Ctrl+Shift+R / 托盘「录制区域」]
        │
        ▼
App::StartRecord() ── IsRunning()? ── 是 → 忽略，提示「正在录制/截图」
        │ 否
        ▼
CaptureSession::RunRecord()
  ├─ GdiScreenSource::Capture(冻结底图) ── 失败 → Result::RecordFailed
  ├─ OverlayWindow(recordMode=true) 框选
  │    ├─ ESC → Result::Cancelled
  │    └─ Enter/双击/开始录制 → EndReason::Record，选区 = 整屏位图局部坐标（物理像素）
  ├─ 局部坐标 + vs.bounds.x/y → 屏幕 DC 绝对坐标，再 AlignEvenRect（第 3 步接入点）
  ├─ overlay 析构（遮罩销毁，关键）
  ├─ ISaveDialog::ShowVideo → 取消 → Result::Cancelled
  └─ RecordController::Start(AlignEvenRect(sel), fps, bitrate, path)
       ├─ VideoEncoder::Open 失败 → 删除空文件 → Result::RecordFailed(中文原因)
       ├─ 悬浮控制条 Create（WDA_EXCLUDEFROMCAPTURE）
       ├─ grabber / encoder 双线程运行
       ├─ 暂停/继续（时间戳按 written_ 连续）
       ├─ 停止 → Finalize → 文件大小 > 0 → Result::Recorded(savedPath)
       └─ 放弃 → Abort + DeleteFileW → Result::Cancelled
        │
        ▼
App 托盘气泡：成功「已生成视频：路径」／失败「录制失败：原因」
```

错误路径统一原则（约定 §六.2）：
1. 先查根因：所有 `HRESULT` 与 `GetLastError()` 均写 `log::ErrorW`，附步骤名；
2. 不静默失败：向用户弹中文提示，说明现象与可操作建议；
3. 记录到 `doc/PROJECT_STATE.md` 的「现象—根因—修复—教训」表；
4. 中间产物清理：取消与放弃必删目标文件；编码失败保留现场文件与日志供排查；收尾删除构建目录临时脚本。

---

## 6. 版本号与构建脚本同步

| 位置 | 当前 v1.0.2 | v1.0.3 改动 |
|---|---|---|
| `CMakeLists.txt` | `project(SnapLite VERSION 1.0.2 ...)` | 改为 `1.0.3`（唯一来源，`version.h` 与 `OUTPUT_NAME` 自动继承） |
| `src/app/TrayIcon.cpp` | 硬编码 `L"SnapLite v1.0.2"` | 改为由 `generated/version.h` 拼接，杜绝漏改 |
| `README.md` | 徽章、产物名、命令中的 v1.0.2 | 全部升 v1.0.3，新增录制功能与结构树 `src/record/` |
| `CHANGELOG.md` | 最新行 v1.0.2 | 新增 `v1.0.3` 日期与新增/优化/修复/调整分项 |
| `scripts/build.sh` | 末尾回显 `SnapLite_v1.0.2.exe` | 升 `v1.0.3`（或从 CMake 解析，避免再次漂移） |
| `scripts/package.sh` | `EXE_NAME` / `ZIP_NAME` 硬编码 v1.0.2 | 升 `v1.0.3`，同上 |
| `scripts/test.sh` | `EXE` 硬编码 v1.0.2 | 升 `v1.0.3` |
| `vcpkg.json` | `1.0.0` | **不改动**（改会使全部 vcpkg 依赖 ABI 失效并触发全量重编，见 CMakeLists 第 3 行注释） |

三处一致核对：CMakeLists `1.0.3` ↔ 界面（`version.h` 派生 + `by Mr lin`）↔ 文档/产物名。升版本后重新打包落到实际交付物。

---

## 7. 构建、测试与验收（路径 C 约束）

### 7.1 构建与测试命令

> 以下为 Windows 端 / 原项目既有交叉编译链的命令留档；**本机 macOS 不执行**。

```bash
# WSL MinGW-w64 交叉编译 Release（中间产物在 ~/build/quickocr，不落项目目录）
bash scripts/build.sh
bash scripts/package.sh      # 输出 dist/SnapLite_v1.0.3.exe 与 _portable.zip
bash scripts/test.sh         # doctest + --selftest
# TRAE 独立测试工程
cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae
```

CMake 变更：
- `SNAPLITE_CORE_SOURCES` 追加 `src/record/FrameGrabber.cpp`、`src/record/RecordController.cpp`；
- `SNAPLITE_CAPTURE_SOURCES` 追加 `src/record/RecordControlBar.cpp`；
- 主程序与 `SnapLite_tests` 均追加 `src/record/VideoEncoder.cpp`，链接库追加 `mfplat mfreadwrite mfuuid`。

### 7.2 新增纯逻辑单元测试

位于 `test/test_record.cpp`（CodeBuddy）与 `test_trae/test_trae_record.cpp`（TRAE 独立复核）：

| 用例组 | 覆盖 |
|---|---|
| `AlignEvenDim` / `AlignEvenRect` | 奇数宽高向下取偶、1→2 下限、负坐标矩形、极大值不溢出 |
| `ToVirtualScreenLocal` | `vs.bounds.x/y` 为负时的局部坐标换算 |
| 帧时间戳 | 15/24/30/60 FPS 下 `index*10'000'000/fps` 精确、无累积误差、暂停后 `written_` 连续 |
| 有界队列 | 容量 3、满时丢最旧、FIFO 顺序、`dropped_` 计数 |
| 状态机 | Idle→Recording→Paused→Recording→Stopping→Finished；Discard 路径不留文件 |
| 设置与热键 | `RecordHotkey` 序列化/解析、与截图热键冲突拒绝、旧 v1.0.2 `settings.json` 加载后三新字段为默认值 |
| 文件名校验 | `SnapLite_yyyyMMdd_HHmmss.mp4` 格式、`IsValidFileName` 非法字符与保留名拦截 |

### 7.3 Windows 端人工验收清单（由用户执行）

1. 编译通过，产物单文件、无新增运行库；`SnapLite_v1.0.3.exe` 属性版本号为 `1.0.3`。
2. `Ctrl+Shift+R` 或托盘「录制区域」→ 框选 → `Enter` → 另存为 → 控制条 → 停止，生成可播放 H.264/MP4。
3. 首帧画面方向：无上下颠倒/左右镜像；若颠倒按 §4.2 调整 `MF_MT_DEFAULT_STRIDE` 并回填文档。
4. 遮罩、控制条、保存对话框均不出现在视频画面中。
5. 多显示器负坐标选区与 125%/150% DPI 下区域、尺寸与画面一致。
6. 暂停/继续后视频时长不含暂停段，帧数连续。
7. 放弃后目标文件被删除；另存为取消不启动录制；不记忆上次保存目录。
8. Windows N/KN 缺 H.264 MFT 时弹出明确中文提示，不静默、不产出坏文件。
9. 录制中再次触发截图/录制被忽略；结束后截图恢复；托盘气泡文案正确。
10. 1080p 30/60 FPS 下无持续增长内存，队列丢帧计数可在日志查看；20 轮连续录制内存无明显爬升。

---

## 8. 文件改动总表与实施顺序

| 类别 | 文件 | 说明 |
|---|---|---|
| 新增 | `src/record/FrameGrabber.h/.cpp` | 选区抓帧、DIB 复用、偶数对齐 |
| 新增 | `src/record/VideoEncoder.h/.cpp` | MF Sink Writer、COM RAII |
| 新增 | `src/record/RecordController.h/.cpp` | 队列、状态机、双线程 |
| 新增 | `src/record/RecordControlBar.h/.cpp` | 悬浮控制条、防自录 |
| 新增 | `test/test_record.cpp`、`test_trae/test_trae_record.cpp` | 纯逻辑单测 |
| 修改 | `src/capture/ScreenShot.h/.cpp` | `CaptureRect`、`ToVirtualScreenLocal` |
| 修改 | `src/capture/OverlayWindow.h/.cpp` | `recordMode`、`EndReason::Record` |
| 修改 | `src/capture/CaptureSession.h/.cpp` | `Result::Recorded/RecordFailed`、`RunRecord` |
| 修改 | `src/settings/Settings.h/.cpp`、`Validate.cpp`、`SettingsDialog.cpp` | 录制热键/帧率/码率 |
| 修改 | `src/util/SaveDialog.h/.cpp` | `ShowVideo` + `ShowCommon` 重构 |
| 修改 | `src/app/App.h/.cpp`、`TrayIcon.h/.cpp` | 第二热键、托盘项、`version.h` tip |
| 修改 | `CMakeLists.txt` | 版本 `1.0.3`、新源码、MF 系统库 |
| 修改 | `scripts/build.sh`、`package.sh`、`test.sh` | 产物名升 `1.0.3` |
| 修改 | `README.md`、`CHANGELOG.md`、`doc/TEST.md`、`doc/PROJECT_STATE.md`、`doc/DESIGN.md`、`doc/PROJECT.md` | 文档随代码同步提交 |
| 新增 | `doc/DEPLOY.md` | 第 4 步落地：公司 Windows 端环境搭建、构建 / 测试 / 打包命令、12 项验收入口、发布规则与常见问题；不在 `.gitignore` 排除名单，随 push 分发 |

实施顺序（四阶段全部确认后才开始编码，每轮一个提交）：
1. `CMakeLists.txt` + `Settings`/`Validate`/`SaveDialog` 基础能力与单测；
2. `FrameGrabber` + `VideoEncoder` + `RecordController` 核心链路与单测；
3. `OverlayWindow` + `CaptureSession` + `RecordControlBar` + `App`/`TrayIcon` 接入；
4. 版本升 `1.0.3`、脚本与全套文档同步、打包与 Windows 端验收清单交付。

---

## 9. 已知限制与后续扩展

| 项 | 说明 | 后续路径 |
|---|---|---|
| 无音频 | v1.0.3 只录画面 | 新增 WASAPI 环回/麦克风采集 + AAC 混流与统一时钟 |
| DirectX 全屏/受保护内容可能黑屏 | `BitBlt(SRCCOPY\|CAPTUREBLT)` 的固有边界 | 升级 Windows Graphics Capture（WGC），保留 GDI 回退 |
| Windows N/KN 缺 H.264 MFT | 系统精简版无媒体功能包 | 仅检测提示，不自动安装；可选软件编码回退 |
| 控制条防自录依赖 Win10 2004+ | 旧版 `WDA_EXCLUDEFROMCAPTURE` 不可用 | 降级为移出选区 + 明确提示 |
| 鼠标高亮/点击动画未做 | 避免本期范围膨胀 | 在 `FrameGrabber` 产出帧前叠加可选绘制层 |

---

> 本文件为四阶段流程第 ④ 阶段产物。四阶段全部经用户确认后，方可按第 8 节顺序进入编码实现。
