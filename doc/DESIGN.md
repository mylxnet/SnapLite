# SnapLite 区域录屏功能设计方案（DESIGN.md）

> 阶段：四阶段流程之 ② 设计文档（待用户确认，确认后方可进入 ③ 界面 demo）
> 目标项目：`https://github.com/mylxnet/SnapLite`（基线 tag `v1.0.2`，C++20 + Win32/Direct2D）
> 新增功能：划定区域内录制屏幕并生成视频文件
> 编码后端：**方案 A — Media Foundation Sink Writer（H.264 / MP4）**，已由用户确认
> 交付路径：**路径 C** — 仅产出源码、构建脚本与配套文档；本机 macOS 不构建、不运行、不测试，由用户在 Windows 端编译与验收
> 当前版本：**v1.0.8**（v1.0.3 完成基础区域录制；v1.0.4 增量设计见 §11；v1.0.5 选区实时预览修复见 §12；v1.0.6 实时预览比例修正见 §13；v1.0.7 录制入口与设置交互重构及审查修复见 §14 / §15；v1.0.8 浮层焦点崩溃与文字截断修复见 §16，均已落地）
> 署名：by Mr lin

---

## 1. 需求边界与明确不做项

### 1.1 本轮要做的

1. 用户触发「区域录制」后，沿用现有全屏遮罩与选区交互划定录制区域。
2. 选区确定后销毁遮罩，按目标帧率只抓取该矩形区域的屏幕画面。
3. 用 Windows 自带的 Media Foundation Sink Writer 编码为 **H.264 / MP4** 文件。
4. 录制时保留选区红框并显示左上角录制控制条：计时、暂停/继续、停止并生成视频、放弃（最终落地按用户反馈调整，见 §4.4）。
5. 停止后生成视频文件，通过托盘气泡提示结果；失败必须给出明确原因，不静默。
6. 保持项目既有硬约束：**零新增第三方依赖、只链系统 DLL、单文件可商用（MIT）**。

### 1.2 本轮明确不做的（写入已知限制，避免范围膨胀）

- ~~不录系统音频 / 麦克风~~：v1.0.4 已纳入并落地（WASAPI 回环 / 麦克风 / 两者混合 + AAC 单 MP4 音画同步，见 §11）；其余不做项保持不变。
- **不做鼠标轨迹高亮 / 点击动画**：可选增强项，本轮不引入 GDI 叠加绘制到帧缓冲的复杂度。
- **不引入 FFmpeg / WGC（Windows Graphics Capture）**：FFmpeg 与「小而轻、零第三方依赖」冲突；WGC 作为后续解决 DirectX 全屏黑屏的升级路径，本轮不实现。
- **不做 Windows N / KN 版的媒体功能包自动安装**：只做能力检测与清晰提示。
- **不改动本机 macOS 环境**：按路径 C，所有 Windows 构建与验收在用户 Windows 环境完成。

---

## 2. 原项目可复用资产分析

| 现有模块 | 关键实现 | 复用方式 |
|---|---|---|
| `capture/Selection.h`、`SelectionModel` | Idle→Drag→Adjust/Resize/Move，坐标为**虚拟屏物理像素**（`bounds.x/y` 可为负） | 直接复用框选、8 手柄、缩放与拖动；录制区域沿用同一坐标系 |
| `capture/OverlayWindow.h/.cpp` | 全屏置顶 D2D 遮罩、模态循环、`EndReason` 枚举 | 录制入口复用遮罩做选区；新增 `EndReason::Record`；选区确认后**销毁遮罩**再开录，防止遮罩被录进去 |
| `capture/ScreenShot.h/.cpp` | `GdiScreenSource::Capture`：`BitBlt(SRCCOPY\|CAPTUREBLT)` 抓整虚拟屏 → BGRA `Image` | 新增 `CaptureRect(const Rect& virtualRect, Image&, VirtualScreen&)`，只 BitBlt 选区矩形，降低高帧率开销 |
| `capture/Image.h` | 32 位 BGRA，stride = `w*4`，自上而下 | 与 MF `MFVideoFormat_RGB32` 输入内存布局直接兼容，无需像素格式转换 |
| `capture/CaptureSession.h/.cpp` | `g_running` 原子串行锁，`Outcome{Result, selection, savedPath, error, notice}` | 录制会话复用同一把锁（防止截图/录制并发），`Result` 增加 `Recorded` / `RecordFailed` |
| `ui/Toolbar.h/.cpp`、`ToolbarView.cpp` | `ToolId` 枚举、`DefaultToolbar()` 15 项、图标表、`TriggerTool()` switch | 最终落地：`DefaultToolbar()` 末尾新增第 16 项 `Record`（tooltip「录制区域」），`ToolbarView` 已有相机图标；`TriggerTool()` 原有 `Record` 分支已支持 |
| `ui/OverlayLayout.cpp`、`ui/D2D.cpp` | 工具栏定位与 DPI 缩放、D2D 绘制 | 悬浮录制控制条复用同一套 DPI/布局思路，但独立成分层窗口 |
| `ocr/RecognizeJob.h/.cpp` | `std::jthread` + `std::stop_token` + `PostMessage` 回投 + token 丢弃过期结果，`Shutdown()` 先取消再 join | 录制抓帧/编码线程的生命周期、取消语义照搬这一模式 |
| `settings/Settings.h/.cpp` | 原子写 `%AppData%\SnapLite\settings.json`，`HotkeyEdit` 校验 | 新增录制热键与帧率字段；保持旧配置向后兼容 |
| `util/SaveDialog.h/.cpp` | `IFileSaveDialog`，每次 `SetFolder` 不记忆上次目录 | 扩展视频类型 `.mp4`，默认目录改为系统「视频」文件夹 |
| `app/App.cpp`、`TrayIcon.cpp` | `kHotkeyId=1`、`WM_COMMAND` 分发、托盘菜单与气泡 | 新增第二热键 ID、托盘菜单项「录制区域」、`Result::Recorded` 气泡分支 |
| `CMakeLists.txt` | 唯一版本号来源 `project(SnapLite VERSION 1.0.2)`；MinGW-w64 交叉编译 | 新增 `mfplat mfreadwrite mfuuid` 系统库；版本号升 `1.0.3`；`vcpkg.json` 不动 |

---

## 3. 总体交互设计

### 3.1 入口方式（本设计采用推荐项，已在文末列出待确认点）

**推荐项：独立热键 + 托盘菜单进入录制，原截图工具栏布局保持不变。**

理由：录制的触发必然发生在「框选之前」，放进截图工具栏会让用户先完成一次框选再二次触发，流程绕且改变既有 15 项按钮的肌肉记忆；独立入口与现有 `Ctrl+Shift+O` 并列，职责清晰，也便于 ③ 阶段单独呈现界面 demo。

| 选项 | 入口形态 | 优点 | 缺点 / 代价 |
|---|---|---|---|
| **1（推荐）** | 新增可配置热键 `Control\|Shift\|R` + 托盘菜单「录制区域」，录制态下同一热键兼作停止 | 不打扰截图主流程；工具栏零改动；热键可复用 `HotkeyEdit` 与 `HotkeyService` | 多一个需记忆的热键（托盘菜单兜底） |
| 2 | 截图工具栏新增「录制」按钮，点选后结束遮罩开录 | 入口集中在一条工具栏 | 改 `ToolId`/`DefaultToolbar`/图标表/`TriggerTool` 四处；用户须先框选再点录制，与「先决定录屏」的心智顺序相反 |
| 3 | 仅托盘菜单，不加热键 | 实现最简单 | 每次都要右键托盘，不符合截图工具高频操作习惯 |

选区阶段：遮罩与现有截图完全一致，但顶部提示改为「拖动划定录制区域，Enter/双击开始录制，ESC 取消」，工具栏精简为「开始录制 / 取消」（避免录制态出现标注、OCR 等无关按钮）。

**最终落地调整（用户确认）**：v1.0.4 曾在截图工具栏最右侧新增相机图标「录制」（16 项）并先弹模态「录制设置」；v1.0.7 起按 §14 恢复截图工具栏 15 项、录制只保留热键 `Ctrl+Shift+R` 与托盘「录制区域」两个入口，设置改为待录制阶段的非模态浮层（齿轮触发），画笔 / 图形在录制模式下不生效，实时预览见 §12 / §13。

### 3.2 完整时序（v1.0.5 现行）

```
触发录制（热键 Ctrl+Shift+R / 托盘「录制区域」）
  │
  ├─ 先弹「录制设置」对话框（保存位置 + 浏览 / 文件名 / 只读格式 / 画质档位下拉 / 声音开关 / 声音来源下拉）
  │   · 默认：系统「视频」、SnapLite_yyyyMMdd_HHmmss.mp4、最小文件、声音关闭、来源默认系统声音（禁用）
  │   · 内联校验：合法 Windows 绝对路径、文件名非法字符 / 保留名 / 缺少 .mp4 拦截
  │   · 取消 → 直接退出；确定 → 得到 RecordOptions（目录、文件名、画质档位、声音来源）
  ▼
CaptureSession::RunRecord(inst, source, options)
  ├─ 1. GdiScreenSource::Capture 整虚拟屏 → 冻结底图
  ├─ 2. OverlayWindow 录制模式框选（SelectionModel，坐标 = 虚拟屏物理像素）
  │     · v1.0.5：遮罩开启选区实时预览（WDA_EXCLUDEFROMCAPTURE 排除捕获 + 30 FPS BitBlt 选区覆盖绘制）
  ├─ 3. 松开鼠标形成选区 → 立即进入「待录制」（无需另存为，设置已在前面确认）
  │     · 可拖动选区 / 8 手柄缩放；选区内部实时透出桌面；左上角「待录制｜开始录制｜取消」跟随
  │     · 点「开始录制」→ EndReason::Record；点「取消」/ ESC → Cancelled（不产生文件）
  └─ 4. overlay 析构，遮罩窗口销毁（关键：绝不让遮罩入画）
  ▼
CaptureSession::StartRecording(inst, vs, localSel, monitors, control, options)
  ▼
RecordController::Start(region, options)
  ├─ 显示选区边框 + 左上角录制控制条（WDA_EXCLUDEFROMCAPTURE，不入画）
  ├─ 编码线程：MF Sink Writer（H.264 + 可选 AAC）→ 单 MP4
  ├─ 抓帧线程：steady_clock 按画质档位 FPS 节流 → FrameGrabber → 3 帧有界队列
  └─ 音频线程（声音开启时）：WASAPI 回环 / 麦克风 / 两者混合 → 48 kHz 双声道 16-bit PCM
        · 按活动时间轴（暂停段剔除）补齐采样 → 约 4 秒音频队列 → AAC 块
  ├─ 暂停/继续：画面与声音同时暂停（音频丢弃设备旧数据），时间戳按累计帧 / 采样序号连续递增
  ├─ 停止：抓帧 / 采音线程退出 → 双队列排空 → Finalize() → 校验文件非空 → 托盘气泡
  └─ 放弃：直接停止线程并删除未完成文件 → 无提示或提示「已放弃录制」

截图工具栏最右「录制」入口（普通截图选区后）
  ├─ 弹「录制设置」，对话框以遮罩为 owner 自动避开选区（ui::DialogAvoidSelection）
  ├─ 选区含绘制图形：对话框显示警告；取消 → 回到原截图选区与标注；确定 → 待录制（忽略绘制图形）
  └─ 点「开始录制」→ 遮罩销毁 → StartRecording → 结果同主线
```

---

## 4. 分层与接口设计

新增独立目录 `src/record/`，不侵入现有核心逻辑：

### 4.1 `src/record/FrameGrabber.h/.cpp`

职责：按目标帧率抓取选区矩形，产出 BGRA `Image`。

```cpp
namespace snaplite::record {

struct RecordRect { int x, y, w, h; };   // 虚拟屏物理像素，x/y 可为负

// 把选区规整为 H.264 可用的偶数宽高（向下取偶，最小 2x2）
// 纯函数，供单元测试直接覆盖
Rect AlignEven(const Rect& sel);

class FrameGrabber {
public:
    FrameGrabber(RecordRect region, int fps);
    // 复用单个 DIB section + memory DC；线程内创建、析构时释放
    // 返回 false 表示 BitBlt 失败（如安全桌面、被锁定会话）
    bool Grab(capture::Image& out);
    int  Fps() const { return fps_; }
private:
    RecordRect region_{};
    int fps_ = 30;
    HDC mem_ = nullptr;
    HBITMAP dib_ = nullptr;
    void* bits_ = nullptr;
};

} // namespace snaplite::record
```

要点：
- `Rect` 与 `capture::Rect` 均为虚拟屏物理像素；`BitBlt` 时源坐标为 `region.x/y`，无需相对虚拟屏偏移换算（GDI 屏幕 DC 原点是主屏左上角，负坐标天然支持）。
- 若采用 `GdiScreenSource::Capture` 的全屏位图裁剪路径，需要用 `local = {region.x - vs.bounds.x, ...}` 换算；本设计优先直接抓选区矩形，换算逻辑仍以纯函数 `ToVirtualScreenLocal()` 提供并纳入单测，供两种路径共用。
- 宽高向下取偶：`w &= ~1; h &= ~1;`，若任一 < 2 则校验阶段拒绝（提示「录制区域过小」），不静默修正。
- 帧间隔由 `steady_clock` 计算；单帧抓取超时则跳过该帧并在日志中计数，不做补偿连拍。

### 4.2 `src/record/VideoEncoder.h/.cpp`

职责：封装 MF Sink Writer COM 生命周期，把 BGRA32 帧写成 H.264/MP4。

```cpp
namespace snaplite::record {

struct EncoderConfig {
    int width = 0, height = 0;    // 已偶数对齐
    int fps = 30;
    int bitrateMbps = 0;          // 0 = 自动估算
    std::wstring outputPath;
};
struct EncoderError { HRESULT hr = S_OK; std::wstring message; };

class VideoEncoder {
public:
    VideoEncoder() = default;
    ~VideoEncoder();              // 保证释放 COM 与 MFShutdown，异常路径不泄漏
    VideoEncoder(const VideoEncoder&) = delete;
    VideoEncoder& operator=(const VideoEncoder&) = delete;

    // 仅在 encoder 线程调用：CoInitializeEx(COINIT_MULTITHREADED) + MFStartup
    bool Open(const EncoderConfig& cfg, EncoderError& err);
    // 写入一帧；timestampIndex 为已写入帧序号（暂停不跳号）
    bool WriteFrame(const capture::Image& frame, uint64_t timestampIndex, EncoderError& err);
    // 必须调用；失败时返回 false 且 err 给出可读原因，不静默
    bool Finalize(EncoderError& err);
    void Abort();                 // 放弃：不 Finalize，直接释放 writer
private:
    IMFSinkWriter* writer_ = nullptr;
    DWORD streamIndex_ = 0;
    EncoderConfig cfg_{};
    bool comInitialized_ = false;
    bool mfStarted_ = false;
    uint64_t writtenFrames_ = 0;
};

} // namespace snaplite::record
```

MF 管线配置（关键参数，按 Windows 端实测微调）：

| 环节 | 设置 |
|---|---|
| 初始化 | `CoInitializeEx(nullptr, COINIT_MULTITHREADED)`（每线程各自初始化）+ `MFStartup(MF_VERSION)` |
| 创建 | `MFCreateSinkWriterFromURL(outputPath, nullptr, nullptr, &writer)` |
| 输入类型 | `MFMediaType_Video` / `MFVideoFormat_RGB32`；`MF_MT_FRAME_SIZE = (w<<32)\|h`；`MF_MT_FRAME_RATE = (fps<<32)\|1`；`MF_MT_PIXEL_ASPECT_RATIO = (1<<32)\|1`；`MF_MT_INTERLACE_MODE = MFVideoInterlace_Progressive`；`MF_MT_DEFAULT_STRIDE = +(LONG)(w*4)`（顶行在前，与 `Image.pixels` 一致） |
| 输出类型 | `MFMediaType_Video` / `MFVideoFormat_H264`；同上帧尺寸/帧率/逐行/SAR；`MF_MT_AVG_BITRATE` = 自动估算 `clamp(w*h*fps*0.15, 2 Mbps, 12 Mbps)` 或用户指定值 |
| 可选加速 | `MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS = TRUE`；若硬件 MFT 初始化失败，回退软件 MFT 重试一次并记日志 |
| 写帧 | `MFCreateMemoryBuffer(w*h*4)` → `Lock` + `memcpy` + `Unlock` + `SetCurrentLength` → `AddBuffer` → `SetSampleTime(ts)` / `SetSampleDuration(dur)`，`ts = timestampIndex * 10'000'000 / fps`（100ns 单位） |
| 收尾 | `writer->Finalize()` → `Release()` → `MFShutdown()` → `CoUninitialize()`；`Finalize` 返回失败时保留文件并给出 HRESULT 与中文说明 |

**画面方向风险提示**：`MF_MT_DEFAULT_STRIDE` 的正负号决定顶行在前还是底行在前，MinGW 与 MSVC、不同 MFT 实现可能存在差异。Windows 端首帧验收必须核对画面是否上下颠倒；若颠倒，将 stride 改为负值或按行翻转后写样本。此项列入 §7 验收清单。

### 4.3 `src/record/RecordController.h/.cpp`

职责：帧队列、暂停/停止状态机、双线程生命周期、控制条消息回投（仿 `RecognizeJob`）。

```cpp
namespace snaplite::record {

enum class State { Idle, Recording, Paused, Stopping, Finished, Failed };

class RecordController {
public:
    RecordController() = default;
    ~RecordController();          // 先 RequestStop 再 join，确保无悬空线程
    RecordController(const RecordController&) = delete;
    RecordController& operator=(const RecordController&) = delete;

    // 启动录制；fatal 错误立即返回 false 并填 err
    bool Start(HINSTANCE inst, const Rect& region, int fps, const std::wstring& path,
               std::wstring& err);
    void TogglePause();
    void RequestStop();           // 正常停止并生成视频
    void Discard();               // 放弃并删除未完成文件
    bool IsActive() const;        // Recording / Paused / Stopping 均为 true
    State GetState() const;
    // 供控制条显示：已录制时长（不含暂停时间）
    std::wstring ElapsedText() const;

private:
    void GrabLoop(std::stop_token st);
    void EncodeLoop(std::stop_token st);
    void PostTick();              // PostMessage 给控制条刷新计时
    void Cleanup(bool keepFile);
    // ...
};

} // namespace snaplite::record
```

- **有界队列**：`std::deque<capture::Image>`，容量 3 帧；满时丢最旧帧并累计 `droppedFrames_`（写进日志），保证实时性且内存上限可控（1080p ≈ 25 MB）。
- **同步**：`std::mutex` + `std::condition_variable_any`，配合 `std::stop_token` 的 `stop_callback` 唤醒阻塞等待；`std::jthread` 按 `RecognizeJob` 的模式管理。
- **暂停语义**：暂停置状态位，grabber 停止入队；encoder 不产生空帧；时间戳按 `writtenFrames_` 递增，恢复后画面连续、时长不含暂停段。
- **停止语义**：`RequestStop()` → grabber 退出 → 队列标记结束 → encoder 把残余帧写完 → `Finalize()` → 若文件为空/失败则删除或保留错误提示（约定：失败不静默，记录现象-根因-修复-教训）。
- **放弃语义**：`Discard()` → 请求停止 → encoder `Abort()`（不 Finalize）→ `DeleteFileW` 删临时产物 → 通知控制条关闭。

### 4.4 `src/record/RecordControlBar.h/.cpp`

职责：选区边框窗口 + 左上角录制控制条窗口（两个独立 topmost 窗口，均与遮罩解耦且在遮罩销毁后创建）；另提供仅左上角控制条的「待录制」模式（`CreateReady` / `MoveTo`），在遮罩仍存在时显示于选区左上角，随选区移动/缩放实时跟随。

**最终落地调整（用户确认，替代原右下角黑色悬浮控制条）**：
- 边框窗口：覆盖选区矩形，`WS_POPUP` + `WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE`；用 `LWA_COLORKEY` 洋红色键使内部完全透明，只绘制白色外框 + 红色内框；选区外不压暗，选区内透出实时桌面，鼠标可穿透。
- 控制条窗口：覆盖在选区左上角（上方外侧优先，贴顶时放选区内侧左上，水平钳制在虚拟屏工作区），`WS_POPUP` + `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`，圆角区域，自绘：红点脉冲 +「正在录制 / 已暂停 / 正在生成视频」+ `HH:MM:SS` 计时 +「暂停 / 继续」、「停止并生成」、「放弃」；暂停时整体变琥珀色，收尾阶段隐藏按钮并在底部显示动画进度条。
- **防自录**：固定使用 `WDA_EXCLUDEFROMCAPTURE = 0x00000011`，动态从 `user32.dll` 取 `SetWindowDisplayAffinity`（规避 MinGW 默认 `_WIN32_WINNT` 下宏/声明缺失导致整段被编译跳过），在 `ShowWindow` 之后无条件调用；失败时 `log::WarnW` 记录边框/控制条各自 `GetLastError()` 错误码，成功日志为「防自录：生效」。待录制控制条同样调用该 API，避免自身出现在后续录制或屏幕捕获中。
- **待录制模式**：`CreateReady()` 只创建左上角控制条窗口，布局为 红点 +「待录制」+ 分隔线 +「录制」+「取消」；`MoveTo()` 随选区变化更新位置（DPI 变化时重建字体与圆角区域）；点「录制」/「取消」回调遮罩 `Finish(EndReason::Record / Cancelled)`。
- 交互：尺寸与间距按选区所在显示器 DPI 缩放；不占用焦点，不拦截选区内部点击；录制期间禁用再次触发截图 / 录制（`g_running` 串行锁）。
- 署名：应用主界面、托盘、设置/帮助/关于保留 `by Mr lin` 与版本号；控制条为紧凑录制状态条，展示状态、计时与操作按钮。

---

## 5. 配置、保存与版本号

| 项目 | 设计 |
|---|---|
| 录制热键 | `settings::Settings` 新增 `recordHotkey = L"Control|Shift|R"`；复用 `HotkeyEdit` 校验，设置对话框内检测与截图热键重复；注册失败时回滚旧值并提示 |
| 帧率 | `recordFps = 30`，设置对话框提供 15 / 24 / 30 / 60 下拉；非法值校验阶段拦截并恢复默认 |
| 码率 | `recordBitrateMbps = 0`（自动）；保留手动档便于后续扩展 |
| 保存目录 | 不记忆上次路径（约定 §八.5）：每次弹保存对话框前 `SetFolder` 指向系统「视频」文件夹（`FOLDERID_Videos`，不存在时退回桌面），`ClearClientData()` 清除 MRU |
| 默认文件名 | `SnapLite_yyyyMMdd_HHmmss.mp4`（复用 `DefaultSaveName` 的时间格式，时间可注入单测），扩展名 `.mp4`，`FOS_STRICTFILETYPES` |
| 版本号 | **v1.0.3**；`CMakeLists.txt` `project(SnapLite VERSION 1.0.3)` 为唯一来源；托盘 tip 由硬编码 `SnapLite v1.0.2` 改为读取生成的 `version.h`；README 徽章/产物名、关于窗口、CHANGELOG 三处同号，署名「by Mr lin」位于版本号旁 |
| 依赖 | `vcpkg.json` 保持不动；`CMakeLists.txt` 仅追加系统库 `mfplat mfreadwrite mfuuid`（主程序与测试目标均需链接） |

---

## 6. 文件改动清单

**新增（4 组 8 个文件，位于 `src/record/`）**

- `FrameGrabber.h/.cpp`、`VideoEncoder.h/.cpp`、`RecordController.h/.cpp`、`RecordControlBar.h/.cpp`

**修改（现有代码）**

| 文件 | 改动 |
|---|---|
| `capture/CaptureSession.h/.cpp` | `Result` 增 `Recorded` / `RecordFailed`；`Outcome` 增 `recordError`；`Run` 增录制模式参数，选区确认后交 `RecordController`；`g_running` 串行锁沿用 |
| `capture/OverlayWindow.h/.cpp` | `EndReason` 增 `Record`；录制模式下隐藏标注/OCR 按钮、顶部提示改录制文案；确认后返回 `Record` 并销毁遮罩 |
| `capture/ScreenShot.h/.cpp` | 增 `CaptureRect` / `ToVirtualScreenLocal`（若直接抓选区则后者为纯函数供测试） |
| `ui/Toolbar.h/.cpp`、`ToolbarView.cpp` | 仅当入口选方案 2 才改动；方案 1（推荐）不改这 3 个文件 |
| `settings/Settings.h/.cpp`、`Validate.cpp`、`SettingsDialog.cpp` | 录制热键、帧率字段与校验、设置界面新增一栏 |
| `util/SaveDialog.h/.cpp` | 扩展视频类型与默认「视频」目录；默认扩展名 `.mp4` 按模式切换 |
| `app/App.h/.cpp`、`TrayIcon.h/.cpp` | 第二热键 ID、托盘菜单「录制区域」、`Result::Recorded/RecordFailed` 气泡分支、托盘 tip 改用 `version.h` |
| `CMakeLists.txt` | 版本 `1.0.3`、`src/record/*.cpp` 加入主程序与测试目标、追加 MF 系统库 |

**配套文档（按约定 §五，与代码同步提交）**

- `README.md`（中英双语、徽章与产物名升 `v1.0.3`、功能说明与操作方式增录制、结构树增 `src/record/`）
- `CHANGELOG.md`（新增 `v1.0.3` 日期、新增/优化/修复/调整分项，简明列大项）
- `doc/DESIGN.md`（本文，编码后补入最终实现差异）
- `doc/PROJECT.md`（新增录屏章节：模块职责、MF 管线、线程与队列、时序图）
- `doc/PROJECT_STATE.md`（当前版本 `v1.0.3`、已完成、踩坑现象-根因-修复-教训、架构决策、已知限制、待办、构建发布命令）
- `doc/TEST.md`、`test/` 与 `test_trae/`（新增用例与 Windows 端验收清单）
- `doc/DEPLOY.md`（第 4 步新增：公司 Windows 端环境搭建、构建 / 测试 / 打包命令、验收入口与发布规则；不在 `.gitignore` 排除名单，随 push 分发）

---

## 7. 测试与验收策略（路径 C 约束）

**本机 macOS 不做任何 Windows 程序的构建、运行或测试。** 以下为分环境计划：

### 7.1 可在交叉编译 / Windows 端自动跑的纯逻辑单测（doctest）

- `AlignEven`：奇数宽高、最小尺寸、负坐标选区（多显示器主屏在右）、零面积拒绝。
- `ToVirtualScreenLocal`：虚拟屏原点为负时的坐标换算。
- 帧时间戳计算：`index * 10'000'000 / fps` 在 15/24/30/60 fps 下无误差累积；暂停后 `writtenFrames_` 连续。
- 有界队列：容量 3、满时丢最旧帧、排空顺序正确。
- 文件名与路径：`SnapLite_yyyyMMdd_HHmmss.mp4` 格式、非法字符与保留名拦截、设置读写兼容 v1.0.2 旧配置。
- 热键解析与冲突：`Control|Shift|R` 序列化/反解析、与截图热键重复时拒绝。

### 7.2 必须在 Windows 端人工验收的项目（交付给用户执行）

1. 安装 Visual Studio Build Tools 或 MSVC，编译通过；确认产物单文件、无新增运行库。
2. 触发录制（热键 / 托盘框选，或截图工具栏最右「录制」沿用当前选区）→（v1.0.3 曾为另存为；v1.0.4 起改为录制设置对话框）→ 待录制 → 点「开始录制」→ 选区红框 + 左上角录制控制条出现 → 停止 → 生成可播放的 `.mp4`（H.264，开启声音时含 AAC）。
3. **画面方向核对**：确认无上下颠倒 / 左右镜像（若颠倒，按 §4.2 调整 `MF_MT_DEFAULT_STRIDE`）。
4. **不入画核对**：遮罩、录制边框、左上角控制条、保存对话框均不出现在视频中；录制时选区外不压暗、选区内实时显示桌面且鼠标可穿透。
5. 多显示器负坐标选区、高 DPI（125%/150%）下选区与画面一致。
6. 暂停/继续后视频时长不含暂停段，音画无（无音频属预期）。
7. 放弃录制后无残留文件；编码失败（如 Windows N/KN）弹出明确中文提示，不静默、不生成坏文件。
8. 录制期间再次触发截图/录制被忽略；控制条关闭后截图功能恢复正常。
9. 帧率与 CPU 占用：1080p 30fps 下无明显掉帧或卡顿，队列丢帧计数可在日志中查看。

---

## 8. 方案评估（科学性 / 落地性 / 预见性）

| 维度 | 评估 |
|---|---|
| **科学性** | 抓帧（GDI，30fps 节流）与编码（MF Sink Writer）解耦，中间用有界队列背压，避免 UI 线程阻塞与内存无限增长；时间戳按已写入帧序号递增，暂停不会造成跳帧变速；线程与取消模型沿用现有 `RecognizeJob` 的 `std::jthread + stop_token`，与项目架构同源 |
| **落地性** | MF 为 Windows 自带系统组件，MinGW-w64 / MSVC 均可直接链接系统库，`vcpkg.json` 不变，不破坏单文件与 MIT 可商用定位；纯逻辑可单测，核心编码环节明确列出 Windows 端验收清单；C 路径下本机 Mac 交付源码+脚本+文档，无环境冲突 |
| **预见性** | 预先规避遮罩自录、控制条自录、多显示器负坐标、偶数尺寸、单次会话并发、编码失败静默等 6 类高发问题；对 Windows N/KN 缺 MFT、stride 方向差异、DirectX 全屏 BitBlt 黑屏给出可执行的检测/提示/后续升级路径（WGC）；音频与鼠标高亮作为后续版本接口预留，不污染本期范围 |

编码后端横向对比（A 已由用户选定，此处留档便于追溯）：

| 方案 | 优点 | 缺点 / 代价 | 许可与体积 |
|---|---|---|---|
| **A. Media Foundation Sink Writer（已选）** | Windows 自带、硬件加速、H.264/MP4、只链系统库 | COM 代码繁琐；N/KN 版可能缺 H.264 MFT；仅 Windows 可验证 | 零第三方依赖，单文件体积几乎不变 |
| B. FFmpeg（vcpkg） | 格式最全、可跨平台单测 | 集成复杂、与「小而轻」定位冲突、静态链接合规麻烦 | LGPL/GPL，体积明显增加 |
| C. WIC 输出 GIF/APNG | 复用现有 WIC 代码最简单 | 非标准视频、播放器兼容性差、体积大 | 无新依赖，但不满足「生成视频」 |

---

## 9. 风险与对策一览

| 风险 | 现象 | 对策 |
|---|---|---|
| 遮罩/边框/控制条被录进去 | 视频中出现半透明黑幕、红框或按钮 | 选区确认后先销毁 `OverlayWindow` 再开录；录制边框与控制条都使用 `WDA_EXCLUDEFROMCAPTURE`，失败时日志提示防自录不可用 |
| 画面上下颠倒 | MP4 可播但图像翻转 | 显式设置 `MF_MT_DEFAULT_STRIDE = +w*4`，Windows 端首帧核对，必要时改负 stride 或行翻转 |
| H.264 MFT 缺失（Windows N/KN） | `MFCreateSinkWriterFromURL` 或 `SetOutputType` 失败 | 捕获 HRESULT 并提示「缺少 H.264 编码器，请安装媒体功能包」，不静默、不产出坏文件 |
| 多显示器负坐标 / DPI 缩放 | 录到错误区域或尺寸错位 | 全程虚拟屏物理像素，`BitBlt` 直接用屏幕 DC 坐标，不混入 DIP |
| DirectX 全屏/受保护内容黑屏 | `BitBlt` 返回黑画面或 0 | 检测 `BitBlt` 返回值并记日志；写入已知限制；后续升级 WGC |
| 高分辨率 60fps 性能不足 | 编码线程积压、内存上涨 | 有界队列（3 帧）丢最旧帧、默认 30fps、开启硬件变换、记录丢帧数 |
| 会话并发 | 两次热键触发互相干扰 | 复用 `CaptureSession::g_running` 原子串行锁 |
| 编码中途失败 | 无文件/坏文件且无提示 | `Finalize` 错误码转中文说明 + 日志 + 托盘提示；失败不删除现场文件以便排查 |
| 设置/路径记忆违规 | 记住上次保存目录 | 沿 `SaveDialog` 既有 `SetFolder` + `ClearClientData` 策略，每次指向系统「视频」 |

---

## 10. 待确认点

按四阶段流程，本文为 ② 阶段产物，**确认后方可进入 ③ 界面 demo**。

设计中的默认取值（如与预期不符，请在确认时一并指出，我会先修订 DESIGN.md 再进入下一阶段）：

1. 入口最终确认：独立热键 `Control|Shift|R` + 托盘菜单「录制区域」保留，并在截图工具栏最右新增「录制」按钮（工具栏由 15 项扩为 16 项）；录制阶段保留选区红框并显示左上角录制控制条（无右下角黑色控制条）。
2. 默认帧率 **30 FPS**，可选 15 / 24 / 30 / 60。
3. 输出 **H.264 / MP4**，默认保存到系统「视频」文件夹，文件名 `SnapLite_yyyyMMdd_HHmmss.mp4`，不录音频。
4. 版本号从 `v1.0.2` 递增至 `v1.0.3`；v1.0.4 在此基础上继续递增至 **v1.0.4**（录制设置与声音，见 §11）。
5. 交付目录暂用当前工作区 `SnapLite/`，最终产物由用户在 Windows 端编译验收。

> **确认问题：这份 DESIGN.md 是否确认，进入 ③ 界面 demo？**

---

## 11. v1.0.4 增量设计（录制设置与声音，已确认并落地）

### 11.1 需求与取舍

| 需求 | 方案 | 优点 | 代价 / 说明 |
|---|---|---|---|
| 录制前统一配置 | 自定义 Win32「录制设置」对话框（`RecordSettingsDialog`），三个入口统一先弹设置 | 保存目录 / 文件名 / 画质 / 声音一屏搞定；内联校验提前拦截；与 `prototype/record-demo.html` 已确认方案一致 | 新增约 600 行自绘对话框代码；无第三方 UI 库 |
| 画质档位 | 下拉三档：最小文件（24 FPS / 上限约 2 Mbps / AAC 96k，默认）、均衡（30/4M/128k）、高清（30/8M/160k） | 用户无需理解码率 / 帧率；默认最小文件满足体积优先 | 旧 `RecordFps` / `RecordBitrateMbps` 仅兼容保留、不再生效 |
| 声音来源 | 开关默认关闭不记忆；开启后下拉选择 系统声音（WASAPI 回环默认播放设备）/ 麦克风（默认录音设备）/ 两者混合 | 无设备 / 权限问题时立即中文报错；关闭时仅写 H.264 静音 MP4，兼容性最好 | 两者混合为简单线性混音、无回声消除；未做设备选择列表，仅默认设备 |
| 音画同步 | 48 kHz 双声道 16-bit PCM 统一时间轴；**按活动时间轴（暂停段剔除）计算目标采样帧数**，每轮按差值补齐；音频时间戳按累计采样帧计算 | 不依赖线程唤醒精度；暂停恢复音画均连续不跳号；与视频帧时间戳同源（活动时间） | 定时精度 15.6 ms 下每块约 700+ 帧，MF 正常编码；单块上限 100 ms 防止卡顿后爆量 |
| 待录制交互 | 热键 / 托盘：设置 → 框选松手即待录制；工具栏：设置（避开选区）→ 待录制；左上角按钮「开始录制」 | 用户已在 v1.0.3 明确要求「调整区域后点左上角才开始」，v1.0.4 保持该心智并前移设置 | 取消设置：工具栏入口回到原截图选区与标注；热键 / 托盘直接退出 |
| 录制模式绘制图形 | 工具栏入口待录制阶段隐藏绘制图层；录制视频只抓真实屏幕，不含标注 | 避免用户误以为标注会进视频；取消设置时标注不丢 | 待录制阶段 `armed_` 时不绘制标注（`annotations_` 数据保留） |

### 11.2 新增文件与职责

| 文件 | 职责 |
|---|---|
| `src/record/RecordOptions.h` | 纯逻辑：`QualityPreset` / `AudioMode` 枚举、档位表、来源映射、`RecordOptions` 结构、`ValidateRecordDir` / `ValidateRecordFileName` / `JoinRecordPath` / `TrimDirSeparators`、`AudioTimestampHns`、`MixPcmSample`、音频常量（48 kHz / 2ch / 16-bit / 10ms 基准块） |
| `src/record/AudioCapture.h/.cpp` | WASAPI 采集：手写 GUID、默认播放设备回环 + 默认麦克风、支持 32-bit 浮点 / 16-bit PCM 混音格式、设备率→48 kHz 线性重采样、静音补帧、暂停 `Discard()` 丢弃旧数据；只包含 WASAPI 头，独立 COM MTA 线程 |
| `src/record/RecordSettingsDialog.h/.cpp` | 模态自定义 Win32 对话框：全部字段与说明、浏览文件夹（`IFileOpenDialog` FOS_PICKFOLDERS + `ClearClientData` 不记忆）、实时内联校验、绘制图形警告、`DialogAvoidSelection` 避开选区、DPI 自适应、取消 / 确定 |
| `src/record/VideoEncoder.cpp`（改） | 增加 AAC 输出 / PCM 输入媒体类型、`WriteAudio()`、音频流统计；先 AddStream 全部输出流再绑定输入类型；手写 AAC 属性 GUID |
| `src/record/RecordController.*`（改） | `Start(region, options, err)`；第三条音频线程；音频队列约 4 秒；按活动时间轴补齐采样；暂停丢弃旧数据、关闭旧队列语义与放弃删文件保持一致；失败时清理已启动线程与 0 字节文件 |
| `src/capture/OverlayWindow.*`（改） | `RequestRecordSettings()` 取代视频另存为；工具栏入口启动时设置交接（`SetRecordConfig` / `RecordConfig`）；录制模式松手即待录制；待录制忽略标注绘制；按钮「开始录制」；取消设置不改变原选区与标注 |
| `src/capture/CaptureSession.*`（改） | `RunRecord(inst, source, options, control)`；`StartRecording()` 直接按 `RecordOptions` 启动控制器；移除 `StartRecordingFromPath` 与视频另存为依赖 |
| `src/app/App.*`（改） | 热键 / 托盘入口先弹录制设置；`recordDialogOpen_` 防重入；对话框以隐藏主窗口为 owner |

### 11.3 容错与错误提示

- 保存位置 / 文件名：实时 `EN_CHANGE` 校验 + 点「确定」二次校验；错误红底显示在对话框内并聚焦 / 全选对应输入框；日志记录中文原因。
- 音频设备缺失：默认播放设备缺失提示「未找到默认播放设备，无法录制系统声音，请检查声音输出设备后重试」；麦克风缺失提示检查录音设备与隐私权限；打开失败带 HRESULT 与对应处理建议；编码器 AAC 流缺失提示缺少 AAC 编码器。
- 失败清理：`Start` 在编码器打开超时 / 失败、音频打开失败时请求停止并 join 已启动线程，删除 0 字节目标文件后返回 false；`CaptureSession` / `App` 用中文气泡展示错误。
- 失败不静默：抓帧失败、音频读取失败均 `SetError` + `RequestStop`，按现有失败保留现场逻辑处理。

### 11.4 验证

- 自动：doctest R17–R22（138 用例 / 1205 断言）、TRAE T-REC-08..11（508 用例 / 62,382 断言）、`--selftest` 通过。
- 真实管线：独立临时程序在 Windows 实机验证 声音关闭 / 系统声音 / 麦克风 / 两者混合 / 暂停恢复 五种场景，MP4 轨道与时长符合预期（详见 `doc/TEST.md` §8.3）。

---

## 12. v1.0.5 选区实时预览修复（已落地，待用户人工验收）

### 12.1 问题与目标

- 现象：普通截图选区点击工具栏最右「录制」图标后，录制设置对话框打开与后续待录制期间，选区内的视频 / 动画停止在冻结截图。
- 目标：进入录制相关状态时选区内部持续显示真实桌面画面；取消设置恢复冻结截图与原有标注；热键 / 托盘录制模式的框选拖动与待录制同样实时透出；选区外遮罩、边框、手柄、尺寸标签、工具栏、设置对话框不受影响且不入画。

### 12.2 方案与取舍

| 方案 | 说明 | 取舍 |
|---|---|---|
| **采用：遮罩排除捕获 + 定时 BitBlt 选区 + D2D 覆盖绘制** | 遮罩设 `WDA_EXCLUDEFROMCAPTURE (0x11)`，33 ms 定时器抓选区真实像素，填 Alpha 后更新 D2D 位图，在 `Draw()` 选区内部绘制 | 不引入新线程 / 新依赖 / 新子系统；复用已用于正式录制的 `BitBlt` 采集路径；已用临时程序验证本机 `WDA + BitBlt` 能抓到底层桌面而非遮罩自身 |
| 备选：Desktop Duplication / WGC 实时预览 | 以 DXGI 桌面复制或 Windows Graphics Capture 做预览 | 需要引入 DXGI/D3D11 设备与线程、代码量与风险大；WGC 还有系统版本门槛；本轮只修为冻结帧问题，不扩大范围 |
| 备选：重开遮罩定时重截图 | 周期性触发新截图替换底图 | 每次整屏抓图开销大、选区交互（拖动 / 缩放 / 标注）会受影响；无法只更新选区 |

### 12.3 关键实现点

- `OverlayWindow`：`livePreviewRequested_`（构造值 `recordMode_`；点击录制图标置 true；取消设置置 false）、`SyncLivePreview()` / `StartLivePreview()` / `StopLivePreview()` / `UpdateLivePreviewBitmap()` / `ReleaseLivePreviewResources()`。
- 遮罩窗口 `ApplyDisplayAffinity(HWND, DWORD)` 通过 `GetProcAddress(user32, "SetWindowDisplayAffinity")` 动态调用，规避 MinGW 头缺声明；失败仅告警一次并回退冻结画面。
- 定时器 `kLivePreviewTimer = 4`（33 ms，约 30 FPS）：`UpdateLivePreviewBitmap()` 按当前选区尺寸复用 / 重建 top-down 32bpp DIB，从虚拟屏绝对坐标 `sel.x + virtualRect_.x, sel.y + virtualRect_.y` 执行 `BitBlt(SRCCOPY | CAPTUREBLT)`，填 `0xFF` Alpha，`CreateBitmap` 或 `ID2D1Bitmap::CopyFromMemory` 更新 `liveBitmap_`；成功后 `RequestPaint(true)` 触发重绘。
- `Draw()`：`hasSel && livePreviewActive_ && liveBitmap_` 且尺寸与选区一致时，在遮罩绘制之后、标注之前把 `liveBitmap_` 绘制到选区矩形。D2D 渲染目标重建时释放并按当前选区重抓一帧。
- 模态设置对话框以遮罩为 owner，遮罩的定时器与重绘照常派发，因此对话框打开期间实时预览持续刷新；`Shutdown()` 停定时器并释放 GDI / D2D 资源，取消设置恢复 `WDA_NONE` 与冻结底图。

### 12.4 验证与限制

- 前置验证：临时 Win32 程序确认 `SetWindowDisplayAffinity(0x11)` 返回成功，且置顶红色窗口区域 `BitBlt` 得到底层桌面像素而非红色（程序已清理）。
- 自动：doctest 138/138（1205 断言）、TRAE 508/508（62,382 断言）、`--selftest` 通过；构建仅保留 `SettingsDialog.cpp` 既有 `-Wswitch` 警告；`WDA` 调用已用 pragma 抑制 `-Wcast-function-type`。
- 人工验收：见 `doc/TEST.md` §9.2；需先退出托盘旧版（单实例互斥会唤起旧窗口），再运行 `dist/SnapLite_v1.0.5.exe`。
- 限制：Windows 10 2004 以下无捕获排除时降级为冻结画面并告警；DirectX 独占全屏 / 受保护内容可能抓不到实时画面（正式录制同样受限）。

---

## 13. v1.0.6 实时预览比例修正（已落地，待用户人工验收）

### 13.1 问题与根因

- 现象：v1.0.5 点击录制图标后，选区内实时预览画面被放大且内容偏移，与选区外桌面比例不一致。
- 根因：`OverlayWindow::Draw()` 调用 `target->DrawBitmap(liveBitmap_, ToRectF(sel), 1.0f, LINEAR, ToRectF(sel))` 时，把选区在屏幕上的局部坐标 `{sel.x, sel.y, sel.x+sel.w, sel.y+sel.h}` 当成源矩形；而 `liveBitmap_` 是按当前选区裁剪的位图（仅 `sel.w × sel.h`），越界源矩形被 D2D 裁切后再按目标矩形拉伸，产生放大 / 偏移。

### 13.2 修复

- 源矩形改为 `D2D1_RECT_F{0.0f, 0.0f, (float)sel.w, (float)sel.h}`，目标矩形保持 `ToRectF(sel)`；实时画面与选区外桌面 1:1 对齐。
- 仅修改绘制参数与注释；v1.0.5 的 WDA 排除捕获、30 FPS BitBlt、D2D 位图更新、取消恢复冻结截图、待录制移动 / 缩放跟随逻辑均不变。

### 13.3 验证

- 自动：doctest 138/138（1205 断言）、TRAE 508/508（62,382 断言）、`--selftest` 通过；构建仅保留 `SettingsDialog.cpp` 既有 `-Wswitch` 警告。
- 版本资源：`FileVersion=1.0.6`、`ProductVersion=1.0.6`、`OriginalFilename=SnapLite_v1.0.6.exe`。
- 产物：`SnapLite_v1.0.6.exe` 9,539,072 字节 SHA256 `37dacadfa171d5a86611f955691610cc3cf76457ea1e720024247948f5bf4abf`；`SnapLite_v1.0.6_portable.zip` 8,013,798 字节 SHA256 `15026052829c74975f489df9cf8249e1c94b37486d7a078c5101d495ee80b696`。
- 人工验收：见 `doc/TEST.md` §10.2；若托盘仍运行旧版（v1.0.4 / v1.0.5），需先退出旧版再启动 v1.0.6。

---

## 14. v1.0.7 录制入口与设置交互重构（已落地，现行实现）

### 14.1 问题与目标

- **现象**：截图与录制功能本身均无明显缺陷，但当前"录制"是作为截图工具栏（`DefaultToolbar`）的第 16 项图标触发的，录制设置对话框（`RecordSettingsDialog`）又先于框选弹出、每次都要重新填写 4 个字段。用户反馈"截图里放个录制图标不太好"——本质是**逻辑分类问题**：截图工具栏应只负责"处理当前这张截图"（标注/撤销/保存/复制/识别），不应该管"要不要开始录视频"这一完全不同维度的决策；录制设置对话框又把"瞬间触发录制"这件事，变成了"先填表单再决定"的重流程。
- **目标**：
  1. 把"录制"从截图工具栏中移除，截图恢复为独立的纯标注处理工具集合（15 项）；录制回归到与截图并列的独立入口（快捷键为主，托盘菜单为辅）。
  2. 把录制设置从"强制前置对话框"改为"待录制状态下的可选浮层"：先框选区域进入待录制，用默认参数可直接点「开始录制」，不强制打断流程；需要调整时点击控制条上的齿轮图标，在控制条旁弹出轻量浮层面板。
  3. 在录制设置中新增"鼠标指针高亮圈"开关；在录制中控制条新增随真实音量跳动的电平条；在主设置页补齐"录制"快捷键的编辑入口。
- **明确不动的部分**：录制控制条（选区红框、待录制/录制中按钮组）的现有样式、排布不调整；编码方案（MF Sink Writer / H.264 + AAC）、画质三档参数、声音来源逻辑、坐标系统、防自录（`WDA_EXCLUDEFROMCAPTURE`）等底层机制一律不变。

### 14.2 现状可复用资产盘点

| 现有模块 | 与本次改动的关系 |
|---|---|
| `ui/Toolbar.h/.cpp`：`DefaultToolbar()` 16 项、`ToolId::Record` | 去掉 `DefaultToolbar()` 末项 `Record`，恢复 15 项；`ToolId::Record` 保留（`RecordToolbar()` 录制框选阶段的精简工具栏仍用得到），但普通截图工具栏不再包含它 |
| `ui/Toolbar.h`：`RecordToolbar()` | 不变，沿用（Enter/双击开始录制、ESC 取消） |
| `capture/OverlayWindow.*`：`recordMode_` 构造参数、`RequestRecordSettings()`、`EnterRecordArmed()` | `recordMode_` 入口不再由工具栏点击触发，只能由托盘/热键创建 `OverlayWindow(recordMode=true)` 进入；`RequestRecordSettings()`（工具栏入口弹设置）整条调用链连同"标注带入录制失效"的提示逻辑一并删除 |
| `record/RecordSettingsDialog.h/.cpp` | 对话框本身改为**可选**触发，由控制条齿轮按钮调起；内容从"独立 Win32 对话框（遮罩+模态）"改为"待录制控制条旁的轻量浮层"，详见 14.4 |
| `record/RecordControlBar.h/.cpp`：`CreateReady()`（待录制）、`Create()`（录制中） | 待录制控制条新增齿轮按钮；录制中控制条在声音开启时新增电平条；按钮组/选区红框现有逻辑不动 |
| `record/RecordOptions.h`：`RecordOptions` 结构、校验函数 | 新增 `pointerHighlight` 字段（bool），其余字段与校验逻辑不变 |
| `app/App.h/.cpp`：`StartRecord()`、`recordHotkeys_`、`recordDialogOpen_` | `StartRecord()` 不再先弹 `RecordSettingsDialog`，改为直接以默认 `RecordOptions` 创建 `recordMode=true` 的 `OverlayWindow` 进入框选；`recordDialogOpen_` 含义收窄为"待录制浮层设置面板打开中" |
| `app/TrayIcon.h/.cpp`：`kCmdRecord`、`ShowMenu()` | 不变，继续作为录制的辅助入口 |
| `settings/SettingsDialog.cpp`（主设置页） | 新增"录制快捷键"编辑控件，复用截图快捷键已有的 `HotkeyEdit` 校验与冲突检测逻辑 |

### 14.3 入口分离设计

**14.3.1 截图工具栏**

`DefaultToolbar()` 去掉 `ToolId::Record` 这一项，恢复为 15 项（矩形/椭圆/箭头/画笔/文字/马赛克 + 分隔 + 撤销 + 分隔 + 识别文字/二维码识别 + 分隔 + 保存/取消/复制）。`ToolbarView.cpp` 里 `Record` 对应的 SVG 图标条目不再在截图工具栏场景下绘制（`RecordToolbar()` 场景仍使用）。

`OverlayWindow` 中与"工具栏入口录制"相关的特殊分支一并移除：
- `RequestRecordSettings()`（工具栏点击"录制"后弹设置对话框、设置对话框以遮罩避开选区）；
- 设置确认后把工具栏已有选区/标注带入录制、并提示"录制模式下绘制图形无效，已忽略"的逻辑（`hasAnnotations`/`ignoredAnnotations` 相关分支）；
- `dialogOrigin == "toolbar"` 对应的行为分支。

`recordMode_` 构造参数保留，但此后只由录制入口（热键/托盘）路径设置为 `true`；截图主流程（`recordMode=false`）的 `OverlayWindow` 不再可能触发录制设置。

**14.3.2 录制入口**

- **主入口**：独立快捷键，沿用 `Control|Shift|R`（`settings::Settings::recordHotkey`），`App::StartRecord()` 触发。
- **辅助入口**：托盘菜单"录制区域"项（`TrayIcon::kCmdRecord`），行为与热键一致。
- 两者都直接进入"框选录制区域"，不再先弹设置对话框。

### 14.4 录制交互顺序与设置浮层重构

**14.4.1 新顺序**

```
触发录制（热键 / 托盘菜单「录制区域」）
  │
  ▼
OverlayWindow(recordMode=true)：全屏遮罩框选录制区域（与现有框选体验一致）
  │  松开鼠标形成选区
  ▼
EnterRecordArmed()：待录制状态
  │  选区红框 + 左上角控制条：● 待录制 | [⚙] | 开始录制 | 取消
  │  · 选区仍可拖动/缩放（8 手柄），控制条随选区跟随（复用现有 PlaceBarTopLeft 逻辑）
  │  · 默认 RecordOptions（上次设置或内置默认值）已就绪，可直接点"开始录制"
  │
  ├─ 点 [⚙]（齿轮）──▶ 在控制条旁弹出「录制设置」浮层（非模态、不遮罩）
  │                      │ 调整保存位置/文件名/画质/声音/指针高亮
  │                      │ 点击浮层外部或再次点击齿轮 → 收起浮层，选区与控制条仍在待录制状态
  │                      ▼（浮层内没有"确定/取消"按钮，每项改动即时生效到待录制的 RecordOptions）
  │                    （收起浮层，回到待录制）
  │
  ├─ 点「开始录制」──▶ 按当前 RecordOptions 启动 RecordController，控制条切到录制中视图
  └─ 点「取消」/ ESC ──▶ Finish(Cancelled)，销毁遮罩，不产生文件
```

与现有 v1.0.4～v1.0.6 流程的关键差异：**旧流程"设置对话框"在框选之前且必须确认；新流程设置浮层在框选之后、且是可选的**。这一调整的直接好处：去掉了"框选前必须先处理一屏表单"的等待感，符合市面主流工具（如 Windows 自带的"截屏与草图"录屏、ShareX、Snagit）"先圈定范围、参数可选调整"的交互习惯。

**14.4.2 录制设置浮层（原 RecordSettingsDialog 的替代形态）**

- **触发方式**：唯一入口是待录制控制条上的齿轮图标按钮；不存在其它弹出路径。
- **呈现形态**：非模态浮层，紧贴控制条展开（类似气泡卡片），不加全屏遮罩、不阻塞选区的拖动缩放。浮层出现时控制条本身保持可见和可操作。
- **定位规则**：复用现有 `RecordSettingsDialog`/`DialogAvoidSelection` 已验证的"避开选区"思路，优先展开在控制条下方；下方空间不足时转向上方或右侧，始终保持在工作区（`work area`）内，不遮挡选区内部画面。
- **字段**（在原有 4 项基础上新增 1 项）：

| 字段 | 控件 | 默认值 | 变化 |
|---|---|---|---|
| 保存位置 | 文本框 + 浏览按钮 | 系统"视频"文件夹 | 不变 |
| 文件名 | 文本框 | `SnapLite_yyyyMMdd_HHmmss.mp4` | 不变 |
| 文件格式 | 只读说明 | MP4（H.264+AAC） | 不变 |
| 画质档位 | 下拉框（最小文件/均衡/高清） | 最小文件 | 不变 |
| 声音 | 开关 + 来源下拉（系统声音/麦克风/两者混合） | 关闭 | 不变 |
| **指针高亮**（新增） | 开关 | 关闭 | 常驻跟随光标的半透明色圈，开启后录制画面中可见 |

- **交互细节**：浮层内没有"确定/取消"按钮——因为不再是模态确认流程，每项改动即时写入待录制阶段持有的 `RecordOptions` 草稿；保存位置/文件名仍做实时内联校验（非法路径/文件名立即提示，复用 `ValidateRecordDir`/`ValidateRecordFileName`），校验不通过时该字段保留错误态但不阻止用户开始录制——**点击「开始录制」时做最终校验**，不通过则浮层自动展开并定位到出错字段（这是新增的收尾校验点，因为原来的"确定"按钮校验被去掉了）。
- **记忆策略**：沿用现有"不记忆"约定——浮层关闭后配置仍保留在本次会话的待录制草稿里（同一次框选内有效），但**不写回磁盘**，下次重新触发录制时恢复默认值（与现状一致，待确认，见 14.7）。

**14.4.3 待录制控制条改动**

复用 `RecordControlBar::CreateReady()` 的窗口与布局，在其按钮组中新增一个图标按钮：

```
●  待录制   ⚙   开始录制   取消
```

- 齿轮按钮位置：紧邻状态文字之后、"开始录制"按钮之前（分隔符前），不改变现有按钮尺寸与整体控制条宽度计算方式之外的幅度（仅新增一个按钮位宽）。
- 点击行为：`RecordControlBar` 新增 `onToggleSettings` 回调，由 `OverlayWindow`/`App` 负责创建和定位浮层窗口（浮层是独立的轻量窗口，非对话框资源）。
- 齿轮图标：复用项目现有 SVG path 描边风格（参考 `ToolbarView.cpp` 的图标定义方式），新增一个齿轮 path。

### 14.5 录制中状态：音量电平条

- **触发条件**：仅当 `RecordOptions.audio != AudioMode::Off` 时，录制中控制条（`RecordControlBar::Create()` 创建的窗口）显示电平条；关闭声音则不显示，布局让出其宽度（不留空位）。
- **数据来源**：`AudioCapture` 采集的 PCM 数据已在录制线程中逐块获取，新增一个轻量 RMS（均方根）计算步骤，得到 0~1 的瞬时电平值，通过现有"控制条状态回调"通道（类比 `UpdateElapsed`）以约 10 FPS 节流频率传给 `RecordControlBar`，避免高频重绘。
- **视觉**：4～5 根竖条，高度随电平值跳动（类似音量表/VU 表），无声音输入时回落到最低高度，不做衰减动画之外的额外特效。
- **位置**：录制中控制条原有「● 正在录制  00:00:00 | 暂停 | 停止并生成 | 放弃」的基础上，在计时之后、分隔符之前插入电平条区域；不影响现有按钮位置与防自录（`WDA_EXCLUDEFROMCAPTURE`）逻辑。

### 14.6 主设置页新增：录制快捷键

`SettingsDialog.cpp`（主设置对话框）当前已有"截图快捷键"编辑控件（`HotkeyEdit` + 冲突校验），现为"录制快捷键"新增一行同规格的编辑控件：

- 复用现有 `settings::Settings::recordHotkey` 字段（已存在，此前只能通过配置文件修改）。
- 复用 `HotkeyEdit` 控件与 `Validate.h` 的 `Field::RecordHotkey` 校验（也已存在，之前只在设置对话框内部逻辑中用到，现在有界面承载）。
- 冲突检测：与截图快捷键相同按键组合时阻止保存并提示（沿用现有规则）。
- 保存后与现状一致：两个 `HotkeyService` 一起重新注册。

### 14.7 已落地决策（原待确认点）

1. **设置浮层草稿不跨次记忆**：保持每次重新框选回到默认值（保存位置默认系统视频目录、文件名自动时间戳、画质最小文件、声音关闭、指针高亮关闭）。
2. **齿轮图标的具体视觉**（线框粗细、尺寸）将在 demo 阶段呈现，您可以在 demo 里直接看效果再定。
3. **音量电平条的条数与更新频率**（本方案建议 4～5 根、约 10 FPS）为实现细节建议，demo 中可直接感受是否需要调整。

### 14.8 方案评估（科学性 / 落地性 / 预见性）

| 维度 | 评估 |
|---|---|
| **科学性** | 入口分离遵循"单一职责"：截图工具栏只管截图后处理，录制用独立入口触发，与项目既有"录制框选复用现有全屏遮罩与 SelectionModel"的架构一致，不引入新的坐标系或新的会话模型；设置从模态对话框改为非模态浮层，是相同数据结构（`RecordOptions`）下纯交互层面的调整，底层未变 |
| **落地性** | 绝大部分改动集中在 UI 交互层（`Toolbar.cpp`、`OverlayWindow.cpp`、`RecordControlBar.*`、新增一个轻量浮层窗口类），不触及编码管线（`VideoEncoder`/`RecordController`/`AudioCapture`）；`RecordOptions` 只新增一个 bool 字段，向后兼容；`SettingsDialog` 新增一行控件是成熟模式的复制粘贴式扩展，风险低 |
| **预见性** | 提前规避：① 去掉齿轮浮层校验后"用户从未触发最终校验"的风险（已在 14.4.2 设计"开始录制时强制兜底校验"）；② 电平条引入的额外重绘开销（已限定节流频率，复用现有回调通道而非新增线程）；③ 指针高亮圈需要在录制中实时合成到画面或叠加绘制，涉及与现有"选区内透出真实桌面"的 D2D 绘制顺序协同，需在详细技术方案阶段明确是"只在预览中显示"还是"真的录入视频画面"（这是下一阶段 `doc/PROJECT.md` 需要解决的技术选型问题，已知风险点） |

---

## 15. v1.0.7 审查问题修复（已落地）

- **禁止覆盖 / 误删已有文件**：`ValidateRecordTarget()` 在目录 / 文件名语法校验后检查目标文件是否存在，浮层实时标红、点「开始录制」兜底拦截、`RecordController::Start` 启动前再次拒绝；已有同名视频不会再被 `MFCreateSinkWriterFromURL` 覆盖或启动失败时被 `RemoveOutput` 误删。
- **电平条线程归位**：移除音频线程回调 `onAudioLevel`，`RecordController` 以 `std::atomic<float> audioLevel_` 保存约 10 FPS 电平；`CaptureSession` 在 UI 线程 50ms 轮询中刷新 `RecordControlBar::SetAudioLevel()`。
- **浮层交互与 DPI**：浮层打开时点击遮罩任意位置先收起且不误拖选区；浮层内 `ESC` 投递给 owner 统一取消待录制；`Reposition` 检测 DPI 变化时重建字体、控件布局与窗口尺寸。
- **网络边界**：HTTP OCR 响应体上限 16 MB、总时长 120 秒；tessdata 下载上限 64 MB、总时长 10 分钟，并拒绝异常 Content-Length。
- **快捷键语义重复校验**：`ValidateSettings` / `Settings::Load` 使用解析后的 `mods/vk` 比较，防止 `Ctrl` / 大小写差异绕过重复检测。
- **清理与警告**：旧 `RecordSettingsDialog` 移出主构建（源文件保留待确认删除）；删除截图会话不可达的 `EndReason::Record` 分支与 `App::recordDialogOpen_`；三处 `SetWindowRgn` 失败补 `DeleteObject`；`ApplyCaptureExclusion` 补 `-Wcast-function-type` 抑制。
- **验证**：doctest 148/148 用例、1316/1316 断言通过；`--selftest` 通过；`SnapLite_v1.0.7.exe` 9,540,608 字节 SHA256 `0fd5b4f93e19740735b5e9163db882c47e42d39dda5e0746a9d83b332299b3ef`；`SnapLite_v1.0.7_portable.zip` 8,014,942 字节 SHA256 `da1e552146aeec6ee6139d26540b31a8890af4129b7520468915a75f9741698e`。人工验收见 `doc/TEST.md` §11.2。

---

## 16. v1.0.8 浮层焦点崩溃与文字截断修复（已落地）

- **崩溃根因与修复**：`RecordSettingsPopover::EditSubclassProc` 声明为 `(..., DWORD_PTR refData, UINT_PTR subclassId)`，与 Windows `SUBCLASSPROC` 的 `(..., UINT_PTR uIdSubclass, DWORD_PTR dwRefData)` 顺序相反；`self` 实际等于 `uIdSubclass = 1`。输入框获得焦点后 `WM_SETFOCUS` 重绘触发 `WM_NCPAINT`，调用 `self->S(2)` 读取 `1 + offsetof(dpi_=0x24) = 0x25` → `0xC0000005`。已在 `RecordSettingsPopover.h` / `.cpp` 修正参数顺序，并实机复验聚焦文件名不再崩溃。
- **文字截断修复**：浮层宽度 `S(380)` → `S(440)`（内容宽 280 → 340），目标文件已存在红字、指针高亮说明、画质档位下拉文本与文件名输入框均完整显示。
- **版本与验收**：版本号升至 `v1.0.8`，全套文档与脚本同步；按 `doc/TEST.md` 第十一节 11.2 完成实机验收（系统声音 / 麦克风 / 混合 / 关闭声音、指针高亮入画、暂停恢复、防自录、录制快捷键设置与 `settings.json` 回退均通过）。已知限制保持不变。
