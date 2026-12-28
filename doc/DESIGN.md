# SnapLite 区域录屏功能设计方案（DESIGN.md）

> 阶段：四阶段流程之 ② 设计文档（待用户确认，确认后方可进入 ③ 界面 demo）
> 目标项目：`https://github.com/mylxnet/SnapLite`（基线 tag `v1.0.2`，C++20 + Win32/Direct2D）
> 新增功能：划定区域内录制屏幕并生成视频文件
> 编码后端：**方案 A — Media Foundation Sink Writer（H.264 / MP4）**，已由用户确认
> 交付路径：**路径 C** — 仅产出源码、构建脚本与配套文档；本机 macOS 不构建、不运行、不测试，由用户在 Windows 端编译与验收
> 拟发布版本：**v1.0.3**（在 v1.0.2 基础上递增小版本，不攒版本）
> 署名：by Mr lin

---

## 1. 需求边界与明确不做项

### 1.1 本轮要做的

1. 用户触发「区域录制」后，沿用现有全屏遮罩与选区交互划定录制区域。
2. 选区确定后销毁遮罩，按目标帧率只抓取该矩形区域的屏幕画面。
3. 用 Windows 自带的 Media Foundation Sink Writer 编码为 **H.264 / MP4** 文件。
4. 录制过程中提供悬浮控制条：计时、暂停/继续、停止并生成视频、放弃。
5. 停止后生成视频文件，通过托盘气泡提示结果；失败必须给出明确原因，不静默。
6. 保持项目既有硬约束：**零新增第三方依赖、只链系统 DLL、单文件可商用（MIT）**。

### 1.2 本轮明确不做的（写入已知限制，避免范围膨胀）

- **不录系统音频 / 麦克风**：音频采集、AAC 混流与视频时间戳同步是独立子系统，留待后续版本。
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
| `ui/Toolbar.h/.cpp`、`ToolbarView.cpp` | `ToolId` 枚举、`DefaultToolbar()` 15 项、图标表、`TriggerTool()` switch | 录制入口是否进工具栏见 §3.1 待确认；若进入，需同步改这 4 处 |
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

### 3.2 完整时序

```
触发录制（热键 / 托盘）
  │
  ├─ CaptureSession::IsRunning() ? ── 是 → 忽略并提示（单实例）
  │
  ▼
CaptureSession::Run(..., RecordMode = true)
  ├─ 1. GdiScreenSource::Capture 整虚拟屏 → 冻结底图
  ├─ 2. OverlayWindow 框选（复用 SelectionModel，坐标 = 虚拟屏物理像素）
  ├─ 3. 用户确认选区 → EndReason::Record
  └─ 4. overlay 析构，遮罩窗口销毁（关键：绝不让遮罩入画）
  │
  ▼
弹「另存为」对话框（默认 视频\SnapLite_yyyyMMdd_HHmmss.mp4，不记忆旧目录）
  ├─ 取消 → 结束，不启动录制
  └─ 确认 → 校验路径与文件名（复用 util::IsValidFileName）
  │
  ▼
RecordController::Start(virtualRect, fps, path)
  ├─ 显示悬浮控制条（WDA_EXCLUDEFROMCAPTURE，不入画）
  ├─ grabber 线程：steady_clock 节流 → GdiScreenSource::CaptureRect → 有界队列
  └─ encoder 线程：MF Sink Writer → BGRA32 → H.264 → MP4
  │
  ├─ 暂停/继续：暂停期间不抓帧，时间戳按已写入帧序号连续递增
  ├─ 停止：grabber 停 → 队列排空 → Finalize() → 校验文件非空 → 托盘气泡
  └─ 放弃：直接停止线程并删除未完成文件 → 无提示或提示「已放弃录制」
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

职责：悬浮录制控制条窗口（独立 topmost 分层窗口，与遮罩解耦）。

- 样式：`WS_POPUP | WS_SYSMENU?` 不要系统菜单；`WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE`（点击按钮时短暂激活）。
- **防自录**：Windows 10 2004+ 调用 `SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE)`；返回值失败时记录日志并把控制条摆到选区外、同时在控件上标注「请将控制条移出录制区域」。
- 控件：计时 `HH:MM:SS`（每秒刷新，真实时长）、「暂停 / 继续」、「停止并生成」、「放弃」；无多余列、按钮顺序从左到右，尺寸按 DPI 缩放。
- 定位：选区下方外侧、右对齐，复用 `ui::PlaceToolbar` 的钳制规则约束到选区所在显示器工作区；支持拖动。
- 单实例与互斥：录制中 `CaptureSession::IsRunning()` 保持 true，截图热键/托盘项与录制热键均不得再次启动新会话；控制条存在期间禁用「退出」以外的破坏性入口（约定 §八.4）。
- 署名：控制条信息区保留 `by Mr lin`（与界面署名约定一致）。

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
2. 触发录制 → 框选 → 另存为 → 控制条出现 → 停止 → 生成可播放的 `.mp4`（H.264）。
3. **画面方向核对**：确认无上下颠倒 / 左右镜像（若颠倒，按 §4.2 调整 `MF_MT_DEFAULT_STRIDE`）。
4. **不入画核对**：遮罩、控制条、保存对话框均不出现在视频中。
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
| 遮罩/控制条被录进去 | 视频中出现半透明黑幕或按钮 | 选区确认后先销毁 `OverlayWindow` 再开录；控制条 `WDA_EXCLUDEFROMCAPTURE` + 失败时移出选区提示 |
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

1. 入口采用**推荐项 1**：独立热键 `Control|Shift|R` + 托盘菜单「录制区域」，原截图工具栏 15 项不变。
2. 默认帧率 **30 FPS**，可选 15 / 24 / 30 / 60。
3. 输出 **H.264 / MP4**，默认保存到系统「视频」文件夹，文件名 `SnapLite_yyyyMMdd_HHmmss.mp4`，不录音频。
4. 版本号从 `v1.0.2` 递增至 **v1.0.3**。
5. 交付目录暂用当前工作区 `SnapLite/`，最终产物由用户在 Windows 端编译验收。

> **确认问题：这份 DESIGN.md 是否确认，进入 ③ 界面 demo？**
