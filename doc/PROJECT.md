# SnapLite v1.0.8 区域录屏与录制设置 / 声音开发技术文档（PROJECT.md）

> 阶段：四阶段流程之 ④ 详细技术文档（依据已确认的 `doc/DESIGN.md` 与 `prototype/record-demo.html` 编写）
> 基线版本：`v1.0.2`（`https://github.com/mylxnet/SnapLite`，tag `31342d2`）
> 当前版本：**v1.0.8**（v1.0.3 完成基础区域录制；v1.0.4 增量见 §10；v1.0.5 选区实时预览见 §11；v1.0.6 比例修正见 §12；v1.0.7 录制入口与设置交互重构见 §13，审查问题修复见 §14；v1.0.8 浮层焦点崩溃与文字截断修复见 §15，均已落地）
> 编码后端：Media Foundation Sink Writer（H.264 + 可选 AAC / MP4）+ WASAPI 声音采集
> 交付路径：源码、脚本、文档与构建在 Windows（WSL2 + MinGW-w64 交叉编译）完成；人工界面验收由用户确认
> 署名：by Mr lin
>
> **版本说明**：第 2–9 节保留 v1.0.3 基础录制的技术记录（其中「视频另存为」「StartRecordingFromPath」等旧流程已被 v1.0.4「录制设置 → 框选/沿用选区 → 待录制 → 开始录制」取代）；**v1.0.4 录制设置 / 声音见 §10；v1.0.5 选区实时预览见 §11；v1.0.6 实时预览比例修正见 §12；v1.0.7 §13 / §14；v1.0.8 浮层焦点崩溃与文字截断修复见 §15**。

---

## 1. 范围与硬约束

### 1.1 实现范围

新增「划定区域内录制屏幕并生成视频」，与现有截图主流程并行存在、互不干扰：

- 三个入口：独立热键 `Control|Shift|R`、托盘菜单「录制区域」，以及截图工具栏最右侧新增的「录制」按钮（悬停提示「录制区域」）；
- v1.0.4 / v1.0.5 现行流程：三个入口先弹「录制设置」（保存位置 + 浏览 / 文件名 / 只读格式 / 画质档位下拉 / 声音开关 + 来源下拉 / 取消确定，内联校验，不记忆上次选择）；确定后热键 / 托盘入口框选（松开即进入待录制），工具栏入口沿用当前选区（对话框避开选区；有绘制图形先警告，取消返回原选区与标注，确定后待录制忽略绘制图形）；v1.0.5 起点击工具栏录制图标后、设置对话框打开期间、待录制以及录制模式框选拖动期间，选区内部实时预览真实桌面（WDA_EXCLUDEFROMCAPTURE + 30 FPS BitBlt），取消设置恢复冻结截图；
- 进入「待录制」后可移动选区 / 8 手柄缩放，左上角显示「待录制｜开始录制｜取消」并跟随；**点击「开始录制」才销毁遮罩并开录**，取消 / `ESC` 不产生文件；
- 录制时保留选区白色 / 红色边框，左上角红色录制控制条提供计时、暂停/继续、停止并生成、放弃；选区外不压暗，选区内透明透出实时桌面、鼠标可穿透；边框与控制条动态调用 `WDA_EXCLUDEFROMCAPTURE` 不入画；
- 单 MP4（H.264 + AAC；关闭声音时为仅 H.264 静音文件）；声音来源可选系统声音（WASAPI 回环）/ 麦克风 / 两者混合，音画按活动时间轴同步、暂停不跳号；停止后托盘气泡提示结果，失败给出可读原因。

### 1.2 不可突破的硬约束

| 约束 | 落实方式 |
|---|---|
| 零新增第三方依赖 | 只链接 Windows 系统库 `mfplat`、`mfreadwrite`、`mfuuid`；`vcpkg.json` 保持 `1.0.0` 不动 |
| 单文件、免装依赖 | 不引入外部 DLL；不改动 `-Os / -Wl,--gc-sections / -Wl,--strip-all` 链接策略 |
| 许可宽松可商用 | 全部代码为本项目自研 MIT；MF 属 Windows 系统组件 |
| 中文一致 | 沟通、代码注释、提交信息、错误提示、文档一律中文 |
| 版本号三处一致 | `CMakeLists.txt` `project(... VERSION 1.0.6)` 为唯一来源，`version.h` 派生，界面/文档/产物同号 |
| 防重复启动 | 录制会话与截图会话共用 `CaptureSession::g_running` 原子串行锁 |
| 不记忆旧路径 | 每次录制设置默认系统「视频」并重新填写；文件夹选择器 `SetClientGuid + ClearClientData`；截图另存为保持原策略 |
| 署名 | 界面保留 `by Mr lin`，版本号写在署名前 |
| 测试与文档同步 | 新增纯逻辑用例进 `test/` 与 `test_trae/`，同步 `doc/TEST.md`、`doc/PROJECT_STATE.md`、`README.md`、`CHANGELOG.md` |

### 1.3 明确不做（写入已知限制）

~~音频采集与 AAC 混流~~（v1.0.4 已实现，见 §10）、鼠标高亮/点击动画、FFmpeg、WGC（Windows Graphics Capture）、Windows N/KN 媒体功能包自动安装。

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
├── RecordControlBar.h/.cpp    # 选区边框窗口 + 左上角录制控制条、DPI、防自录
└── RecordOverlayLayout.h      # 左上角控制条定位纯逻辑（单测覆盖）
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
  - 确认选区（`Enter` / 双击 / 精简工具栏「开始录制」）→ `RequestRecordSave()`：仍保留遮罩，弹 `ISaveDialog::ShowVideo`（默认视频目录，取消回到选区调整）；确认路径后 `EnterRecordArmed(path)` 进入待录制；
  - **待录制（armed）**：`selection_.SetLocked(false)` 只允许拖动选区内部 / 拖 8 个手柄缩放，工具栏与标注面板隐藏，顶部提示 `L"可调整选区，点击左上角「录制」开始"`；左上角由 `armedBar_->CreateReady(...)` 显示「待录制｜录制｜取消」，选区变化时 `UpdateArmedBar()` 调 `MoveTo()` 跟随；`ESC` 或「取消」→ `EndReason::Cancelled`；
  - 只有点击左上角「录制」才 `Finish(EndReason::Record)`；`RecordPath()` 返回另存为选好的路径，随后 `overlay` 作用域结束并销毁遮罩（关键防自录约束）；
  - 点击「取消」或 `ESC` → `EndReason::Cancelled`；不写标注样式回设置（`styleChanged_` 保持 `false`）。
- 遮罩在另存为对话框期间**保持 `HWND_TOPMOST`**，对话框以遮罩为 owner，由系统保证显示在遮罩之上，选区可见不消失；截图 `DoSave()` 同步采用同一策略。另存为期间启动 80 ms 定时器 `PlaceSaveDialogAwayFromSelection()`：找到屏幕内的系统另存为窗口（本进程 `#32770`；WacOS 等外壳则回退查找独立进程的 `ArquivosJanela` 并同步 `ArquivosSombra`），用纯逻辑 `ui::DialogAvoidSelection()` 计算位置并 `SetWindowPos` 挪开，避免对话框盖住选区；最多挪 3 次 / 约 2 秒后自动停止。
- `EndReason::Record` 时 `result_ = selection_`、`recordPath_ = RecordPath()`，随后 `overlay` 作用域结束，**先销毁遮罩窗口**再把最终选区与路径交给录制流程。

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
  2. `OverlayWindow(..., recordMode = true)` 框选 → 遮罩内另存为 → 待录制调整选区 → 点左上角「录制」→ `EndReason::Record`；取消 / ESC 直接返回 `Result::Cancelled`；
  3. 遮罩作用域结束后取 `overlay.Selection()` 与 `overlay.RecordPath()`，调用两条入口共用的 `StartRecordingFromPath(inst, vs, sel, monitors, settings, control, path)`（**不再弹第二次另存为**）；
  4. `StartRecordingFromPath` 内完成局部→绝对坐标 / 偶数对齐，构造 `record::RecordController`，调用 `Start(...)`，跑边框与控制条消息循环并阻塞到 `WaitUntilFinished()`；
  5. 成功返回 `Result::Recorded` + `savedPath`，失败返回 `Result::RecordFailed` + `error`。
- `Run` 的截图工具栏「录制」入口（`EndReason::Record`）同样取 `overlay.Selection()` 与 `overlay.RecordPath()` 后调用 `StartRecordingFromPath`，避免重复弹保存对话框。
- `IRecordControl` 只保留录制状态通知 `OnState()`（默认写日志，测试可注入假实现）；另存为统一由 `OverlayWindow` 内的 `ISaveDialog`（`Services.saveDialog` / 默认系统实现）负责。

### 3.4 `ui/Toolbar.h/.cpp`、`ToolbarView.cpp`

**最终落地调整**：按用户确认，在 `DefaultToolbar()` 末尾追加第 16 项 `ToolId::Record`（tooltip「录制区域」，图标表已有相机图标），普通截图框选后点击该按钮以当前选区直接进入「另存为 → 待录制调整 → 左上角录制」流程；`RecordToolbar()` 精简两项工具栏仍用于 `Ctrl+Shift+R` / 托盘入口。`CaptureSession::Run` 在 `EndReason::Record` 时取最终选区与 `RecordPath()`，于遮罩销毁后调用与 `RunRecord` 共用的 `StartRecordingFromPath()`。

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

**最终落地（v1.0.3 视觉调整）**：改为「选区边框窗口 + 左上角录制控制条」两个窗口，移除原右下角黑色悬浮控制条：

- 边框窗口 `SnapLiteRecordBorder`：覆盖选区矩形，`WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE`，用洋红色键（`LWA_COLORKEY`）使内部完全透明、只画白色外框 + 红色内框，选区外不压暗、选区内透出实时桌面，鼠标可穿透（`WS_EX_TRANSPARENT` + `WM_NCHITTEST=HTTRANSPARENT`）；
- 控制条窗口 `SnapLiteRecordBar`：`WS_POPUP` + `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`，圆角区域，由主线程自绘（不依赖子控件 / 进度条）：红点脉冲 +「正在录制 / 已暂停 / 正在生成视频」+ `HH:MM:SS` 计时 +「暂停/继续」「停止并生成」「放弃」；暂停时整体变琥珀色，`Finalize` 期间隐藏按钮并在底部显示动画进度条；
- 定位：`record::PlaceBarTopLeft()`（纯逻辑，`RecordOverlayLayout.h`）锚定选区左上角——上方外侧优先，贴顶时放选区内侧左上，水平钳制在虚拟屏工作区；`selection` 先加 `SM_X/YVIRTUALSCREEN` 转绝对坐标，适配多显示器负坐标与 DPI；
- 反自录：固定常量 `kWdaExcludeFromCapture = 0x00000011`，通过 `GetProcAddress(user32, "SetWindowDisplayAffinity")` 动态调用（避免旧 MinGW 头文件 / 低 `_WIN32_WINNT` 未声明导致条件编译跳过），在 `ShowWindow` 之后无条件对边框与控制条调用；失败时写 `log::WarnW` 并分别记录错误码，成功日志「防自录：生效」，不移动到选区外；
- 待录制模式：`CreateReady(inst, owner, selection, dpi, onStart, onCancel)` 只创建左上角控制条窗口（`SnapLite 待录制`），自绘「红点 + 待录制 + 分隔 + 录制 + 取消」，点击分别回调 `Finish(EndReason::Record / Cancelled)`；`MoveTo(selection, dpi)` 随选区移动/缩放更新位置，DPI 变化时重建字体与圆角区域；待录制条同样应用 WDA 防自录；
- 交互：鼠标命中按钮区域显示手型，按下/抬起触发回调；不占用焦点（`WS_EX_NOACTIVATE`），不拦截选区内部点击。

---

## 5. 端到端时序与错误路径

```
[热键 Ctrl+Shift+R / 托盘「录制区域」]            [截图工具栏最右「录制」]
        │                                              │
        ▼                                              ▼
App::StartRecord() ── IsRunning()? ── 是 → 忽略      App::StartCapture() → CaptureSession::Run()
        │ 否                                              │ 沿用当前选区
        ▼                                                  │
CaptureSession::RunRecord() ── 框选 ──┐                    │
                                      ▼                    ▼
                 OverlayWindow 内完成（两条入口共用同一套遮罩交互）
  ├─ 确认选区（Enter / 双击 / 精简工具栏「开始录制」）→ RequestRecordSave()
  ├─ 遮罩保持置顶 + 选区可见；ISaveDialog::ShowVideo(owner = 遮罩) 显示在其上
  │    · 取消 → 回到选区调整；不产生文件
  ├─ 确认路径 → EnterRecordArmed：解锁选区可移动/缩放，左上角「待录制｜录制｜取消」跟随
  │    · 取消 / ESC → EndReason::Cancelled
  └─ 点左上角「录制」→ EndReason::Record，返回最终 Selection() 与 RecordPath()
        │
        ▼
overlay 析构（遮罩销毁，关键防自录）
        │
        ▼
CaptureSession::StartRecordingFromPath()（两条入口共用，不再弹第二次另存为）
  ├─ 局部坐标 + vs.bounds.x/y → 屏幕 DC 绝对坐标，再 AlignEvenRect
  └─ RecordController::Start(AlignEvenRect(sel), fps, bitrate, path)
       ├─ VideoEncoder::Open 失败 → 删除空文件 → Result::RecordFailed(中文原因)
       ├─ 选区边框窗口 + 左上角录制控制条 Create（动态 WDA_EXCLUDEFROMCAPTURE，日志「防自录：生效/不可用」）
       ├─ grabber / encoder 双线程运行
       ├─ 暂停/继续（时间戳按 written_ 连续；控制条变琥珀色）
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
2. `Ctrl+Shift+R` 或托盘「录制区域」→ 框选 → `Enter` → 另存为 → 待录制调整选区 → 点左上角「录制」→ 左上角控制条 → 停止，以及截图框选后点工具栏最右「录制」直接沿用当前选区进入同一流程，均生成可播放 H.264/MP4；另存为对话框期间选区保持可见。
3. 首帧画面方向：无上下颠倒/左右镜像；若颠倒按 §4.2 调整 `MF_MT_DEFAULT_STRIDE` 并回填文档。
4. 遮罩、录制边框、左上角控制条、保存对话框均不出现在视频画面中；录制时选区外不压暗、选区内实时显示桌面且鼠标可穿透；待录制时选区可移动 / 缩放，左上角「待录制｜录制｜取消」跟随选区。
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
| 新增 | `src/record/RecordControlBar.h/.cpp` | 选区边框窗口 + 左上角录制控制条、防自录 |
| 新增 | `src/record/RecordOverlayLayout.h` | 左上角控制条定位纯逻辑 |
| 新增 | `test/test_record.cpp`、`test_trae/test_trae_record.cpp` | 纯逻辑单测 |
| 修改 | `src/capture/ScreenShot.h/.cpp` | `CaptureRect`、`ToVirtualScreenLocal` |
| 修改 | `src/capture/OverlayWindow.h/.cpp` | `recordMode`、`EndReason::Record` |
| 修改 | `src/capture/CaptureSession.h/.cpp` | `Result::Recorded/RecordFailed`、`RunRecord`、`Run` 接入 `EndReason::Record` 与共用 `StartRecordingFromPath`（遮罩内另存为 + 待录制后不再重复弹窗） |
| 修改 | `src/ui/Toolbar.h/.cpp`、`src/app/App.cpp` | `DefaultToolbar()` 追加第 16 项「录制」；`StartCapture` 处理录制结果气泡 |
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
| 音频 | v1.0.4 已支持系统声音 / 麦克风 / 两者混合（AAC）；未做回声消除与设备选择列表，仅默认设备 | 后续可按需增加设备下拉、回声消除与更多 AAC 档位 |
| DirectX 全屏/受保护内容可能黑屏 | `BitBlt(SRCCOPY\|CAPTUREBLT)` 的固有边界 | 升级 Windows Graphics Capture（WGC），保留 GDI 回退 |
| Windows N/KN 缺 H.264 MFT | 系统精简版无媒体功能包 | 仅检测提示，不自动安装；可选软件编码回退 |
| 边框/控制条防自录依赖 Win10 2004+ | 旧版 `WDA_EXCLUDEFROMCAPTURE` 不可用 | 动态调用 `SetWindowDisplayAffinity`，失败日志带错误码并提示防自录不可用，建议升级系统 |
| 鼠标高亮/点击动画未做 | 避免本期范围膨胀 | 在 `FrameGrabber` 产出帧前叠加可选绘制层 |

---

> 本文件为四阶段流程第 ④ 阶段产物。四阶段全部经用户确认后，方可按第 8 节顺序进入编码实现。

---

## 10. v1.0.4 增量技术文档（录制设置与声音，现行实现）

> 本节为 v1.0.4 实现说明；与第 2–9 节 v1.0.3 旧流程（视频另存为、`StartRecordingFromPath`、待录制按钮「录制」）冲突处，以本节为准；v1.0.5 选区实时预览增量见 §11。

### 10.1 新增 / 修改文件

| 类型 | 文件 | 说明 |
|---|---|---|
| 新增 | `src/record/RecordOptions.h` | 纯逻辑：`QualityPreset` / `AudioMode`、档位表（最小文件 24 FPS / 2 Mbps / AAC 96k、均衡 30 / 4 / 128k、高清 30 / 8 / 160k）、`ValidateRecordDir` / `ValidateRecordFileName` / `JoinRecordPath`、`AudioTimestampHns`、`MixPcmSample`、音频常量 |
| 新增 | `src/record/AudioCapture.h/.cpp` | WASAPI 采集（系统回环 / 麦克风 / 同时两路），设备混音格式 → 48 kHz 双声道 16-bit；手写 GUID；独立 COM 线程；`Read(frames)` 按需返回并补静音；`Discard()` 暂停清旧数据；失败中文原因 |
| 新增 | `src/record/RecordSettingsDialog.h/.cpp` | 自定义模态 Win32 对话框（`ShowRecordSettingsDialog(inst, owner, input)`）：保存位置 + 浏览（`IFileOpenDialog` FOS_PICKFOLDERS）、文件名、只读格式、画质下拉、声音开关、来源下拉、内联校验、绘制图形警告、`ui::DialogAvoidSelection` 避让选区、DPI 自适应 |
| 修改 | `src/record/VideoEncoder.h/.cpp` | `EncoderConfig` 增 `audioEnabled` / `audioBitrateKbps`；`WriteAudio()`；先 AddStream 视频 + AAC 输出流，再 SetInputMediaType 视频 / PCM 输入，再 BeginWriting；AAC 属性 GUID 手写（`MF_MT_AAC_PAYLOAD_TYPE=0`、`MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION=0x29`）；`WrittenAudioFrames()` |
| 修改 | `src/record/RecordController.h/.cpp` | `Start(region, options, err)`；第三条 `audio_` 线程 + `BoundedQueue<AudioChunk>`（400 块）；按活动时间轴计算目标采样帧并按差值补齐（单块 ≤ 4800 帧）；暂停 `Discard()` 并从活动时间轴剔除暂停时长；编码循环同时排空音频 / 视频队列；失败清理线程与 0 字节文件；`WrittenAudioChunks()` / `DroppedAudioChunks()` |
| 修改 | `src/record/RecordControlBar.cpp` | 待录制按钮「录制」→「开始录制」（布局宽度按新文案计算） |
| 修改 | `src/capture/OverlayWindow.h/.cpp` | `SetRecordConfig()` / `RecordConfig()` 替换 `RecordPath()`；`RequestRecordSettings()` 替换 `RequestRecordSave()`；工具栏入口设置对话框避开选区、取消保留标注、确定后待录制忽略绘制图形（`armed_` 时不画标注）；录制模式框选松手即自动待录制；待录制提示文案；移除 Enter / 双击开录路径 |
| 修改 | `src/capture/CaptureSession.h/.cpp` | `RunRecord(inst, source, options, control)`；`StartRecording()` 直接按 `RecordOptions` 启动；移除 `StartRecordingFromPath`；工具栏 `EndReason::Record` 取 `RecordConfig()` |
| 修改 | `src/app/App.h/.cpp` | `StartRecord()` 热键 / 托盘入口先弹录制设置（默认目录系统视频 + 默认时间戳文件名），`recordDialogOpen_` 防重入并拦截截图 / 设置；对话框以隐藏主窗口为 owner；结果气泡逻辑不变 |
| 修改 | `src/util/SaveDialog.h/.cpp` | 保留供截图另存为与默认目录 / 文件名工具函数；`ShowVideo()` 不再被录制流程调用（兼容旧测试 / 历史接口） |
| 修改 | `CMakeLists.txt`、`test_trae/CMakeLists.txt` | 版本 `1.0.4`；CORE 增 `AudioCapture.cpp`、`RecordSettingsDialog.cpp`；TRAE GLOB 自动纳入 |
| 修改 | `test/test_record.cpp`、`test_trae/test_trae_record.cpp` | R17–R22、T-REC-08..11 |

### 10.2 关键实现细节

- **音频线程边界**：`RecordController::Start` 先启动 `encoder_` 并等 `openDone_`（打开视频 + AAC 流），再启动 `audio_` 并等 `audioOpenDone_`；音频设备打开失败立即清理已启动线程、删除 0 字节目标文件并返回中文错误；随后启动 `grabber_` 进入 Recording。
- **音频时间轴**：`AudioLoop` 记录 `activeBase`（仅活动录制时间，暂停时 `wasPaused` 累加暂停起点，恢复时把暂停时长加回 `activeBase`），每轮用 `targetFrames = active_us * 48000 / 1e6` 计算应写总帧数，差值补齐（上限 4800 帧 / 100 ms，剩余后续追上）；`AudioChunk.startFrame` 为累计采样帧序号，`VideoEncoder::WriteAudio` 用 `AudioTimestampHns(startFrame)` 写 100 ns 时间戳。暂停期间每 10 ms 调 `AudioCapture::Discard()` 丢弃设备旧数据，恢复后不把暂停段声音录进去。
- **音频格式转换**：`PcmSource` 支持 `WAVE_FORMAT_IEEE_FLOAT`（32-bit）与 `WAVE_FORMAT_PCM`（16-bit）及 `WAVE_FORMAT_EXTENSIBLE` 子格式；单声道复制到双声道、多声道取前两声道；按 48k 目标线性插值重采样；设备暂无数据（如系统静音时回环无包）按静音补齐；同源积压超过 2 秒丢最旧并告警。
- **混音**：`source` 可同时为系统回环 + 麦克风两路，逐采样 float 相加后 `MixPcmSample` 饱和到 int16；两者时钟独立，简单插值 + 静音补齐，未做时钟漂移补偿 / 回声消除。
- **录制设置对话框**：窗口类 `SnapLiteRecordSettings`，样式 `WS_POPUP|WS_CAPTION|WS_SYSMENU`，DPI 取 owner 或窗口 DPI，`AdjustWindowRectExForDpi` 自适应；布局按 560 逻辑宽；位置优先 `ui::DialogAvoidSelection(avoidSelection, dialogSize, workArea, 16)`，否则工作区居中；`EN_CHANGE` 实时校验 + 确定二次校验，错误红底 static 内联显示并聚焦 / 全选对应 EDIT；`IFileOpenDialog(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR)` + 独立 ClientGuid + `ClearClientData` 不记忆；`WM_KEYDOWN` 处理 Enter（下拉展开时不拦截）/ Esc；`WM_CLOSE` 取消；owner 在模态期间禁用，关闭后恢复。
- **流程状态**：热键 / 托盘入口 `App::StartRecord` 先弹设置（owner 隐藏主窗口，`recordDialogOpen_`），确定后 `RunRecord` 框选，`OnMouseUp` 选区有效即 `EnterRecordArmed(recordConfig_, false)`；工具栏入口 `OverlayWindow::RequestRecordSettings` 以遮罩为 owner 弹设置避开选区，取消直接返回（`annotations_` 与选区不变），确定后 `EnterRecordArmed(options, ignoredAnnotations)`；`armed_` 时 `RenderFrame` 跳过标注绘制，但 `annotations_` 仍保留；记录最终 `RecordConfig()` 交 `CaptureSession::StartRecording`。
- **编码 / 封装**：`EncoderConfig.audioEnabled = options.audio != Off`；AAC 输出类型 `MFAudioFormat_AAC`、16-bit、48 kHz、2 声道、平均字节率 `aacKbps*1000/8`；输入类型 `MFAudioFormat_PCM`、`MF_MT_AUDIO_BLOCK_ALIGNMENT=4`、`MF_MT_AUDIO_AVG_BYTES_PER_SECOND=192000`；`WriteAudio` 每块创建一个 IMFMediaBuffer / IMFSample 写 `audioStreamIndex`；关闭声音时只加视频流，成品为静音 MP4。
- **失败语义**：视频 / 音频写失败均 `SetError` + fatal，`EncodeLoop` Abort 并按既有规则保留非空现场文件（放弃时删除）；设备 / 编码器打开失败删除 0 字节文件并返回中文原因，`App` 气泡展示。

### 10.3 测试与实机验证

- doctest：新增 R17–R22，合计 **138 用例 / 1205 断言通过**；TRAE：新增 T-REC-08..11，合计 **508 用例 / 62,382 断言通过**；`--selftest` 通过。
- 真实管线验证（临时程序，已清理）：声音关闭仅 `avc1`；系统声音 / 麦克风 / 两者混合均 `avc1 + mp4a`；暂停 0.5 秒场景视频 / 音频轨道时长均 1.167 秒（活动 1.2 秒），音画同步。
- 产物：`SnapLite_v1.0.4.exe` 9,535,488 字节 SHA256 `469fbb23a9a165cde77786e96f99cd83af36d221965a34b36179116c3515be3f`；`SnapLite_v1.0.4_portable.zip` 8,012,401 字节 SHA256 `e3cd822a7922490baa3d7b9e90ab637ffb6dd8082d518dd18ec6de3eecc5ae66`。
- 详细用例与人工验收清单见 `doc/TEST.md` 第八节；踩坑记录见 `doc/PROJECT_STATE.md` 第六节新增行。

---

## 11. v1.0.5 增量技术文档（选区实时预览修复）

### 11.1 修改文件

| 文件 | 修改 |
|---|---|
| `src/capture/OverlayWindow.h` | 新增 `LivePreviewWanted()` / `SyncLivePreview()` / `StartLivePreview()` / `StopLivePreview()` / `UpdateLivePreviewBitmap()` / `ReleaseLivePreviewResources()`；成员 `livePreviewRequested_`（构造值 `recordMode_`）、`livePreviewActive_`、`liveWdaWarned_`、`liveCaptureWarned_`、抓屏 DIB / DC 句柄、`liveBitmap_` 及尺寸 |
| `src/capture/OverlayWindow.cpp` | `kLivePreviewTimer = 4`（33 ms）、`kWdaExcludeFromCapture = 0x00000011`、`ApplyDisplayAffinity()`（动态 `GetProcAddress(user32,"SetWindowDisplayAffinity")` + `-Wcast-function-type` pragma）；`RequestRecordSettings()` 点录制图标开启预览、取消停止恢复冻结；`EnterRecordArmed()` 开启；`OnTimer` 抓帧重绘；`RequestPaint` 入口 `SyncLivePreview()`；`RenderFrame` 重建目标后重建位图；`Draw()` 遮罩后 / 标注前绘制 `liveBitmap_`；`Shutdown` 释放资源 |
| 版本与文档 | `1.0.5` 同步：`CMakeLists.txt`、`test_trae/CMakeLists.txt`、`src/res/app.manifest`、`src/res/SnapLite.rc`、`scripts/build.sh` / `package.sh` / `test.sh`、`test_trae/test_trae_memtest.cpp`、`src/main.cpp` 注释及全套文档 |

### 11.2 关键实现

- 触发：`LivePreviewWanted() = livePreviewRequested_ && hwnd_ && selection_.Mode()!=Idle && 选区宽高>=2`。普通截图入口初始 `false`，点击录制图标（弹设置前）置 `true`，取消设置置 `false`；录制模式入口构造即 `true`（框选与待录制均实时预览）。
- 抓帧：`UpdateLivePreviewBitmap()` 复用 / 重建 top-down 32bpp 内存 DIB，`BitBlt(liveScreenDc_, sel.x+virtualRect_.x, sel.y+virtualRect_.y, w, h, liveMemDc_, 0,0, SRCCOPY|CAPTUREBLT)`，逐像素补 Alpha `0xFF`；`liveBitmap_` 尺寸变化时释放重建后 `CopyFromMemory(&dst{0,0,w,h}, liveBits_, w*4)`。
- 防自捕：`StartLivePreview()` 对遮罩调用 `ApplyDisplayAffinity(hwnd_, 0x11)`，使 BitBlt 穿透遮罩拿到真实桌面；失败仅告警一次并降级为冻结截图。`StopLivePreview()` 停定时器、恢复 `WDA_NONE`、释放全部 GDI / D2D 资源，选区回到冻结 `shot_` 与原有标注。
- D2D 设备丢失导致渲染目标重建时释放并按当前选区重抓一帧；`Shutdown()` 先 `StopLivePreview()` 再销毁窗口，防止定时器访问已释放资源。
- 模态设置对话框以遮罩为 owner，遮罩定时器与 `WM_PAINT` 照常派发，因此设置对话框打开期间实时预览持续刷新。

### 11.3 验证

- 编译：`bash scripts/build.sh` 通过（仅 `SettingsDialog.cpp` 既有 `-Wswitch` 警告）；产物版本资源 `1.0.5`、`OriginalFilename=SnapLite_v1.0.5.exe`。
- 自动：doctest **138/138 用例、1205/1205 断言**；TRAE **508/508 用例、62,382/62,382 断言**；`--selftest` 通过。
- 前置：临时 Win32 程序验证本机 `SetWindowDisplayAffinity(0x11)` + `BitBlt(SRCCOPY|CAPTUREBLT)` 取到底层桌面像素而非置顶遮罩颜色（程序已清理）。
- 人工验收：见 `doc/TEST.md` 第九节 9.2；若托盘仍运行旧版 v1.0.4，需先退出旧版再启动 v1.0.5。

---

## 12. v1.0.6 增量技术文档（实时预览比例修正）

### 12.1 根因与修复

- 根因：`OverlayWindow::Draw()` 中 `target->DrawBitmap(liveBitmap_, ToRectF(sel), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, ToRectF(sel))` 把选区在屏幕上的局部坐标 `{sel.x, sel.y, sel.x+sel.w, sel.y+sel.h}` 误当成源矩形；`liveBitmap_` 是按当前选区裁剪的位图（尺寸 `sel.w × sel.h`），源矩形超出位图范围后被 D2D 裁切，再拉伸填满目标矩形 `ToRectF(sel)`，表现为实时画面放大且偏移。
- 修复：`OverlayWindow.cpp` 中源矩形显式改为 `D2D1_RECT_F{0.0f, 0.0f, static_cast<float>(sel.w), static_cast<float>(sel.h)}`，目标矩形不变；实时画面与选区外桌面 1:1 对齐。同时更新相关注释，抓屏 / WDA / 定时器 / 取消 / 待录制跟随逻辑未改动。

### 12.2 验证

- 编译：`bash scripts/build.sh` 通过（仅 `SettingsDialog.cpp` 既有 `-Wswitch` 警告）。
- 自动：doctest **138/138 用例、1205/1205 断言**；TRAE **508/508 用例、62,382/62,382 断言**；`--selftest` 通过。
- 版本资源：`FileVersion=1.0.6`、`ProductVersion=1.0.6`、`OriginalFilename=SnapLite_v1.0.6.exe`。
- 产物：`SnapLite_v1.0.6.exe` 9,539,072 字节 SHA256 `37dacadfa171d5a86611f955691610cc3cf76457ea1e720024247948f5bf4abf`；`SnapLite_v1.0.6_portable.zip` 8,013,798 字节 SHA256 `15026052829c74975f489df9cf8249e1c94b37486d7a078c5101d495ee80b696`。
- 人工验收：见 `doc/TEST.md` 第十节 10.2；本机托盘若仍运行旧版 v1.0.5（PID 14980），需先退出旧版再启动 v1.0.6。
---

## 13. v1.0.7 录制入口与设置交互重构技术方案（已落地）

> 依据：已确认的 `doc/DESIGN.md` §14 与 `prototype/record-entry-demo.html`
> 范围：仅 UI 交互层改动；`VideoEncoder`/`RecordController`/`AudioCapture`/坐标系统/防自录机制不变

### 13.1 模块划分与职责变化

| 模块 | 现状职责 | 本轮改动 |
|---|---|---|
| `ui/Toolbar.h/.cpp` | `DefaultToolbar()` 16 项（含 `Record`） | `DefaultToolbar()` 去掉 `Record` 项，恢复 15 项；新增常量 `kDefaultToolbarCount = 15` 供测试断言；`ToolId::Record`、`RecordToolbar()` 不变 |
| `capture/OverlayWindow.h/.cpp` | 工具栏入口弹 `RecordSettingsDialog`（`RequestRecordSettings()`），确认后 `EnterRecordArmed(path, ignoredAnnotations)` | 删除 `RequestRecordSettings()` 整条调用链与 `dialogOrigin`/`ignoredAnnotations`/`hasAnnotations` 相关分支；`recordMode_` 构造参数保留语义不变，但调用方只剩 `App::StartRecord()`；`EnterRecordArmed()` 签名简化为无参（不再需要"来自工具栏"分支），内部改为创建 `RecordControlBar::CreateReady()` 时多传一个 `onToggleSettings` 回调 |
| `record/RecordControlBar.h/.cpp` | `CreateReady()` 2 按钮（开始录制/取消）；`Create()` 3 按钮（暂停/停止并生成/放弃） | `CreateReady()` 按钮区改为 3 个（齿轮/开始录制/取消），新增 `onToggleSettings` 回调参数；`Create()` 新增可选的音量电平条区域与 `SetAudioLevel(float level01)` 方法；两者共用的 `BuildMetrics()` 按钮宽度计算相应调整 |
| `record/RecordSettingsDialog.h/.cpp` | 独立 Win32 模态对话框，`ShowRecordSettingsDialog()` 阻塞直到确定/取消 | **整体退役**，不再被任何调用方引用；保留源文件但从 `CMakeLists.txt` 暂不移除编译（见 13.7 兼容性说明），新增 `record/RecordSettingsPopover.h/.cpp` 承载同等字段的非模态轻量窗口 |
| `record/RecordSettingsPopover.h/.cpp`（新增） | — | 非模态子窗口：紧贴 `RecordControlBar` 展开/收起，字段改动即时写回调用方持有的 `RecordOptions&` 引用，无独立"确定/取消"按钮 |
| `record/RecordOptions.h` | `dir/fileName/quality/audio` 4 字段 | 新增 `bool pointerHighlight = false`；新增 `std::wstring DefaultFileName()` 辅助函数（从 `RecordSettingsDialog.cpp` 原有的文件名生成逻辑上移至此处，供 `App::StartRecord()` 和 `RecordSettingsPopover` 共用） |
| `record/RecordController.h/.cpp` | 无音量上报、无指针高亮 | 新增只读回调 `std::function<void(float)> onAudioLevel`，在音频采集线程内按 10 FPS 节流调用；`Start()` 新增 `bool pointerHighlight` 参数透传给绘制相关逻辑（见 13.4） |
| `app/App.h/.cpp` | `StartRecord()` 先弹 `RecordSettingsDialog` | `StartRecord()` 直接用 `RecordOptions` 默认值（目录=系统"视频"、文件名=`DefaultFileName()`、画质=`MinFile`、声音=`Off`、指针高亮=`false`）创建 `recordMode=true` 的 `OverlayWindow`；不再持有 `recordDialogOpen_` 作为"设置对话框打开中"标志，改为含义收窄后的"录制设置浮层打开中"（实际上该标志在新流程下作用大幅减小，见 13.6） |
| `settings/SettingsDialog.h/.cpp` | 仅有截图快捷键编辑行 | 新增"录制快捷键"一行，复用 `ui::HotkeyEdit` 控件与 `Validate.h` 的 `Field::RecordHotkey` |

### 13.2 目录结构变化

```
src/record/
├── FrameGrabber.h/.cpp          # 不变
├── VideoEncoder.h/.cpp          # 不变
├── RecordController.h/.cpp      # 改：新增 onAudioLevel 回调、pointerHighlight 透传
├── RecordControlBar.h/.cpp      # 改：CreateReady 新增齿轮按钮；Create 新增电平条
├── RecordOverlayLayout.h        # 不变
├── RecordOptions.h              # 改：新增 pointerHighlight 字段、DefaultFileName()
├── AudioCapture.h/.cpp          # 改：新增 RMS 计算供 RecordController 取用
├── RecordSettingsDialog.h/.cpp  # 保留但不再被调用（见 13.7）
└── RecordSettingsPopover.h/.cpp # 新增：非模态设置浮层
```

### 13.3 数据结构

`RecordOptions`（`src/record/RecordOptions.h`）新增字段：

```cpp
struct RecordOptions
{
    std::wstring dir;
    std::wstring fileName;
    QualityPreset quality = QualityPreset::MinFile;
    AudioMode audio = AudioMode::Off;
    bool pointerHighlight = false;   // 新增：录制画面中是否叠加常驻跟随的指针高亮圈
};

// 新增：按当前时间生成默认文件名（从 RecordSettingsDialog.cpp 原逻辑上移）
inline std::wstring DefaultFileName()
{
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf_s(buf, L"SnapLite_%04d%02d%02d_%02d%02d%02d.mp4",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}
```

注：`DefaultFileName()` 依赖 `<windows.h>` 的 `GetLocalTime`，与当前 `RecordOptions.h`"不含 Windows 头、便于 doctest 直接覆盖"的约定冲突——因此实际落地时放在新的 `RecordOptions.cpp`（之前该文件只有头文件声明），`RecordOptions.h` 仅保留声明 `std::wstring DefaultFileName();`，纯逻辑部分（校验、路径拼接）继续留在头文件内联。doctest 对该函数不做强时间断言，只断言格式（正则 `SnapLite_\d{8}_\d{6}\.mp4`）与长度。

`RecordControlBar` 新增成员（`CreateReady` 分支）：

```cpp
std::function<void()> onToggleSettings_;   // 齿轮按钮回调
RECT gearRc_{};                             // 齿轮按钮命中区域
```

`RecordControlBar` 新增成员（`Create` 录制中分支，电平条）：

```cpp
bool audioLevelEnabled_ = false;   // 构造时按 RecordOptions.audio != Off 决定
float audioLevel_ = 0.0f;          // 0..1，由 SetAudioLevel() 更新，PaintBar 时绘制
```

### 13.4 接口与关键流程

**13.4.1 `App::StartRecord()`（改）**

```cpp
void App::StartRecord()
{
    if (recordDialogOpen_ || settingsDialogOpen_)
        return;
    record::RecordOptions defaults;
    defaults.dir = util::DefaultVideoSaveFolder();      // 沿用 ISaveDialog 已有的系统"视频"目录解析
    defaults.fileName = record::DefaultFileName();
    // quality / audio / pointerHighlight 均为 RecordOptions 的默认值，无需显式赋值

    capture::GdiScreenSource source;
    capture::OverlayWindow overlay(instance_, /*shot=*/{}, /*vs=*/{}, /*monitors=*/{},
                                   /*clipboard=*/nullptr, /*saveDialog=*/nullptr,
                                   &settings_, /*recordMode=*/true);
    overlay.SetRecordConfig(defaults);     // 待录制阶段的初始草稿
    // ... Create() / Run() 同现有流程，框选后进入 armed
}
```

关键差异：不再调用 `ShowRecordSettingsDialog()`；`OverlayWindow` 构造与现状一致，只是 `SetRecordConfig` 传入的是上面的默认值而非用户在对话框里确认过的值。

**13.4.2 `OverlayWindow::EnterRecordArmed()`（改）**

```cpp
void OverlayWindow::EnterRecordArmed()
{
    armed_ = true;
    armedBar_ = std::make_unique<record::RecordControlBar>();
    armedBar_->CreateReady(instance_, hwnd_, Selection(), dpi,
        /*onStart=*/[this]{ OnArmedStart(); },
        /*onCancel=*/[this]{ Finish(EndReason::Cancelled); },
        /*onToggleSettings=*/[this]{ ToggleSettingsPopover(); });
    UpdateArmedBar();
}

void OverlayWindow::ToggleSettingsPopover()
{
    if (settingsPopover_ && settingsPopover_->IsWindow())
    {
        settingsPopover_->Destroy();
        settingsPopover_.reset();
        return;
    }
    settingsPopover_ = std::make_unique<record::RecordSettingsPopover>();
    settingsPopover_->Create(instance_, hwnd_, armedBar_->ScreenRect(), dpi,
                              recordConfig_,   // 引用传入，浮层内改动直接写回
                              /*hasAnnotations=*/false);  // 工具栏带入标注的分支已删除，恒为 false
}

void OverlayWindow::OnArmedStart()
{
    std::wstring err;
    if (!record::ValidateRecordDir(recordConfig_.dir).empty() ||
        !record::ValidateRecordFileName(recordConfig_.fileName).empty())
    {
        // 收尾兜底校验：展开浮层并定位到出错字段（对应 DESIGN.md §14.4.2）
        if (!settingsPopover_) ToggleSettingsPopover();
        settingsPopover_->FocusFirstError();
        return;
    }
    if (settingsPopover_) { settingsPopover_->Destroy(); settingsPopover_.reset(); }
    Finish(EndReason::Record);
}
```

`UpdateArmedBar()` 在选区移动/缩放时除了 `armedBar_->MoveTo()`，还需要同步把仍打开的 `settingsPopover_` 重新定位（紧贴控制条），逻辑与 `DialogAvoidSelection` 的"避开选区"定位算法一致，复用 `RecordOverlayLayout.h` 里已有的工作区计算，新增一个 `PlacePopoverNear(barRect, popoverSize, workArea)` 纯函数（放在 `RecordOverlayLayout.h`，与 `PlaceBarTopLeft` 同级，便于单测覆盖）。

**13.4.3 `RecordSettingsPopover`（新增）**

```cpp
namespace snaplite::record {

class RecordSettingsPopover
{
public:
    RecordSettingsPopover() = default;
    ~RecordSettingsPopover();

    // options 为引用：浮层内每次改动即时写回；hasAnnotations 恒为 false（见 13.1），保留参数以兼容未来
    bool Create(HINSTANCE inst, HWND owner, const capture::Rect& anchorScreenRect, unsigned dpi,
                RecordOptions& options, bool hasAnnotations);
    void Destroy();
    void MoveNear(const capture::Rect& anchorScreenRect, unsigned dpi);
    void FocusFirstError();      // 开始录制时校验失败的兜底入口
    bool IsWindow() const { return hwnd_ != nullptr; }

private:
    // 字段：保存位置(Edit+Browse)、文件名(Edit+重新生成按钮)、画质(ComboBox)、
    //       声音开关(Button BS_AUTOCHECKBOX)+来源(ComboBox)、指针高亮开关(Button BS_AUTOCHECKBOX)
    // 每个控件的 WM_COMMAND / EN_CHANGE 直接修改 options_ 引用指向的对象，不设"确定/取消"
    HWND hwnd_ = nullptr;
    RecordOptions* options_ = nullptr;
    // ...
};

}
```

实现要点：
- 窗口样式 `WS_POPUP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`（与 `RecordControlBar` 一致，避免抢焦点打断选区操作），但**不**设置 `WDA_EXCLUDEFROMCAPTURE`——因为浮层只在待录制阶段存在，开始录制后立即销毁，不会被录进视频。
- 控件用标准 Win32 子控件（Edit/Button/ComboBox），字体与圆角样式复用 `RecordControlBar::BuildMetrics()` 里已验证的 DPI 缩放写法（`S(value, dpi)` 辅助函数可提取到 `RecordOverlayLayout.h` 供两边共享，避免重复定义）。
- 保存位置/文件名的 `EN_CHANGE` 消息里调用 `ValidateRecordDir`/`ValidateRecordFileName`，校验失败时仅给输入框标红（`SetWindowTheme`+自绘边框色，参考 `RecordSettingsDialog.cpp` 现有的内联校验外观），不弹错误对话框。
- "浏览"按钮复用 `util::ISaveDialog` 或直接用 `IFileOpenDialog`（`FOS_PICKFOLDERS`），与 `RecordSettingsDialog.cpp` 现有实现一致，平移过来即可。
- 点击浮层外部关闭：`OverlayWindow` 在 armed 状态的鼠标消息处理里，若点击位置不在 `armedBar_` 矩形和 `settingsPopover_` 矩形内，则关闭浮层（调用 `ToggleSettingsPopover()` 的"已打开则关闭"分支）。

**13.4.4 `RecordControlBar` 待录制按钮组改动**

`CreateReady()` 新签名：

```cpp
bool CreateReady(HINSTANCE inst, HWND owner, const capture::Rect& selection, unsigned dpi,
                 std::function<void()> onStart, std::function<void()> onCancel,
                 std::function<void()> onToggleSettings);   // 新增
```

`BuildMetrics()` 的 `readyMode_` 分支新增齿轮按钮宽度计算（固定方形，不随文字变化）：

```cpp
gearW_ = height_ - 2 * S(5, dpi_);   // 方形按钮，略小于控制条高度
// 布局顺序：● 待录制 | 分隔 | 齿轮 | 分隔 | 开始录制 | 取消
```

`HitButton()` 增加齿轮命中区判断（返回新的按钮 id，例如 `2` 专用于齿轮，区别于开始录制 `0`、取消 `1`）；`Trigger()` 对应分支调用 `onToggleSettings_()`。

齿轮图标绘制：复用现有 `DrawButton()` 框架改造一个 `DrawGearIcon(HDC dc, const RECT& rc)`，用 `Polygon`/`Ellipse` 组合画一个简化齿轮（8 齿 + 圆孔），样式细节在 demo 里已用 SVG path 展示，Win32 GDI 实现时改成等效的 GDI+ 或纯 GDI 绘制（项目当前未引入 GDI+，优先用 GDI `Polygon` 拼出简化齿轮轮廓，避免新增依赖）。

**13.4.5 录制中音量电平条**

`RecordController` 新增节流上报：

```cpp
// RecordController.h 新增成员
std::function<void(float)> onAudioLevel;   // 可选，Off 模式不调用

// RecordController.cpp 音频采集线程内（AudioCaptureLoop 或等效函数）
float rms = ComputeRms(pcmBuffer, frameCount);   // 新增纯函数，RecordOptions.h 或新建 AudioLevel.h
static auto lastReport = std::chrono::steady_clock::now();
auto now = std::chrono::steady_clock::now();
if (onAudioLevel && now - lastReport >= std::chrono::milliseconds(100))   // 节流到 10 FPS
{
    onAudioLevel(rms);
    lastReport = now;
}
```

`ComputeRms` 为纯函数（建议放在 `RecordOptions.h` 旁新建 `src/record/AudioLevel.h`，不含 Windows 头，便于 doctest 覆盖）：

```cpp
// 对 16-bit 交织立体声 PCM 计算均方根电平，归一化到 0..1（以 int16 满幅为 1.0 做粗略归一化）
inline float ComputeRms(const int16_t* samples, int frameCount)
{
    if (frameCount <= 0) return 0.0f;
    double sum = 0.0;
    const int total = frameCount * kAudioChannels;
    for (int i = 0; i < total; ++i)
    {
        const double v = samples[i] / 32768.0;
        sum += v * v;
    }
    return static_cast<float>(std::sqrt(sum / total));
}
```

`RecordControlBar::SetAudioLevel(float level01)`：把归一化电平缓存到 `audioLevel_`，`InvalidateRect` 触发重绘；`PaintBar()` 在 `readyMode_ == false` 分支里，若 `audioLevelEnabled_`，在计时文字之后、分隔符之前绘制 4～5 根竖条（高度 = `baseH + level01 * (maxH - baseH)`，每根条加一点随机相位偏移模拟真实波动感，避免所有条完全同步显得呆板——这一点纯视觉，不要求与真实声道电平逐根对应）。

`App`/`OverlayWindow` 把 `RecordController::onAudioLevel` 接到 `RecordControlBar::SetAudioLevel()`：录制中控制条持有的 `RecordControlBar` 实例在创建 `RecordController` 时设置该回调（回调运行在音频线程，`SetAudioLevel` 内部仅做简单赋值 + `InvalidateRect`，足够线程安全，不需要额外加锁——Win32 `InvalidateRect`/`SetWindowLongPtr` 等 API 本身可跨线程调用，赋值的是一个 `float`，不存在跨线程可见性问题需要关注的复杂场景；如需更保守可以用 `std::atomic<float>`，本方案采用 `std::atomic<float>` 以消除任何疑虑）。

**13.4.6 指针高亮圈**

对应 DESIGN.md §14.8 预见性评估里标出的待决点：**只在预览/录制画面中叠加显示，不改变视频像素内容的采集方式**——具体做法是在 `FrameGrabber::Grab()` 抓取到的原始帧基础上，**由调用方（`RecordController` 的 grabber 线程回调）在帧缓冲区上用 CPU 端简单像素混合画一个半透明圆环**（圆心为 `GetCursorPos()` 相对选区的局部坐标，半径固定 DIP 值按 DPI 换算）。这样能确保"录制画面里真的看得到指针高亮圈"（用户在 demo 反馈里明确是希望视频里可见，而非仅预览可见）。

```cpp
// record/PointerHighlight.h（新增，纯函数，便于单测）
// 在 BGRA32 缓冲区（stride = w*4）的 (cx, cy) 处画一个半径 radius、透明度 alpha 的圆环
void DrawPointerRing(uint8_t* bgra, int w, int h, int stride, int cx, int cy, int radius, float alpha);
```

调用位置：`RecordController::GrabLoop()` 在 `FrameGrabber::Grab()` 成功后、送入编码队列前，若 `pointerHighlight_` 为真，先用 `GetCursorPos()` + 选区偏移算出局部坐标，越界（光标不在选区内）则跳过绘制，否则调用 `DrawPointerRing`。该函数为纯像素操作，不引入新的系统 API 依赖，性能影响可控（每帧一次，O(radius²) 像素遍历，radius 建议 ≤ 20px）。

### 13.5 错误处理与容错

| 场景 | 处理 |
|---|---|
| 齿轮浮层创建失败（`CreateWindowExW` 返回空） | 记录 `log::ErrorW`，`ToggleSettingsPopover()` 静默失败，待录制控制条功能不受影响（用户仍可直接点"开始录制"用默认值） |
| 开始录制时校验失败（路径/文件名不合法） | 不弹错误对话框，展开/定位设置浮层到出错字段，输入框标红，不产生文件、不切换状态（见 13.4.2 `OnArmedStart`） |
| 浮层打开期间选区被拖动/缩放出屏幕边界 | `MoveNear()` 与 `RecordControlBar::MoveTo()` 同样调用 `PlacePopoverNear` 做屏幕边界夹取，不允许浮层超出工作区 |
| 音频采集失败（设备缺失/占用/权限） | 不变，沿用现有 `AudioCapture::Open` 失败路径；`onAudioLevel` 回调在采集失败时不会被调用，电平条保持在 0（最低高度），不额外报错 |
| 指针高亮叠加时光标恰好在选区边界抖动 | `DrawPointerRing` 内部做边界裁剪（clip 到 `[0,w)×[0,h)`），不访问越界内存 |

### 13.6 日志

沿用项目现有 `log::InfoW`/`log::WarnW`/`log::ErrorW` 中文日志约定，新增关键节点：
- 齿轮浮层打开/关闭："录制设置浮层已展开"/"录制设置浮层已收起"；
- 开始录制时的兜底校验触发："录制设置校验未通过，已自动展开浮层并定位到字段：<dir|fileName>"；
- 指针高亮开关状态随 `EnterRecordArmed`/`OnArmedStart` 一并记录到现有的"录制设置已确认"日志行（格式延续 13.4.1 附近已有的 `保存位置=...；画质=...；声音=...` 风格，追加 `；指针高亮=开启|关闭`）。

### 13.7 兼容性与清理说明

- `RecordSettingsDialog.h/.cpp` 本轮**不从仓库删除**，仅不再被调用——原因：避免一次性改动范围过大导致单测大面积失败（现有 doctest/TRAE 用例中可能存在针对该对话框校验函数的直接覆盖，需要先确认后再决定去留）；在详细编码阶段的验收环节，若确认无用例依赖其编译产物，再按用户确认决定是否物理删除文件（属于"删除文件前逐一确认"的约定范畴，留到实施阶段 Step 5 再处理，不在本文档预先做删除决定）。
- `settings::Settings::recordHotkey` 字段、`Validate::Field::RecordHotkey`、`HotkeyEdit` 控件均已存在，本轮只是在 `SettingsDialog.cpp` 里新增一行 UI 绑定，不改动这些底层已验证的校验逻辑。
- `RecordOptions` 新增字段 `pointerHighlight` 默认值为 `false`，旧版本 `settings.json` 没有持久化该字段（本轮设计浮层草稿不落盘，见 DESIGN.md §14.7 待确认点 1），因此不涉及配置文件迁移兼容问题。

### 13.8 测试计划

| 用例编号 | 覆盖点 | 预期结果 |
|---|---|---|
| R23 | `DefaultToolbar()` 项数与顺序 | 返回恰好 15 项，不含 `ToolId::Record`；现有 R-系列对其余 15 项下标的断言保持不变（回归） |
| R24 | `DefaultFileName()` 格式 | 匹配正则 `SnapLite_\d{8}_\d{6}\.mp4`，长度固定 28 字符 |
| R25 | `PlacePopoverNear()`：首选下方 | 下方空间足够时，浮层左上角 = 锚点矩形左下角 + 固定间距 |
| R26 | `PlacePopoverNear()`：下方不足转上方 | 下方空间不足、上方足够时，浮层出现在锚点上方 |
| R27 | `PlacePopoverNear()`：左右边界夹取 | 浮层横坐标被夹取在工作区 `[work.x, work.Right()-popoverW]` 内 |
| R28 | `ComputeRms()`：静音输入 | 全零 PCM 样本返回 0.0 |
| R29 | `ComputeRms()`：满幅方波 | 已知幅值样本返回的 RMS 在理论值 ±1% 误差内 |
| R30 | `ComputeRms()`：空输入 | `frameCount<=0` 返回 0.0，不崩溃 |
| R31 | `DrawPointerRing()`：越界裁剪 | 圆心在缓冲区边缘（例如 `cx=0, cy=0`）时不访问越界内存（用 ASan 或边界断言覆盖） |
| R32 | `DrawPointerRing()`：正常绘制 | 圆心居中时，输出缓冲区中心像素 Alpha 通道发生预期变化，边缘像素不受影响 |
| T-REC-12 | `RecordOptions.pointerHighlight` 默认值与序列化兼容 | 新建 `RecordOptions` 默认 `pointerHighlight=false`；旧 `settings.json`（无该字段对应持久化）加载不受影响（因为该字段本轮不持久化，见 13.7） |
| T-REC-13 | `RecordControlBar::CreateReady` 三按钮布局 | 齿轮按钮矩形与"开始录制"矩形不重叠，整体宽度 = 旧宽度 + 齿轮按钮宽度 + 1 个 gap |

**人工验收清单（Windows 端，对应 DESIGN.md §14 的交互变化）**：
1. 打开应用，确认"立即截图"工具栏恢复为 15 项，不再含录制图标/入口。
2. 热键 `Ctrl+Shift+R` 触发录制：直接进入全屏遮罩框选，没有弹出任何对话框。
3. 框选完成进入待录制：默认情况下不点齿轮，直接点"开始录制"，能正常开始录制并生成文件（验证"默认参数可直接开录"）。
4. 待录制状态点击齿轮：浮层紧贴控制条展开，不加遮罩、选区仍可拖动/缩放；调整保存位置/文件名/画质/声音/指针高亮，改动无需"确定"即生效；再点齿轮或点浮层外部能正常收起。
5. 待录制状态下，故意把保存位置改成非法值（如清空），收起浮层后直接点"开始录制"：浮层应自动重新展开并定位到出错字段，且不产生文件。
6. 开启声音后开始录制：录制中控制条出现随真实音量跳动的电平条；关闭声音时该区域不显示、不留空位。
7. 开启指针高亮后录制一段，移动鼠标经过选区：停止后生成的视频文件中应能看到指针周围的高亮圈（非仅预览可见）。
8. 打开主设置对话框：新增的"录制"快捷键一行可见、可编辑；设置成与截图快捷键相同的组合键时应被阻止保存并给出提示。
9. 托盘菜单"录制区域"功能与热键一致，行为正确。
10. 多显示器、高 DPI（125%/150%）环境下，齿轮浮层与待录制控制条均不越界、不重叠选区。

### 13.9 开发任务拆分

1. **阶段 0（环境 + 最小验证）**：确认本轮改动涉及的文件均可在现有 WSL2 + MinGW-w64 环境正常编译（先只做 `DefaultToolbar()` 去掉 `Record` 项 + 对应单测调整，验证编译链路不受影响）。
2. **阶段 1（入口分离）**：`ui/Toolbar.cpp` 去掉录制图标；`OverlayWindow` 删除 `RequestRecordSettings()` 及相关分支；`App::StartRecord()` 改为直接默认值进入框选。配套单测 R23 及回归既有 R 系列。
3. **阶段 2（设置浮层）**：新增 `RecordSettingsPopover`、`PlacePopoverNear`、`DefaultFileName()`；`RecordControlBar::CreateReady` 新增齿轮按钮与回调；`OverlayWindow::EnterRecordArmed`/`ToggleSettingsPopover`/`OnArmedStart` 串联。配套单测 R24–R27、T-REC-13。
4. **阶段 3（音量电平条 + 指针高亮）**：`AudioLevel.h`/`ComputeRms`、`RecordController::onAudioLevel`、`RecordControlBar::SetAudioLevel`/电平条绘制；`PointerHighlight.h`/`DrawPointerRing`、`RecordController::GrabLoop` 接入。配套单测 R28–R32、T-REC-12。
5. **阶段 4（主设置页）**：`SettingsDialog.cpp` 新增录制快捷键编辑行，回归冲突检测用例。
6. **阶段 5（整体联调与人工验收）**：按 13.8 人工验收清单逐项核对，回归全部既有用例，更新版本号与全套文档。

---

## 14. v1.0.7 审查整改记录（已落地）

- **数据安全**：新增 `record::ValidateRecordTarget(dir, fileName)`（`RecordOptions.h/.cpp`）做语法 + 目标文件存在性检查；`RecordSettingsPopover::ApplyValidation` 实时校验并标红，`FocusFirstError` 聚焦文件名，`OverlayWindow::EnterRecordArmed` 开始前兜底拦截，`RecordController::Start` 在任何线程 / 文件创建前再次拒绝。彻底避免覆盖同名已有视频及启动失败路径误删已有文件。
- **并发**：`RecordController::onAudioLevel` 回调移除，改为 `std::atomic<float> audioLevel_` + `GetAudioLevel()`；`CaptureSession` UI 轮询循环调用 `bar.SetAudioLevel()`，`RecordControlBar::SetAudioLevel` 仅在 UI 线程执行。
- **浮层**：`OverlayWindow::OnMouseDown` 在待录制状态若 `settingsPopover_` 存在，无论点击选区内外都先收起并返回；`RecordSettingsPopover` 处理 `VK_ESCAPE` 时 `PostMessage(owner_, WM_KEYDOWN, VK_ESCAPE)`；`Reposition` 检测 DPI 变化时调用 `RecreateFonts()` + `LayoutControls()` 后重新定位。
- **网络**：`HttpApiEngine.cpp` 响应上限 16 MB + 总时长 120 秒；`TessdataManager.cpp` 下载上限 64 MB + 总时长 10 分钟 + Content-Length 上限校验 + `IsValidTraineddata` 上限校验。仍保留的已知限制：tessdata 首选第三方加速镜像未做 SHA-256 固定校验；`http://` OCR 仍由用户显式选择。
- **校验**：`ValidateSettings` / `Settings::Load` 重复热键按 `ParseHotkey().def.mods/vk` 语义判断。
- **清理**：`CMakeLists.txt` 移除旧 `RecordSettingsDialog.cpp` 编译；删除 `CaptureSession::Run` 不可达的 `EndReason::Record` 分支；删除 `App::recordDialogOpen_`；`RecordControlBar` 三处 `SetWindowRgn` 失败释放 HRGN；`ApplyCaptureExclusion` 补编译警告抑制。
- **测试**：doctest `R30/R31/U16` 新增（目标存在拦截、快捷键语义重复、设置加载回退），实测 **148 / 148 用例、1316 / 1316 断言**，`--selftest` 通过；产物与哈希见 `doc/TEST.md` §11.1。
- **未纳入本轮的安全加固**（需后续确认）：tessdata 官方 SHA-256 清单固定校验、非本机 `http://` 强制 HTTPS 或风险提示、录制初始化异步化（`Open` 永久阻塞时避免 `join` 卡住 UI）。

---

## 15. v1.0.8 浮层崩溃修复与验收（已落地）

- **修改点**：
  - `src/record/RecordSettingsPopover.h` / `.cpp`：`EditSubclassProc` 末尾两参数由 `(DWORD_PTR refData, UINT_PTR subclassId)` 修正为系统 `SUBCLASSPROC` 顺序 `(UINT_PTR subclassId, DWORD_PTR refData)`，`RemoveWindowSubclass` 传入正确 `subclassId`；
  - `src/record/RecordSettingsPopover.cpp`：`width_ = S(380)` 改为 `S(440)`，解决「指针高亮」说明、目标文件已存在错误提示、画质档位下拉、文件名输入框的文字截断。
- **验证**：doctest 148/148 用例、1316/1316 断言；TRAE 508/508 用例、62,402/62,402 断言；`--selftest` 通过；版本资源 `1.0.8` / `SnapLite_v1.0.8.exe`。实机按 `doc/TEST.md` 11.2 逐项验收，证据与结果见 `doc/TEST.md` 第十一节 11.2 与 `doc/PROJECT_STATE.md` 踩坑表。
- **注意事项**：同类 Win32 回调（`SUBCLASSPROC`、`WNDPROC`、`HOOKPROC`）末尾指针长度参数编译器不会报类型错误，后续新增子类化代码需逐参数对照系统声明并做聚焦 / 重绘路径实测。

---
