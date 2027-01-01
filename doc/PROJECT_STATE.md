# SnapLite 项目状态 / 交接文档（PROJECT_STATE.md）

> 当前版本 **v1.0.8**（已发布） · 2027-01-02 · 依据 `doc/DESIGN.md`、`doc/PROJECT.md`、`prototype/record-demo.html` / `prototype/record-entry-demo.html` 流程推进
> 本文件已随 `main` 与 `feature/record-v103` 分发，供公司 Windows 端排错；此前被项目 `.gitignore` 排除、只留本机。

## 一、当前版本与工作模式

- 当前版本：**v1.0.8**（`CMakeLists.txt` 为唯一版本号来源，已同步 `test_trae/CMakeLists.txt`、manifest、`.rc` 产物名、脚本与全套文档）。
- 2027-01-02 v1.0.8：修复 v1.0.7 录制设置浮层聚焦输入框时的 `0xC0000005` 崩溃（`EditSubclassProc` 末尾两参数写反，`self = uIdSubclass = 1`，`WM_NCPAINT` 调 `S(2)` 读 `0x25`）；浮层宽度 380 → 440 修复指针高亮说明 / 错误提示 / 画质下拉 / 文件名截断。按 `doc/TEST.md` 11.2 完成实机验收并通过：工具栏 15 项、热键与托盘入口、浮层交互与 ESC、目标文件拦截（不崩溃、不覆盖、聚焦文件名）、系统声音 / 麦克风 / 混合 / 关闭声音四种录制与音画同步、暂停恢复、指针高亮入画、防自录、主设置录制快捷键修改 / 重复拦截 / `settings.json` 语义重复启动回退。自动测试 doctest 148/148（1316 断言）、TRAE 508/508（62,402 断言）、`--selftest` 通过；产物 `SnapLite_v1.0.8.exe` 9,540,608 字节 SHA256 `e4176926da081ca19eb518d932105c894b6b962a437318042638139d85992ba6`，`SnapLite_v1.0.8_portable.zip` 8,014,947 字节 SHA256 `9acc6b364c63e585959fe1305b804632c3ec512738ba32b3ec0afb58f624c8d6`。**已提交并推送**：提交 `6806d86` → 已快进合并到 `main` 并推送，注释 tag `v1.0.8` 已推送，GitHub Release `v1.0.8` 已发布（https://github.com/mylxnet/SnapLite/releases/tag/v1.0.8 ，附件 `SnapLite_v1.0.8.exe` / `SnapLite_v1.0.8_portable.zip`，GitHub 返回 SHA256 与本地一致）。验收后在托盘保留运行的 v1.0.8 实例（PID 13232，原配置已恢复）。
- 2027-01-02 v1.0.7 已完成录制入口分离、设置浮层、指针高亮、音量电平条、主设置录制快捷键，以及全项目审查提出的数据安全 / 并发 / 浮层交互 / DPI / 网络边界 / 语义校验 / 警告清理整改；验收中发现的浮层崩溃与截断已由 v1.0.8 修复。历史产物：`SnapLite_v1.0.7.exe` 9,540,608 字节 SHA256 `0fd5b4f93e19740735b5e9163db882c47e42d39dda5e0746a9d83b332299b3ef`；`SnapLite_v1.0.7_portable.zip` 8,014,942 字节 SHA256 `da1e552146aeec6ee6139d26540b31a8890af4129b7520468915a75f9741698e`。
- 发布状态（2027-01-02）：`main`、`origin/main`、`feature/record-v103`、`origin/feature/record-v103` 均在 `6806d86`；tag `v1.0.8` 与 GitHub Release `v1.0.8` 已发布。历史基线 tag `v1.0.2` 及此前 Release 保持不变。
- 四阶段流程已全部确认：① 商议需求 → ② DESIGN.md → ③ 界面 demo → ④ PROJECT.md；v1.0.8 已完成实现、验收与发布。
- 交付路径 C：本机 macOS 不构建、不运行、不测试 Windows 程序；用户在公司 Windows 机器拉取后编译与验收。
- 同步方式（用户 2026-12-28 决定）：功能开发在**独立分支 `feature/record-v103`** 推进，一轮一个中文提交；验收期间远端 `main` 与 Release 保持 v1.0.2 不变。2027-01-02 验收通过并发布 v1.0.8，已快进合并 `main` 并打 `v1.0.8` tag。
- 历史还原点：`backup/before-v103` 曾指向 `b09bf34`（push 前状态）；2027-01-02 发布后当前本地仅保留 `main` 与 `feature/record-v103`，均在 `6806d86`（v1.0.2 历史仍可由 tag `v1.0.2` 找回）。
- 2026-12-28 作者改写：本机全局 git 身份设为 `mylxnet <mylxnet@qq.com>`；功能分支 4 个提交的 author/committer 由 `admin <admin@admindeMac-mini.local>` 改写为上述身份，并以 `--force-with-lease` 强推 `feature/record-v103`（`064fce8` → `6dab10d`），当时 `main` 为 `31342d2`（v1.0.2），2027-01-02 已合并至 `6806d86`。旧提交链留在 `refs/original/refs/heads/feature/record-v103`（`064fce8`）。下文出现的 `bbbbad6` / `89eda50` / `b09bf34` / `064fce8` 均为改写前历史 hash，改写后依次对应 `e0120b7` / `0813871` / `3deb25d` / `6dab10d`。
- 约定约束：推送/建 tag/发 Release 前先说明内容再执行，不擅自 push；二进制不入 git；署名 `by Mr lin`。
- **2027-01-02 v1.0.7 改动（已随 6806d86 提交）**：录制入口与截图工具栏分离（`DefaultToolbar()` 恢复 15 项，删除 `RequestRecordSettings` 工具栏流程）；`App::StartRecord` 用默认选项直接框选，松开即进入待录制；`RecordControlBar::CreateReady` 新增齿轮按钮，点齿轮/再次点或点击遮罩任意处收起；新增非模态 `RecordSettingsPopover`（路径 / 浏览、文件名 / 重新生成、画质、声音开关与来源、指针高亮，改动即时写 `recordConfig_`，不记忆）；录制中控制条新增 5 根音量电平条；`RecordController` 增加 `PointerHighlight` 圆环叠加与 `ComputeRms` 电平；`SettingsDialog` 新增录制快捷键编辑行。**全项目审查整改**：① `ValidateRecordTarget()` 拦截已存在目标文件（浮层实时校验 + 开始录制兜底 + 控制器启动前拒绝），避免覆盖 / 误删已有视频；② 音频电平改为 `atomic<float>`，UI 线程 50ms 轮询，不再跨线程操作控制条窗口；③ 浮层打开时点击遮罩任意位置先收起且不误拖选区、浮层内 ESC 投递 owner 取消、跨 DPI 重建字体与布局；④ HTTP OCR 响应上限 16 MB / 120s，tessdata 下载上限 64 MB / 10min + Content-Length 校验；⑤ 重复热键改为语义比较；⑥ 旧 `RecordSettingsDialog` 移出主构建（文件暂留待确认删除）、删除不可达 `CaptureSession::Run` 的 `EndReason::Record` 分支与 `App::recordDialogOpen_`；⑦ `SetWindowRgn` 失败释放 HRGN、`ApplyCaptureExclusion` 抑制 `-Wcast-function-type`。验证：构建零新增警告，doctest **148/148 用例、1316/1316 断言**，TRAE 独立复核 **508/508 用例、62,380/62,380 断言**，`--selftest` 通过；版本资源 `FileVersion=1.0.7`、`ProductVersion=1.0.7`、`OriginalFilename=SnapLite_v1.0.7.exe`；产物 `SnapLite_v1.0.7.exe` 9,540,608 字节 SHA256 `0fd5b4f93e19740735b5e9163db882c47e42d39dda5e0746a9d83b332299b3ef`；`SnapLite_v1.0.7_portable.zip` 8,014,942 字节 SHA256 `da1e552146aeec6ee6139d26540b31a8890af4129b7520468915a75f9741698e`。`tmp/`、`.workbuddy/` 已被 `.gitignore` 忽略；当前未入库项见第八节。遗留限制：录制初始化 `Open` 永久阻塞时超时后仍 `join`；tessdata 未做 SHA-256 固定校验；OCR 仍允许显式 `http://`。
- **2027-01-01 v1.0.6 改动（已随 6806d86 提交）**：修复用户反馈 v1.0.5 实时预览「区域内被放大了」。根因：`OverlayWindow::Draw()` 调用 `DrawBitmap(liveBitmap_, ToRectF(sel), 1.0f, LINEAR, ToRectF(sel))` 时，把选区在屏幕上的局部坐标当成源矩形；但 `liveBitmap_` 已按当前选区裁剪（仅 `sel.w × sel.h`），源矩形越出位图后被 D2D 裁切再拉伸填满目标矩形，表现为画面放大与偏移。修复：源矩形显式改为 `{0, 0, sel.w, sel.h}`，目标矩形保持 `ToRectF(sel)`，实时画面与选区 1:1 对齐；抓屏 / WDA 排除捕获 / 定时器 / 取消恢复冻结 / 待录制跟随逻辑均不变；同步更新注释。验证：`build.sh` 通过（仅 `SettingsDialog.cpp` 既有 `-Wswitch` 警告），doctest **138/138 用例、1205/1205 断言**、TRAE **508/508 用例、62,382/62,382 断言**、`--selftest` 通过；版本资源实测 `FileVersion=1.0.6`、`ProductVersion=1.0.6`、`OriginalFilename=SnapLite_v1.0.6.exe`；产物 `SnapLite_v1.0.6.exe` 9,539,072 字节 SHA256 `37dacadfa171d5a86611f955691610cc3cf76457ea1e720024247948f5bf4abf`；`SnapLite_v1.0.6_portable.zip` 8,013,798 字节 SHA256 `15026052829c74975f489df9cf8249e1c94b37486d7a078c5101d495ee80b696`。界面人工验收待用户确认：本机托盘中仍运行旧版 `SnapLite_v1.0.5`（PID 14980），单实例互斥会唤起旧窗口，未擅自结束用户进程，需用户先退出旧版再打开 v1.0.6。
- **2027-01-01 v1.0.5 改动（已随 6806d86 提交，已由 v1.0.6 修正比例）**：修复用户反馈「点击录制图标的时候，选区内的视频停止了」。`OverlayWindow` 新增选区实时预览：进入录制相关状态（点击工具栏「录制」图标后的设置对话框期间、待录制；以及热键 / 托盘录制模式的框选拖动与待录制）时，对遮罩窗口动态调用 `SetWindowDisplayAffinity(hwnd, 0x11)`（WDA_EXCLUDEFROMCAPTURE）排除屏幕捕获，`kWdaExcludeFromCapture` 常量 + `GetProcAddress` 避免 MinGW 头缺声明；33 ms 定时器（`kLivePreviewTimer=4`，约 30 FPS）按当前选区用 `BitBlt(SRCCOPY|CAPTUREBLT)` 抓真实桌面到复用 32bpp DIB（top-down），补 Alpha 0xFF 后 D2D `CopyFromMemory` 生成 `liveBitmap_`，在 `Draw()` 选区内部覆盖绘制（遮罩之后、标注之前），实现选区实时播放；选区移动/缩放时重建位图跟随；D2D 渲染目标重建后重建实时位图；模态设置对话框期间遮罩定时器与重绘仍正常派发；取消设置停止定时器、恢复 `WDA_NONE` 与冻结截图并保留原选区与绘制图形；`Shutdown` 停止定时器并释放 DIB / 内存 DC / 屏幕 DC / D2D 位图。实测：前置临时 Win32 验证程序确认本机 `WDA+BitBlt` 抓到底层桌面而非红色置顶窗口（已清理）；`build.sh` 编译通过（仅 `SettingsDialog.cpp` 既有 `-Wswitch` 警告），doctest **138/138 用例、1205/1205 断言**、TRAE **508/508 用例、62,382/62,382 断言**、`--selftest` 通过；产物 `SnapLite_v1.0.5.exe` 9,539,072 字节 SHA256 `852f3646019e300ef803e20adc3ae63a64e5fa184fe95d7517981f0c4b144c86`；`SnapLite_v1.0.5_portable.zip` 8,013,808 字节 SHA256 `f2799bd37a7ab41beb45659314887b9176b51cec5bc2d9febf3c66a062118d8e`。界面人工验收待用户确认：本机运行着旧版 `SnapLite_v1.0.4`（PID 15296，单实例互斥会唤起旧窗口），未擅自结束用户进程，需用户先退出旧版再打开 v1.0.5。
- **2027-01-01 v1.0.4 改动（已随 6806d86 提交）**：新增「录制设置」自定义 Win32 对话框（`RecordSettingsDialog`：保存位置 + 浏览、文件名、只读文件格式、画质档位下拉、声音开关 + 声音来源下拉、内联校验、避开选区、绘制图形警告）；新增 `RecordOptions.h` 纯逻辑（档位表、声音来源映射、目录 / 文件名校验、路径拼接、AAC 时间轴 / 混音饱和）；新增 `AudioCapture`（WASAPI 回环 / 麦克风 / 两者混合 → 48 kHz 双声道 16-bit PCM）；`VideoEncoder` 增加 AAC 音频流写入（单 MP4：H.264 + AAC，关闭声音时为静音视频文件）；`RecordController` 增加第三条音频采集线程、音频队列、按活动时间轴补齐采样、暂停丢弃设备旧数据；`OverlayWindow` / `CaptureSession` / `App` 三个入口统一为「设置 → 框选或沿用选区 → 待录制（按钮「开始录制」）→ 开录」，删除视频另存为弹窗；工具栏入口设置对话框避开选区、取消返回原截图选区与标注、确定后待录制忽略绘制图形。验证结果：doctest **138/138 用例、1205/1205 断言**；TRAE **508/508 用例、62,382/62,382 断言**；`--selftest` 通过；临时真实管线程序验证关闭 / 系统声音 / 麦克风 / 两者混合 / 暂停恢复五种场景 MP4 均正常（关闭仅 `avc1`，其余 `avc1+mp4a`，暂停 0.5 s 后音视频时长均 1.167 s）。产物：`SnapLite_v1.0.4.exe` 9,535,488 字节 SHA256 `469fbb23a9a165cde77786e96f99cd83af36d221965a34b36179116c3515be3f`；`SnapLite_v1.0.4_portable.zip` 8,012,401 字节 SHA256 `e3cd822a7922490baa3d7b9e90ab637ffb6dd8082d518dd18ec6de3eecc5ae66`。
- **2026-12-31 公司端补充改动（历史，已包含在 v1.0.4 中）**：修复 feature/record-v103 编译错误（GCC 10 `wait_until` 改 4 参谓词、doctest 拆分 `&&`）、同步版本号残留（`SnapLite.rc` / `app.manifest` / `main.cpp` / `test_trae`），并按用户确认新增截图工具栏最右「录制」按钮与录制阶段「选区红框 + 左上角录制控制条、无右下角黑色控制条、选区内透明透出实时桌面且鼠标穿透」。同日按用户三项反馈继续修复：① 视频不再带入红色外框/控制条（动态调用 `SetWindowDisplayAffinity(0x11)`，ShowWindow 后无条件调用并记录错误码，日志实测「防自录：生效」、MP4 抽帧无红框）；② 另存为对话框弹出期间选区不消失（遮罩保持置顶，对话框以遮罩为 owner，并自动挪到不遮挡选区的位置，兼容 WacOS 外壳 `ArquivosJanela`）；③ 选定保存目录后不立即录制，进入「待录制」：选区可移动/缩放，左上角「待录制｜录制｜取消」跟随，点「录制」才开录，取消/ESC 退出。已通过 doctest 132/132（1117 断言）、TRAE 504/504（62349 断言）、`--selftest`、实机自动化回归并重新打包（最终 SHA256 见 `doc/TEST.md` 回填表）；上述改动已包含在 v1.0.4 并随 6806d86 提交。

## 二、已完成（第 1 步：基础能力）

| 文件 | 改动 |
|---|---|
| `CMakeLists.txt` | 版本 `1.0.3`；主程序与测试目标追加 `mfplat / mfreadwrite / mfuuid` 系统库；测试目标追加 `test/test_record.cpp` |
| `src/settings/Settings.h/.cpp` | 新增 `RecordHotkey` / `RecordFps` / `RecordBitrateMbps` 三键，默认值与单字段回退校验，兼容 v1.0.2 旧配置，原子写不变 |
| `src/settings/Validate.h/.cpp` | 新增 `Field::RecordHotkey` 与 `IsValidRecordFps`，校验录制热键解析/冲突与帧率四档 |
| `src/util/SaveDialog.h/.cpp` | 新增 `ISaveDialog::ShowVideo`、`DefaultVideoSaveName`、`DefaultVideoSaveFolder`、`SetVideosDirForTest`；`SaveDialogImpl` 重构为 `ShowCommon` 共用图片/视频两种 COM 样板 |
| `src/app/TrayIcon.cpp` | 托盘 tip 由硬编码 `v1.0.2` 改为读 `version.h`，杜绝版本漂移 |
| `src/ui/OverlayLayout.h/.cpp` | 新增 `DialogAvoidSelection()` 纯逻辑：另存为对话框优先放选区右/左/下/上方且零重叠，四边都放不下时取工作区四角中重叠面积最小者；`test/test_capture.cpp` 覆盖 |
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
| `src/ui/Toolbar.h/.cpp`、`ToolbarView.cpp` | 新增 `ToolId::Record`、`RecordToolbar()`（开始录制 / 取消两项）与摄像机图标；**历史落地**：`DefaultToolbar()` 曾追加第 16 项「录制」（tooltip「录制区域」）；v1.0.7 起录制入口移出工具栏，当前恢复 15 项 |
| `src/capture/OverlayWindow.h/.cpp` | 构造末尾增 `recordMode=false`；`EndReason::Record`；录制模式精简工具栏、专属顶部提示、隐藏属性栏；确认选区改为 `RequestRecordSave()`（遮罩保持置顶可见、对话框以遮罩为 owner）→ `EnterRecordArmed()` 待录制（选区可移动/缩放、左上角「待录制｜录制｜取消」跟随）→ 点「录制」才 `Finish(Record)` 并返回 `RecordPath()`；取消/ESC 走 `Finish(Cancelled)`；禁用 Ctrl+C / Ctrl+S |
| `src/capture/CaptureSession.h/.cpp` | `Result::Recorded/RecordFailed`；新增 `IRecordControl` 与 `RunRecord`；**最终落地**：抽出 `StartRecordingFromPath()` 供 `RunRecord` 与 `Run`（`EndReason::Record`）共用，二者从遮罩取最终选区与 `RecordPath()`，不再弹第二次另存为；共享串行锁、局部→绝对坐标换算、控制条消息循环、结果判定与 WM_QUIT 补发 |
| `src/record/RecordControlBar.h/.cpp`（新增） | **最终落地**：选区边框窗口（色键透明、只画白/红框、鼠标穿透、不压暗外部、选区内透出实时桌面）+ 左上角红色录制控制条（自绘圆角条、状态/计时/暂停继续/停止并生成/放弃、暂停变琥珀色、收尾动画进度条），两个窗口都用动态 `SetWindowDisplayAffinity(0x11)` 防自录并记录错误码；新增 `CreateReady()` / `MoveTo()` 支持待录制「待录制｜录制｜取消」控制条并随选区移动；无右下角黑色控制条、无拖动、无控制条署名；定位由 `record::PlaceBarTopLeft()` 纯逻辑计算 |
| `src/record/RecordOverlayLayout.h`（新增） | 左上角控制条定位纯逻辑（上方外侧优先、贴顶放选区内侧左上、水平钳制、多屏负坐标），R16 / T-REC-07 覆盖 |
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

## 三、待办

1. **待用户确认的清理项**：误生成截图 `F:\UserFiles\picture\截图\SnapLite_20270102_001359.png` 是否删除；工作区未入库项 `assets/`、`prototype/record-entry-demo.html`、`src/record/RecordSettingsDialog.cpp/.h`、`按项目设计应用图标.miora` 如何处理；AppData 验收日志 `SnapLite_20270102.log` 与崩溃转储 `SnapLite_crash_20270102_002204.dmp` 是否清理。
2. **本次 PROJECT_STATE 更新**：已同步第八节收工总结与发布状态，等待用户确认是否提交 / 推送。
3. **可选补项**：录制初始化 `Open` 永久阻塞时超时后仍 `join`（异步启动改造）；tessdata 镜像 SHA-256 固定校验；非本机 `http://` 强制 HTTPS 或风险提示；有条件时补测 125% / 150% 高 DPI、多屏、无麦克风 / 拒绝权限与第 8 项网络边界。
4. 每步完成后核对 `git status`、版本号多处一致，提交信息中文，提交前逐一确认。

## 四、架构决策（留档）

- 编码后端选 **Media Foundation Sink Writer（H.264/MP4）**：零第三方依赖、只链系统库，保持单文件与 MIT 可商用定位。
- 录制入口：保留独立热键 `Ctrl+Shift+R` + 托盘菜单；v1.0.7 起按用户最终确认把录制入口从截图工具栏移除（工具栏 15 项），框选后进入待录制，设置改由左上角控制条齿轮展开非模态设置浮层，改动即时生效且不持久化。
- 选区沿用虚拟屏物理像素坐标；`BitBlt` 直接使用屏幕 DC 源坐标，支持多显示器负坐标。
- **坐标系显式区分**：`OverlayWindow::Selection()` 是整屏位图局部坐标（`screen_ = {0,0,vs.bounds.w,h}`）；`FrameGrabber`/`CaptureRect` 的 region 是屏幕 DC 绝对坐标（可为负）。`ToVirtualScreenLocal` 负责绝对→局部，第 3 步接入时用 `vs.bounds.x/y` 反向换算。
- **关闭顺序的落地形式**：不在主线程 `join`（会卡住控制条与 Finalize 进度条），改由 `RequestStop` 置 `Stopping` 标志、`grabber` 退出后置 `grabberDone_`，`encoder` 排空队列后自行 `Finalize` 并置终态；语义顺序仍是「grabber 先停 → 队列排空 → Finalize」。`stop_token` 仅作紧急停止/析构兜底。
- 抓帧与编码解耦，3 帧有界队列丢最旧帧；时间戳按已写入帧序号递增，暂停不跳号。
- 历史流程（v1.0.4～v1.0.6）：选区确认后在遮罩内完成「另存为 → 待录制调整选区 → 点左上角录制」；v1.0.7 起改为独立录制入口直接框选、松开即待录制，设置由左上角齿轮浮层调整，点「开始录制」才校验并开录。录制阶段显示选区边框 + 左上角录制控制条，二者通过动态调用 `SetWindowDisplayAffinity(0x00000011)` 防自录（MinGW 旧头未声明时也能编译生效，失败记录错误码）。
- 视频另存为放在待录制之前，默认系统「视频」文件夹，不记忆旧路径；对话框期间遮罩保持置顶、选区保持可见，对话框作为遮罩的 owned window 显示在其上。
- `ISaveDialog` 用新增 `ShowVideo` 扩展，不动 `ImageFormat`，避免波及既有图片编码链路。
- 录制入口用独立热键（`Ctrl+Shift+R`，id=2）与托盘「录制区域」；设置窗口录入快捷键时两个 `HotkeyService` 一起暂停，保存后按「不得与截图热键相同」规则重注册。
- `RunRecord` / `Run` 的另存为统一由遮罩内的 `ISaveDialog`（`Services.saveDialog` / 系统实现）负责；`IRecordControl` 只保留状态通知 `OnState()`，默认写日志、测试可注入假实现；主线程只跑控制条消息循环与 50ms 计时刷新，编码全在后台线程。
- 控制条定位：局部选区先加 `SM_X/YVIRTUALSCREEN` 转屏幕绝对坐标，再用 `record::PlaceBarTopLeft()` 锚定选区左上角（上方外侧优先，贴顶时放选区内侧左上，水平钳制）；反自录不可用时日志提示防自录不可用，不再移动控制条。
- **v1.0.5 选区实时预览方案**：不引入 Desktop Duplication / WGC 或额外线程，沿用已验证的「遮罩 WDA_EXCLUDEFROMCAPTURE 排除捕获 + 定时 BitBlt 抓选区 + D2D 覆盖绘制到选区内部」；`OverlayWindow::SyncLivePreview()` 按 `livePreviewRequested_`、选区和抓屏能力统一启停；`RequestPaint` 入口同步状态，定时器抓帧成功后强制重绘；遮罩其余 UI 与标注逻辑零改动，取消后无缝回到冻结截图。

## 五、已知限制

- v1.0.4 起支持系统声音 / 麦克风 / 两者混合录音；v1.0.7 起支持指针高亮圆环；不引入 FFmpeg/WGC、不自动安装 N/KN 媒体功能包。
- v1.0.5 选区实时预览依赖 `SetWindowDisplayAffinity(0x11)` 与 `BitBlt`：Windows 10 2004 以下或捕获排除不可用时日志告警并降级为冻结截图；DirectX 独占全屏 / 受保护内容可能抓不到实时画面（实际录制也受同样限制）。
- 单实例互斥与旧版共用：若托盘仍运行旧版（v1.0.4～v1.0.7），启动 `SnapLite_v1.0.8.exe` 会唤起旧窗口而不是新版本，验收前请先从托盘退出旧版。
- 「两者混合」为系统声音回环与麦克风的简单线性混音，未做回声消除，扬声器外放时建议只选系统声音或麦克风。
- 录制画质档位通过 Media Foundation Sink Writer 的平均码率上限实现（未直接访问编码器质量 VBR 接口，码率上限作为回退）；三档参数为最小文件 24 FPS / 2 Mbps / AAC 96k、均衡 30 FPS / 4 Mbps / 128k、高清 30 FPS / 8 Mbps / 160k。
- 录制设置（保存位置 / 文件名 / 画质 / 声音 / 指针高亮）每次在待录制设置浮层中即时调整，不记忆；录制热键可在主设置窗口或 `settings.json` 的 `RecordHotkey` 修改；旧 `RecordFps` / `RecordBitrateMbps` 仅兼容保留、不再生效。
- 真实音频设备缺失 / 被占用 / 隐私权限拒绝的错误路径尚未在无设备环境实测（代码已分别给出中文原因）；界面交互与实机验收需用户打开应用确认。
- 按用户 2026-12-28 决定，`doc/DESIGN.md`、`doc/PROJECT.md`、本文件已随 `feature/record-v103` 分发，公司端 clone 后可读并据以排错；公司端可见 README / CHANGELOG / TEST / **DEPLOY** / **COMPANY_GUIDE（公司端操作总清单）** / **DESIGN / PROJECT / PROJECT_STATE** / 源码与原型。`doc/tasks/` 下的临时任务清单仍只留本机。
- 控制条收尾阶段在自绘条底部画循环平移动画进度条而非伪造百分比：`Finalize` 期间无真实可测进度；左上角控制条在暂停时变琥珀色「已暂停」并停止闪烁。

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
| 录制的视频带入红色外框 / 左上角控制条 | `RecordControlBar.cpp` 用 `#if defined(WDA_EXCLUDEFROMCAPTURE)` 包裹 `SetWindowDisplayAffinity`，但 MinGW 默认 `_WIN32_WINNT` 下该宏与函数声明均不可见，整段防自录被编译跳过（日志「防自录：不可用」） | 固定常量 `kWdaExcludeFromCapture = 0x00000011`，用 `GetProcAddress(user32, "SetWindowDisplayAffinity")` 动态取函数指针，在 `ShowWindow` 之后无条件对边框与控制条调用，失败记录 `GetLastError` 错误码；实测日志「防自录：生效」，MP4 抽帧无红框 | 运行时能力探测不要用可能未定义的编译期宏直接包掉调用；先预处理确认宏是否真的存在，再以日志/抽帧验证生效 |
| 另存为对话框弹出时选区消失 / 被对话框完全挡住 | 遮罩为避开对话框被临时 `SetWindowPos(HWND_NOTOPMOST)`，被浏览器等普通窗口盖住；恢复置顶后居中对话框仍会盖住屏幕中部选区；WacOS 外壳还把可见对话框放在独立进程 `ArquivosJanela`（本进程 `#32770` 停在 -32000） | 遮罩保持 `HWND_TOPMOST`，对话框以遮罩为 owner 显示其上；80 ms 定时器调用 `ui::DialogAvoidSelection()` 把对话框挪到不遮挡选区的位置（系统对话框找 `#32770`，外壳回退 `ArquivosJanela` 并同步 `ArquivosSombra`；`-32000` 隐藏窗口被过滤）；截图另存为同步处理 | 置顶遮罩上弹系统对话框应利用 owner 关系而不是取消置顶；桌面主题外壳可能替换系统对话框，需用实机枚举/截图确认实际可见窗口及坐标，不能只看 `GetWindowRect(#32770)` |
| 选好保存目录后立即开录，来不及调整区域 | 原 `RecordFromSelection` 在确认另存为后直接启动 `RecordController` | v1.0.4 已改为「录制设置 → 框选/沿用选区 → 待录制（左上角「待录制｜开始录制｜取消」）→ 点「开始录制」才开录」；取消/ESC 不产生文件 | 有“调整时间窗”的流程应显式建模为独立状态并接入自动化实机验证 |
| MinGW-w64 下 `audioclient.h` + Media Foundation 头一起 include 编译失败 | `audioclient.h` 引入的 `ksmedia.h` 与 MF 的 `strmif.h` / `ddraw.h` 重复定义 `TAG_*` 结构 | 音频采集（`AudioCapture.cpp`）只含 WASAPI 头，编码（`VideoEncoder.cpp`）只含 MF 头，互不包含；`RecordController.cpp` 只引用项目头文件 | 同一翻译单元混用 Windows SDK 子系统头容易冲突，音频与媒体编码分离编译 |
| MinGW 头未声明 `MF_MT_AAC_PAYLOAD_TYPE` / `MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION` | 这两个 GUID 在低版本 Windows SDK 条件下被隐藏 | 手写同数值 GUID 常量并设置负载类型 0、LC 档位 0x29 | 系统属性 GUID 不要依赖头文件条件编译，必要时手写数值并实机验证 |
| 录制 1.3 秒，音频只有约 1.0 秒 | Windows 默认定时精度约 15.6 ms；音频线程按固定 10 ms 块理解每次唤醒，实际唤醒间隔约 15.6 ms 却只写 10 ms 样本 | 改为按活动时间轴（暂停段剔除）计算目标采样帧数，每轮按差值补齐采样（单块上限 100 ms，剩余后续追上）；实测四种声音模式及暂停恢复音画时长一致 | 多媒体时间轴必须用单调时钟与累计样本数对齐，不能假设线程按固定周期唤醒 |
| 保存目录 `C:\...` 被校验判非法 | `ValidateRecordDir` 检查冒号时循环从位置 1 开始，把盘符冒号误判为非法 | 循环改为从位置 2 开始，并补 R19 / T-REC-09 回归用例 | 校验纯函数要覆盖合法最小样例（`C:\a`、`D:/x`、UNC），不能只测非法输入 |
| 纯正斜杠目录拼接混入反斜杠 | `JoinRecordPath` 总是补 `\` | 检测目录分隔符风格：纯正斜杠保持 `/`，其余用 `\`；补 R21 用例 | 路径工具保持用户输入风格，避免混用分隔符造成显示困惑 |
| 设置对话框打开期间热键 / 托盘可再次触发录制 | 热键/托盘入口对话框 owner/lifecycle 未做互斥 | `App` 增加 `recordDialogOpen_` 并在 `StartRecord` / `StartCapture` / `OpenSettings` 拦截；对话框以隐藏主窗口为 owner 并禁用，关闭后恢复 | 任何模态对话框都要考虑消息循环重入，用显式布尔锁挡住重复入口 |
| 点击录制图标后选区内视频停止 / 停在冻结截图 | 截图遮罩始终绘制启动时抓到的冻结 `shot_` 位图，进入设置对话框与待录制阶段选区内部没有刷新实时画面 | v1.0.5：进入录制相关状态时对遮罩 `SetWindowDisplayAffinity(0x11)` 排除捕获，33 ms 定时器 `BitBlt(SRCCOPY\|CAPTUREBLT)` 抓当前选区并 D2D `CopyFromMemory` 覆盖绘制到选区内部；取消设置停止预览、恢复 `WDA_NONE` 与冻结截图；待录制移动/缩放重建位图跟随 | 实时预览要抓“遮罩之下”的真实桌面，必须先把遮罩自身排除出屏幕捕获；`WDA_EXCLUDEFROMCAPTURE` 需动态取函数地址避开 MinGW 头缺声明，定时器/重绘须覆盖模态对话框循环 |
| 启动新版 exe 没出现新窗口（自动化验收无法找到 `SnapLiteOverlayWindow`） | 托盘仍运行旧版 `SnapLite_v1.0.4`（PID 15296），单实例互斥让新进程唤起旧窗口并退出；另在自动化中直接启动新 exe 失败 | 记录现象、不擅自结束用户进程；验收前提示用户先从托盘退出旧版再运行新版 | 单实例互斥跨版本共用时，新增验收要确认托盘无旧实例；自动化测试不得杀掉用户正在使用的进程 |
| v1.0.5 实时预览画面在选区内被放大 / 偏移 | `Draw()` 中 `DrawBitmap(liveBitmap_, ToRectF(sel), ..., ToRectF(sel))` 把选区在屏幕上的局部坐标误当作源矩形；`liveBitmap_` 已按选区裁剪为 `sel.w × sel.h`，偏移的源矩形越界后被裁切再拉伸填满选区 | v1.0.6：源矩形显式改为 `{0, 0, sel.w, sel.h}`，目标矩形仍为 `ToRectF(sel)`；实时画面与选区外桌面 1:1 对齐 | 绘制“裁剪后的局部位图”时源矩形必须从 `(0,0)` 开始且等于位图尺寸；不要把屏幕局部坐标同时用于源矩形和目标矩形 |
| v1.0.7 录制同名文件被覆盖 / 启动失败被误删 | 启动前只做语法校验；`MFCreateSinkWriterFromURL` 重建同名输出，`RemoveOutput` 无条件删除路径文件 | v1.0.7：新增 `ValidateRecordTarget()` 检查文件是否存在，浮层实时提示、开始录制兜底、`Start` 再拦截；不再允许覆盖已有文件 | 有副作用的输出路径必须在任何写操作前做存在性拦截；清理逻辑不能无条件删除未知归属文件 |
| v1.0.7 设置浮层点选区内部不收起、ESC 无反应、跨 DPI 错位 | 遮罩只在点击选区外时收起浮层；浮层吞掉 ESC；`Reposition` 只改 `dpi_` 未重建字体布局 | 待录制点击遮罩任意处先收起浮层；浮层 ESC `PostMessage(owner_, WM_KEYDOWN, VK_ESCAPE)` 走统一取消；DPI 变化时 `RecreateFonts() + LayoutControls()` | 非模态浮层要统一“点击外部 / ESC”出口；跨 DPI 必须重建字体与布局，不能只换定位间距边距 |
| v1.0.7 音频线程直接调用控制条 `SetAudioLevel` | 音频线程回调访问非原子 `hwnd_` / `readyMode_` 并调用 `InvalidateRect` | 改为 `atomic<float> audioLevel_` + UI 线程 50ms 轮询刷新 | 工作线程只写原子数据，GUI 对象的读写全部留在 UI 线程 |
| v1.0.7 重复快捷键被别名 / 大小写绕过 | `Validate.cpp` / `Settings.cpp` 用原始字符串比较 | 改用 `ParseHotkey().def.mods/vk` 语义比较，补 R31 / U16 测试 | 校验要与实际注册逻辑使用同一份语义比较，不能比较展示字符串 |
| v1.0.7 浮层输入框聚焦 / 目标文件拦截后聚焦文件名时崩溃 | `RecordSettingsPopover::EditSubclassProc` 末尾参数写成 `(DWORD_PTR refData, UINT_PTR subclassId)`，与 Windows `SUBCLASSPROC` 的 `(UINT_PTR uIdSubclass, DWORD_PTR dwRefData)` 相反；`self` 实际为 `uIdSubclass = 1`，`WM_SETFOCUS` 重绘触发 `WM_NCPAINT` 调 `self->S(2)` 访问 `0x25`，异常 `0xC0000005`（RVA `0x62add0`） | v1.0.8 修正头文件与实现参数顺序；实机验证拦截后进程存活、焦点在文件名、已有文件不变 | 回调签名必须与系统定义逐参数核对（尤其同类指针长度的末尾参数编译器不报错）；验收必须实际点进输入框 / 触发焦点重绘，不能只测非聚焦消息路径 |
| v1.0.7 设置浮层说明 / 错误提示 / 画质下拉文字被裁切 | 浮层宽 380，内容宽 280；`SS_LEFT \| SS_CENTERIMAGE` 静态文本不换行，29 字说明与 28 字错误提示超出右边界；画质下拉文本约 292px + 箭头超出 | v1.0.8 浮层宽 440（内容宽 340），实测默认 / 错误 / 开关状态截图文字均完整 | 浮层宽度要按最长静态文案与下拉最长选项反推，并通过实拍截图验收，不能只看控件存在 |

## 七、构建与发布命令（Windows 端执行）

```bash
bash scripts/build.sh        # CMake 配置 + MinGW-w64 Release 编译，中间产物在 ~/build/quickocr
bash scripts/package.sh       # dist/SnapLite_v1.0.8.exe 与 _portable.zip
bash scripts/test.sh          # doctest + --selftest
```

公司端完整环境搭建、命令顺序、验收入口与常见问题见 `doc/DEPLOY.md`（可提交，会随 push 到公司端）。
推送/建 tag/发 Release 前先说明内容，等用户确认再执行。

## 八、收工总结（2027-01-02）

### 1. 完成清单

- v1.0.7 实机验收：按 `doc/TEST.md` 第十一节 11.2 执行，1～7 项主体 PASS，第 8 项可选网络边界未实机验证；v1.0.7 暴露的浮层焦点崩溃在 v1.0.8 修复后复验 PASS。证据：第 5 项音量电平条 / 暂停恢复（音频非静音均值 `-21.0 dB`、最大 `-5.1 dB`；暂停前后 86 帧成品 3.63 s 对比墙钟约 5.5 s；关闭声音 79 帧 3.29 s 无音频流）；第 7 项系统 / 麦克风 / 混合 / 关闭声音四种录制（音画同步：系统 3.63 s、麦克风 2.45 s、混合 2.52 s；无麦克风 / 拒绝权限未模拟）。
- v1.0.8 修复：`RecordSettingsPopover::EditSubclassProc` 参数顺序修正（末尾改为 `(UINT_PTR subclassId, DWORD_PTR refData)`），解决聚焦输入框 `0xC0000005` 崩溃；浮层宽 380 → 440，解决指针高亮说明 / 错误提示 / 画质下拉 / 文件名截断。
- 构建与测试：doctest 148/148 用例、1316/1316 断言；TRAE 508/508 用例、62,402/62,402 断言；`--selftest` 通过；版本资源 `FileVersion/ProductVersion=1.0.8`、`OriginalFilename=SnapLite_v1.0.8.exe`。
- 产物与发布：`dist/SnapLite_v1.0.8.exe` 9,540,608 字节 SHA256 `e4176926da081ca19eb518d932105c894b6b962a437318042638139d85992ba6`；`dist/SnapLite_v1.0.8_portable.zip` 8,014,947 字节 SHA256 `9acc6b364c63e585959fe1305b804632c3ec512738ba32b3ec0afb58f624c8d6`。提交 `6806d86`（57 文件）；已推送 `origin/feature/record-v103`；已快进合并 `main` 并推送 `origin/main`；注释 tag `v1.0.8`（对象 `dd25066` → 提交 `6806d86`）已推送；GitHub Release `v1.0.8`（ID `506698396`，target `main`，正式版）已发布，附件 SHA256 经 GitHub digest 校验一致。
- 文档同步：版本号与 README / CHANGELOG / TEST / DESIGN / PROJECT / DEPLOY / COMPANY_GUIDE 已随提交同步；本次再把收工总结、发布状态、待办与过时描述更新至本文件。

### 2. 遇到的问题

| 现象 | 根因 | 处理结果 |
|---|---|---|
| v1.0.7 录制设置浮层聚焦输入框崩溃（`0xC0000005`） | `EditSubclassProc` 末尾参数顺序写反，`self` 实际为 `uIdSubclass = 1`，`WM_NCPAINT` 访问非法地址 | v1.0.8 修正签名并实机复验（拦截后进程存活、焦点在文件名、已有文件不变） |
| v1.0.7 浮层说明 / 错误提示 / 画质下拉 / 文件名截断 | 浮层宽 380、内容宽 280 不足 | v1.0.8 宽改为 440（内容宽 340），截图复核完整 |
| WSL 下 `git push` 挂起且无输出 | WSL `gh 2.4` 凭据配置无法提供有效凭据，`git-remote-https` 等待凭据 | 用仓库外 PAT 经临时 `GIT_ASKPASS` 完成推送；临时脚本已删除，凭据未入库或输出 |
| `gh` CLI 调用 GitHub API 报 401 | WSL 旧版 `gh` 环境认证与当前 PAT 不兼容 | 改用 `curl` 调用 GitHub API，完成 Release 创建、附件上传与校验 |
| 验收脚本误触录制并误生成截图 | 自动化脚本操作失误 | 未完成 MP4 已立即用「放弃」清理；截图 `F:\UserFiles\picture\截图\SnapLite_20270102_001359.png` 尚未删除，待确认 |
| 提交 `6806d86` 正文有错字「指显高亮」 | 提交信息录入笔误，应为「指针高亮」 | 已推送，未擅自 amend，保留原样 |

### 3. 未完成与待确认

- 误生成截图 `F:\UserFiles\picture\截图\SnapLite_20270102_001359.png` 是否删除。
- 工作区未入库项如何处理：`assets/`、`prototype/record-entry-demo.html`、`src/record/RecordSettingsDialog.cpp/.h`、`按项目设计应用图标.miora`。
- AppData 验收日志 `SnapLite_20270102.log` 与崩溃转储 `SnapLite_crash_20270102_002204.dmp` 是否清理。
- 尚未实机覆盖的验收项：高 DPI / 多屏、无麦克风 / 拒绝录音权限、第 8 项可选网络边界。
- 本次 `doc/PROJECT_STATE.md` 更新是否提交 / 推送。

### 4. 下一步要做的事项

1. **本次文档改动提交 / 推送**：确认后提交本次 `PROJECT_STATE.md` 更新（当前位于 `feature/record-v103`；提交后按需同步 `main` 或保留分支，推送前再确认）。
2. **清理验收遗留**：决定是否删除误生成截图、AppData 日志与崩溃转储。
3. **工作区未入库项处置**：决定 `assets/`、`prototype/record-entry-demo.html`、`src/record/RecordSettingsDialog.cpp/.h`、`按项目设计应用图标.miora` 删除 / 忽略 / 入库。
4. **补充环境类验收**：高 DPI / 多屏、无麦克风 / 拒绝权限、第 8 项可选网络边界（前提：具备对应环境）。
5. **后续迭代**：继续改动则递增小版本、同步文档、复测打包，并按流程更新 Release。

### 5. 环境与文件状态

- **Git**：当前分支 `feature/record-v103`；`main`、`origin/main`、`feature/record-v103`、`origin/feature/record-v103` 均在 `6806d86`；tag `v1.0.8` 已推送。工作区已跟踪文件无未提交改动，仅保留 5 个未跟踪项（见第 3 节）；本次 `doc/PROJECT_STATE.md` 已修改、尚未提交。
- **产物**：`dist/SnapLite_v1.0.8.exe` 与 `dist/SnapLite_v1.0.8_portable.zip` 存在且已上传 Release；本地与远端 SHA256 一致。
- **临时清理**：Windows 临时目录 `sn_accept` 及发布用临时脚本已删除；WSL `/tmp/sn_frames`、`/tmp/trae_cfg.log`、`/tmp/trae_build.log` 已删除；临时安装的 pip `minidump` 已卸载；验收录制文件已清理；`%APPDATA%\SnapLite\settings.json` 已恢复原内容。
- **运行与保留**：WSL 发行版 `lxsyzd` 可用；托盘此前启动的 `SnapLite_v1.0.8.exe`（PID 13232）可能仍在运行；开发阶段构建中间目录 `~/build/quickocr`、`/root/build/snaplite_trae` 按约定保留未清理。
- **待清理遗留**：`F:\UserFiles\picture\截图\SnapLite_20270102_001359.png`、`%APPDATA%\SnapLite\logs\SnapLite_20270102.log`、`SnapLite_crash_20270102_002204.dmp`。
