# SnapLite 项目状态 / 交接文档（PROJECT_STATE.md）

> 本机 macOS 工作副本 · 2026-12-28 · 依据 `doc/DESIGN.md`、`doc/PROJECT.md`、`prototype/record-demo.html` 流程推进
> 本文件自 2026-12-28 起随 `feature/record-v103` 分支分发，供公司 Windows 端排错；此前被项目 `.gitignore` 排除、只留本机。

## 一、当前版本与工作模式

- 基线：tag `v1.0.2`（完整克隆，main 分支）；目标版本 **v1.0.3**（`CMakeLists.txt` 已升，为唯一来源）。
- 四阶段流程已全部确认：① 商议需求 → ② DESIGN.md → ③ 界面 demo → ④ PROJECT.md；当前进入编码实现。
- 交付路径 C：本机 macOS 不构建、不运行、不测试 Windows 程序；用户在公司 Windows 机器拉取后编译与验收。
- 同步方式（用户 2026-12-28 决定）：Mac 改码 → 一轮一个中文提交 → push 到**独立分支 `feature/record-v103`** → 公司 Windows 切该分支拉取编译；**验收期间远端 `main` 与 Release 保持 v1.0.2 不变**，验收满意经用户拍板后才合并 main + 打 `v1.0.3` tag；不满意则零回滚成本。
- 本地还原点分支 `backup/before-v103` 指向 `b09bf34`（push 前状态），需要时 `git reset --hard backup/before-v103` 即可回到那一刻；本地 `main` 已与 `origin/main` 对齐到 v1.0.2，避免误推把录屏带上主干。
- 2026-12-28 作者改写：本机全局 git 身份设为 `mylxnet <mylxnet@qq.com>`；功能分支 4 个提交的 author/committer 由 `admin <admin@admindeMac-mini.local>` 改写为上述身份，并以 `--force-with-lease` 强推 `feature/record-v103`（`064fce8` → `6dab10d`），`main` 仍为 `31342d2`（v1.0.2）。旧提交链留在 `refs/original/refs/heads/feature/record-v103`（`064fce8`）。下文出现的 `bbbbad6` / `89eda50` / `b09bf34` / `064fce8` 均为改写前历史 hash，改写后依次对应 `e0120b7` / `0813871` / `3deb25d` / `6dab10d`。
- 约定约束：推送/建 tag/发 Release 前先说明内容再执行，不擅自 push；二进制不入 git；署名 `by Mr lin`。

## 二、已完成（第 1 步：基础能力）

| 文件 | 改动 |
|---|---|
| `CMakeLists.txt` | 版本 `1.0.3`；主程序与测试目标追加 `mfplat / mfreadwrite / mfuuid` 系统库；测试目标追加 `test/test_record.cpp` |
| `src/settings/Settings.h/.cpp` | 新增 `RecordHotkey` / `RecordFps` / `RecordBitrateMbps` 三键，默认值与单字段回退校验，兼容 v1.0.2 旧配置，原子写不变 |
| `src/settings/Validate.h/.cpp` | 新增 `Field::RecordHotkey` 与 `IsValidRecordFps`，校验录制热键解析/冲突与帧率四档 |
| `src/util/SaveDialog.h/.cpp` | 新增 `ISaveDialog::ShowVideo`、`DefaultVideoSaveName`、`DefaultVideoSaveFolder`、`SetVideosDirForTest`；`SaveDialogImpl` 重构为 `ShowCommon` 共用图片/视频两种 COM 样板 |
| `src/app/TrayIcon.cpp` | 托盘 tip 由硬编码 `v1.0.2` 改为读 `version.h`，杜绝版本漂移 |
| `scripts/build.sh`、`package.sh`、`test.sh` | 产物名升 `v1.0.3` |
| `test/test_record.cpp` | R1–R7 共 7 个纯逻辑用例（文件名、目录、设置兼容、校验） |
| `doc/TEST.md` | 追加第七节 v1.0.3 录制测试计划与 Windows 端验收清单 |

### 第 2 步已完成（核心链路）

| 文件 | 改动 |
|---|---|
| `src/record/RecordMath.h`（新增） | 平台无关纯逻辑：偶数对齐、帧时间戳/时长、自动码率、有界队列模板、状态机转移表、计时文本；不 include Windows/MF 头，供两个测试工程直接覆盖 |
| `src/record/FrameGrabber.h/.cpp`（新增） | PImpl 持有 GDI 句柄，构造时一次建 DIB 全程复用；`Grab` 用 `BitBlt(SRCCOPY\|CAPTUREBLT)` 取选区、Alpha 补 `0xFF`；析构严格逆序释放 |
| `src/record/VideoEncoder.h/.cpp`（新增） | MF Sink Writer 封装：MTA COM + `MFStartup`、输入 RGB32（`MF_MT_DEFAULT_STRIDE` 为正）/ 输出 H.264、`AddStream`、`BeginWriting`、`WriteSample`、`Finalize` / `Abort`、COM RAII、非空文件校验、N/KN 中文提示 |
| `src/record/RecordController.h/.cpp`（新增） | 状态机 + 双 `std::jthread`：3 帧有界队列、暂停跳过抓取、按 `written_` 连续时间戳、严格关闭顺序、放弃删文件、失败保留现场、`WaitUntilFinished()`、`WasDiscarded()` |
| `src/capture/ScreenShot.h/.cpp` | 新增 `ToVirtualScreenLocal` 纯函数与 `IScreenSource::CaptureRect` / `GdiScreenSource::CaptureRect`（严格逆序释放 GDI） |
| `CMakeLists.txt` | CORE 追加 `FrameGrabber.cpp` / `RecordController.cpp`；主程序与测试目标追加 `VideoEncoder.cpp`；`RecordControlBar.cpp` 留到第 3 步才登记 |
| `test/test_record.cpp` | 追加 R8–R15 共 8 个纯逻辑用例（对齐、坐标换算、时间戳、队列、状态机、码率、计时、配置闭环） |
| `test_trae/test_trae_record.cpp`（新增） | TRAE 独立复核 T-REC-01..06，用 `__has_include` 保护，只依赖纯逻辑头，无需链接 MF |

### 第 3 步已完成（入口与窗口接入）

| 文件 | 改动 |
|---|---|
| `src/ui/Toolbar.h/.cpp`、`ToolbarView.cpp` | **只新增** `ToolId::Record`、`RecordToolbar()`（开始录制 / 取消两项）与一条摄像机图标；`DefaultToolbar` 的 15 项与既有图标表不变 |
| `src/capture/OverlayWindow.h/.cpp` | 构造末尾增 `recordMode=false`；`EndReason::Record`；录制模式精简工具栏、专属顶部提示、隐藏属性栏；Enter / 双击 / 录制按钮 → `Finish(Record)`，禁用 Ctrl+C / Ctrl+S |
| `src/capture/CaptureSession.h/.cpp` | `Result::Recorded/RecordFailed`；新增 `IRecordControl` 与 `RunRecord`；共享串行锁、遮罩析构后另存为、局部→绝对坐标换算、控制条消息循环、结果判定与 WM_QUIT 补发 |
| `src/record/RecordControlBar.h/.cpp`（新增） | 悬浮控制条：`WDA_EXCLUDEFROMCAPTURE` 反自录（不可用时降级移出选区并提示）、DPI 缩放、`PlaceToolbar` 定位与负坐标换算、拖动、计时/暂停/停止/放弃、收尾不确定态进度条、`by Mr lin · SnapLite v1.0.3` |
| `CMakeLists.txt`、`test_trae/CMakeLists.txt` | 登记 `RecordControlBar.cpp`；测试目标加 `comctl32`；TRAE 工程 GLOB `src/record/*.cpp` 并链接 MF 系统库 |
| `src/app/App.h/.cpp` | 第二 `HotkeyService`（id=2）、`RegisterRecordHotkey` 冲突检测、`WM_HOTKEY`/`WM_COMMAND` 分发、`StartRecord()` 气泡、设置录入期间暂停双热键、设置保存后重注册录制热键 |
| `src/app/TrayIcon.h/.cpp` | `kCmdRecord` 与托盘「录制区域」菜单项 |

### 第 4 步已完成（版本与发布文档同步）

| 文件 | 改动 |
|---|---|
| `README.md` | 徽章 / 产物名 / 构建命令升 `v1.0.3`；中英双语补区域录制说明、录制步骤、技术栈 MF 行、结构树 `src/record/`、隐私与默认视频目录、常用操作与排障；结构树补 `doc/DEPLOY.md` |
| `CHANGELOG.md` | 速览表与详细日志新增 `v1.0.3`（2026-12-28）新增 / 优化 / 调整分项与「macOS 产码、Windows 端验收」说明；下次开发计划补录制音频、WGC、设置窗口录制控件 |
| `doc/TEST.md` | 头部升 v1.0.3 并注明第二至六节为历史实测；第七节补第 3 步说明、DEPLOY 链接与「发布前检查回填」表（用例数、SHA256、DLL、版本资源待 Windows 端回填） |
| `doc/DEPLOY.md`（新增，**可提交**） | 公司 Windows 端 WSL2 + MinGW-w64 + vcpkg 环境搭建、国内镜像源、获取代码、build/test/package 与 TRAE 命令、MF 系统库与 MinGW 兼容注意、12 项验收入口、发布规则与常见问题 |
| `scripts/build.sh`、`package.sh`、`test.sh` | 第 1 步已升 `v1.0.3`，第 4 步复核产物名一致；`vcpkg.json` 仍固定 `1.0.0` 不动 |

## 三、待办（按 `doc/PROJECT.md` 第 8 节顺序）

1. **已按用户确认执行方案 A**：4 个中文提交推到 `feature/record-v103`（作者改写后为 `e0120b7` / `0813871` / `3deb25d` / `6dab10d`），`doc/DEPLOY.md` 与 `doc/TEST.md` 补充分支拉取与合并流程；远端 `main` 保持 v1.0.2。后续回修仍按「一轮一提交」push 该分支，推送前先说明内容。
2. 公司 Windows 端按 `doc/DEPLOY.md` 编译、跑 doctest / TRAE / `--selftest`，执行 `doc/TEST.md` 第七节 12 项人工验收并回填发布前检查表。
3. 验收通过后按约定打 `v1.0.3` tag 与 Release（附件 ASCII 名 + SHA256）。
4. 可选补项：`SettingsDialog.cpp` 尚未暴露「录制热键 / 帧率 / 码率」三个控件（`PROJECT.md` §3.5 有此规划）。当前三个字段由 `settings.json` 生效，设置保存时原样保留，默认值 `Ctrl+Shift+R` / 30 / 自动可用。
5. 每步完成后核对 `git status`、版本号三处一致，提交信息中文，提交前逐一确认。

## 四、架构决策（留档）

- 编码后端选 **Media Foundation Sink Writer（H.264/MP4）**：零第三方依赖、只链系统库，保持单文件与 MIT 可商用定位。
- 录制入口选独立热键 `Ctrl+Shift+R` + 托盘菜单，原截图工具栏 15 项不变。
- 选区沿用虚拟屏物理像素坐标；`BitBlt` 直接使用屏幕 DC 源坐标，支持多显示器负坐标。
- **坐标系显式区分**：`OverlayWindow::Selection()` 是整屏位图局部坐标（`screen_ = {0,0,vs.bounds.w,h}`）；`FrameGrabber`/`CaptureRect` 的 region 是屏幕 DC 绝对坐标（可为负）。`ToVirtualScreenLocal` 负责绝对→局部，第 3 步接入时用 `vs.bounds.x/y` 反向换算。
- **关闭顺序的落地形式**：不在主线程 `join`（会卡住控制条与 Finalize 进度条），改由 `RequestStop` 置 `Stopping` 标志、`grabber` 退出后置 `grabberDone_`，`encoder` 排空队列后自行 `Finalize` 并置终态；语义顺序仍是「grabber 先停 → 队列排空 → Finalize」。`stop_token` 仅作紧急停止/析构兜底。
- 抓帧与编码解耦，3 帧有界队列丢最旧帧；时间戳按已写入帧序号递增，暂停不跳号。
- 选区确认后先销毁遮罩再开录；控制条用 `WDA_EXCLUDEFROMCAPTURE` 防自录。
- 视频另存为放在录制开始前，默认系统「视频」文件夹，不记忆旧路径。
- `ISaveDialog` 用新增 `ShowVideo` 扩展，不动 `ImageFormat`，避免波及既有图片编码链路。
- 录制入口用独立热键（`Ctrl+Shift+R`，id=2）与托盘「录制区域」；设置窗口录入快捷键时两个 `HotkeyService` 一起暂停，保存后按「不得与截图热键相同」规则重注册。
- `RunRecord` 用 `IRecordControl` 抽象另存为与状态通知，便于单测注入假实现；主线程只跑控制条消息循环与 50ms 计时刷新，编码全在后台线程。
- 控制条定位先在截图局部坐标系用 `PlaceToolbar` 算，再加 `SM_X/YVIRTUALSCREEN` 转屏幕绝对坐标；反自录不可用时降级为「选区外定位 + 明确提示」。

## 五、已知限制

- 不录音频、不做鼠标高亮、不引入 FFmpeg/WGC、不自动安装 N/KN 媒体功能包。
- 本机无法验证 MF 管线、stride 方向、H.264 MFT 可用性与界面交互，需公司 Windows 端验收。
- 按用户 2026-12-28 决定，`doc/DESIGN.md`、`doc/PROJECT.md`、本文件已随 `feature/record-v103` 分发，公司端 clone 后可读并据以排错；公司端可见 README / CHANGELOG / TEST / **DEPLOY** / **COMPANY_GUIDE（公司端操作总清单）** / **DESIGN / PROJECT / PROJECT_STATE** / 源码与原型。`doc/tasks/` 下的临时任务清单仍只留本机。
- 设置对话框暂未提供录制热键 / 帧率 / 码率的编辑控件，需直接改 `settings.json`（键名 `RecordHotkey` / `RecordFps` / `RecordBitrateMbps`）。
- 控制条收尾阶段用 `PBS_MARQUEE` 不确定态进度条而非百分比：`Finalize` 期间无真实可测进度，不伪造数字。

## 六、踩坑记录（现象—根因—修复—教训）

| 现象 | 根因 | 修复 | 教训 |
|---|---|---|---|
| 克隆后 `doc/DESIGN.md`、`doc/PROJECT.md` 不出现在 `git status` | 原项目 `.gitignore` 把这两份列为「开发过程文档（只留本机，不上传）」 | 先保留本地文档不动 `.gitignore`；2026-12-28 用户为方便公司端排错，决定移除排除并连同 `PROJECT_STATE.md` 一起随 `feature/record-v103` 分发 | 接手既有仓库先读 `.gitignore`，别假定文档会随提交同步；是否分发由用户拍板 |
| 既有 `SaveDialog::Show` 硬编码 PNG/JPG 类型与图片\截图目录，视频模式无法复用 | 原实现只为图片另存为设计 | 抽出 `ShowCommon(owner, defaultName, image, path, chosenType)`，两种模式共用 COM 样板与「不记忆上次目录」策略 | 扩展保存对话框时保持 `ClearClientData` 与 `SetFolder` 策略集中在一处 |
| `MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS` 在 MinGW-w64 交叉工具链可能未导出 | 该 GUID 由 MSVC SDK 的 `mfuuid` 提供，MinGW 头不保证有声明 | `#if !defined(__MINGW32__) && !defined(__MINGW64__)` 条件启用硬件 MFT；交叉编译走 Sink Writer 默认软件 MFT 路径并记日志 | 依赖 Windows SDK 细节时先做编译期能力判断，不要让「可选优化」变成「编译失败」 |
| 遮罩选区与 `BitBlt` 源坐标看似都是「物理像素」却可能差 `vs.bounds.x/y` | 前者是截图位图局部坐标，后者是屏幕 DC 绝对坐标；单显示器时两者恰好相同，容易漏测 | 用 `ToVirtualScreenLocal` 显式定义换算，第 3 步接入时反向加回 `vs.bounds` | 多显示器负坐标场景必须把坐标系写进文档与单测，不能靠「恰好一致」 |
| 主线程若直接 `join` encoder 会卡住控制条与 Finalize 进度 | `Finalize` 在大视频上可能耗时数百毫秒到数秒 | 改为标志位驱动的两阶段收尾 + `WaitUntilFinished()` 由会话层等待 | 线程边界「主线程不得同步等待编码」要靠状态机落地，不是只写在文档里 |
| N/KN 版缺 H.264 MFT 的错误码常量依赖 `mferror.h` | MinGW-w64 不保证提供该头 | 在 `SetInputMediaType` / `BeginWriting` 两步统一给中文可操作提示并保留原始 HRESULT，不硬编码未核实的常量值 | 不确定的系统常量宁可泛化提示 + 记录原值，也不要猜数值 |
| `PROJECT.md` §4.2 第 4 步把 `AddStream` 写成传 `inputType` | MF Sink Writer 的 `AddStream(pTargetMediaType, ...)` 接收的是**输出**媒体类型；原稿顺序笔误 | 实现改为「输入/输出类型都建好 → `AddStream(outputType)` → `SetInputMediaType(inputType)` → `BeginWriting`」，并回填 `PROJECT.md` 第 4 步修正说明 | 写 MF 管线先核官方 API 参数语义，不能照搬设计稿里的步骤名 |
| 控制条若直接把局部坐标当屏幕绝对坐标设窗口位置，多显示器负坐标下会错位 | 遮罩选区与控制条布局都在截图局部坐标系，而 `SetWindowPos` 用屏幕绝对坐标 | 布局用局部 work 区域算，最后统一加 `SM_X/YVIRTUALSCREEN`；同样规则也用于 `FrameGrabber` 的绝对选区 | 一套界面里两种坐标系必须显式换算，不能靠单显示器凑巧一致 |
| TRAE 独立复核工程原本不 GLOB `src/record/` | `CaptureSession.cpp` 已引用 record 层，独立工程只编 capture 目录会缺符号 | 追加 `RECORD_SOURCES` GLOB 与 `mfplat/mfreadwrite/mfuuid` 链接，测试目标补 `comctl32` | 新增源码目录要同步检查所有构建目标（主程序 / 主测试 / 独立复核） |

## 七、构建与发布命令（Windows 端执行）

```bash
bash scripts/build.sh        # CMake 配置 + MinGW-w64 Release 编译，中间产物在 ~/build/quickocr
bash scripts/package.sh       # dist/SnapLite_v1.0.3.exe 与 _portable.zip
bash scripts/test.sh          # doctest + --selftest
```

公司端完整环境搭建、命令顺序、验收入口与常见问题见 `doc/DEPLOY.md`（可提交，会随 push 到公司端）。
推送/建 tag/发 Release 前先说明内容，等用户确认再执行。
