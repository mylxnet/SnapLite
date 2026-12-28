# SnapLite 测试文档

> 版本 v1.0.3 · 日期 2026-12-28 · 依据各阶段开发与测试记录及实际运行结果整理。
> 第二至六节为 v1.0.2 及更早版本的**历史实测结果**，保持原样留档；v1.0.3 的用例与验收计划见第七节，运行后回填用例数、断言数与实测数据。Windows 端环境搭建见 [DEPLOY.md](DEPLOY.md)。

## 一、测试方式

| 方式 | 执行者 | 内容 | 结果来源 |
|---|---|---|---|
| CodeBuddy 单元测试 | 编码 Agent | `test/` 下的 doctest 用例，与主程序共用源码 | `test/test_*.cpp`，`bash scripts/test.sh` |
| TRAE 独立测试 | 测试 Agent | `test_trae/` 独立工程，只读复用 `src/`，另写用例 | `test_trae/test_trae_*.cpp` |
| 自检 `--selftest` | 程序自身 | Tesseract 识别 + ZXing 二维码解码，结果写 `dist/selftest_result.txt` | 实际运行 |
| 内存测试 `--memtest N` | 程序自身 | 连续 N 轮截图会话，输出每轮工作集 / 私有内存 | 实际运行，`dist/memtest_result.txt` |
| 用户亲手验收 | 项目作者 | 托盘、热键、框选、标注、复制、保存、识别、设置等界面交互 | 各阶段验收记录 |
| 发布前检查 | 项目作者 / AWS Quick | exe 体积、DLL 依赖、托盘空闲内存、20 轮截图内存 | 实际运行 |

说明：

- 自动化测试不弹出遮罩、不操作真实 `%AppData%`、不写真实注册表；临时目录和测试注册表键在结束时连父目录 / 父键删除。
- 界面交互（遮罩、工具栏、面板、对话框）由用户亲手验收；单元测试覆盖布局、几何、校验、编码等纯逻辑和离屏绘制。
- 测试运行目录不依赖项目根目录：语言包路径按固定位置查找。

## 二、各阶段用例数与结果

下表的 CodeBuddy 列为该阶段结束时的累计用例数；TRAE 列为该阶段全量回归的累计用例数。

| 阶段 | CodeBuddy（`test/`） | TRAE（`test_trae/`） | 结果 |
|---|---|---|---|
| 1 基础（托盘、热键、单实例、设置、迁移、自启） | 12 | 43（首轮 40 通过、3 例发现真实缺陷，后续回归通过） | 通过 |
| 2a 截图（冻结、遮罩、选区、手柄） | 27 | 135 | 通过 |
| 2b 工具栏（15 项、复制、另存为） | 44 | 213 | 通过 |
| 3b 标注（属性栏、样式记忆、文字、马赛克） | 68 | 347 | 通过 |
| 4b 识别（结果面板、Tesseract、HTTP API、语言包、二维码） | 103 | 415 | 通过 |
| 5b 窗口（设置、帮助、关于、互斥、快捷键回退） | **114** | **497** | 通过 |

阶段 3a、4a 为中间拆分子阶段，未单独计入上表；其用例已包含在 3b、4b 的累计数中。

最终结果：

- CodeBuddy v1.0.0 基线：114 / 114 用例、939 / 939 断言通过。
- CodeBuddy v1.0.2（2026-12-26）：**115 / 115 用例、946 / 946 断言通过**（新增默认保存目录用例 1 个）。
- TRAE v1.0.0 基线：497 / 497 用例、62,126 / 62,126 断言通过；v1.0.2 未重跑。
- 所有阶段回归均为 0 失败；阶段 4b / 5 起测试从 `/tmp` 等非项目目录运行，确认语言包路径不再依赖当前目录。

## 三、发布前实测

| 项 | 方法 | 结果 |
|---|---|---|
| exe 体积（v1.0.2） | `stat -c%s dist/SnapLite_v1.0.2.exe` | 9,418,240 字节（约 9.0 MB / 8.98 MiB） |
| DLL 依赖（v1.0.0 基线） | `x86_64-w64-mingw32-objdump -p` | 只有系统 DLL：KERNEL32、USER32、GDI32、ADVAPI32、SHELL32、COMCTL32、OLE32、D2D1、DWrite、WINHTTP、WS2_32、PSAPI、DBGHELP、msvcrt；v1.0.1 / v1.0.2 未重测 |
| 自检（v1.0.2） | `dist/SnapLite_v1.0.2.exe --selftest` | `OCR: SnapLite 2026`、`QR: https://github.com/mylxnet/SnapLite`，与 `scripts/test.sh` 的校验一致 |
| 托盘空闲内存（v1.0.0 基线） | `--background` 启动 12 秒后读取 | 工作集 12.7 MB、私有内存 2.5 MB；v1.0.1 / v1.0.2 未重测 |
| 连续截图内存（v1.0.0 基线） | `--memtest 20` | 工作集 37.0 → 38.1 MB（+1.08 MB），20 轮无持续上涨；v1.0.1 / v1.0.2 未重测 |
| 版本资源（v1.0.2） | Windows `GetFileVersionInfo` | `FileVersion=1.0.2`、`ProductVersion=1.0.2`、`FileDescription=SnapLite Screenshot OCR Tool`、`OriginalFilename=SnapLite_v1.0.2.exe` |
| 图标资源（v1.0.2） | 解析 exe `.rsrc` + `ExtractAssociatedIcon` | `RT_ICON` 7 个、`RT_GROUP_ICON` ID 1 含 7 个尺寸；提取的 32×32 图标含墨绿底 `#0E3B2E` 像素（727 个）、无旧紫色像素 |
| 打包产物（v1.0.2） | `bash scripts/package.sh` | `SnapLite_v1.0.2.exe`（9,418,240 字节，SHA256 `2f44e3eab3e3c4bd5e58c004adf97c45cb104e080b44c84a76292f0a4e2a7dcc`）、`SnapLite_v1.0.2_portable.zip`（7,959,767 字节，SHA256 `5776e6180e49fd623156c13e983141112434a67087e2fc875254d9946ce3542a`） |

## 四、用户验收发现并修复的问题

| 阶段 | 现象 | 根因 | 修复 |
|---|---|---|---|
| 2b | 椭圆图标变形，看起来像压扁的圆 | Direct2D `D2D1_ARC_SEGMENT.size` 是半径，原实现误填了直径 17 × 13 | 改为半径 8.5 × 6.5 |
| 2b | 点「保存」没有反应 | `IFileSaveDialog::ClearClientData()` 在从未保存过时返回 `0x80004005`，原代码遇错中断整个对话框；失败又被当作「取消」，没有提示 | 该步失败只记警告；每步记录 HRESULT；打不开时遮罩顶部提示；对话框期间取消遮罩置顶 |
| 3a | 选中标注工具后双击选区，会复制并退出，打断绘制 | 双击消息先于工具绘制分支判断 | 选中工具时双击按普通按下处理，继续绘制，不复制 |
| 4b | 结果面板点「复制」成功后截图没有退出，遮罩挡住目标窗口 | 面板只复制，不结束会话 | 复制文字 / 二维码内容、在浏览器打开成功后结束截图，托盘提示「文字已复制 / 内容已复制 / 已在浏览器打开」；失败不退出，可重试 |
| 5b | 设置、帮助、关于可以同时打开多个 | 各窗口独立创建，没有统一登记 | 新增 `DialogPolicy`：同一时刻只开一个，已打开时恢复、置前并闪烁标题栏 3 次 |
| 5b | 快捷键录入失败后输入框保留错误组合，且「保存」被置灰 | 录入失败没有回退，错误状态参与保存校验 | 保留录入前的值；红字提示 3 秒后自动清除；快捷键错误不再使「保存」置灰 |
| 5b | 识别语言是英文输入框，「识别引擎」是技术名词 | 旧界面直接暴露 Tesseract 语言代码和引擎名 | 识别语言改为中文下拉（4 个预设 + 自定义）；「识别引擎」改「识别方式」，显示「本地识别（离线）/ 在线识别（自建接口）」，接口三行仅在线时显示 |
| 6 | 双击程序只启动托盘，不进入框选；双击托盘打开的是设置 | 旧行为与「截图工具」定位不符 | 双击程序 / 双击托盘图标进入框选；设置从右键菜单打开；开机自启带 `--background`，只在托盘待命 |

## 五、已知限制

1. **只在单显示器、96 DPI 环境亲手验收**。多显示器、150% / 200% 缩放、跨屏框选尚未由用户实机验收；代码按 Per-Monitor V2 和物理像素坐标设计，但仍需实测确认。
2. **未在干净的 Windows 10 系统测试**。目前只在开发机运行；exe 只依赖系统 DLL，理论上无需安装运行库，但干净系统、无管理员权限、不同杀毒软件环境仍需验证。
3. **未做代码签名**。程序会注册全局热键并截屏，未签名时 SmartScreen / 杀毒软件可能误报；发布说明提供 SHA256，代码签名证书待定。
4. **OCR 精度受图片质量影响**。Tesseract 对低分辨率、艺术字、复杂背景效果有限；本地语言包使用 `tessdata_fast`，只内置预设的中文 / 英文组合，其他语言走「自定义…」代码。
5. **在线识别依赖用户自建接口**。需要接口支持 `POST multipart/form-data`、图片字段 `image`、文件名 `capture.png`，并返回 `{"text": "..."}`；接口不可用时只能看到错误提示。
6. **语言包下载依赖网络**。首次识别需联网；镜像或 GitHub 不可达时需手动放置 `.traineddata`。
7. **没有安装器**。只提供单文件 exe 和便携版 zip；不写注册表安装项（开机自启除外），卸载即删除文件。
8. **托盘空闲内存目标已满足但样本有限**。当前实测工作集 12.7 MB，低于 15 MB 目标；长时间待机、反复开关设置 / 帮助 / 关于的内存变化未做 24 小时级观察。
9. **v1.0.1 / v1.0.2 的另存为对话框与新图标未做实机交互验收**。自动测试只覆盖目录路径逻辑，未弹出真实 `IFileSaveDialog`；默认打开 `系统图片\截图`、输入无扩展名文件名、切换 PNG / JPG 后的扩展名，以及托盘 / 窗口新图标显示需由用户在 Windows 上亲手确认。

## 六、v1.0.1 / v1.0.2 变更验证与踩坑记录

### v1.0.2 验证结果（2026-12-26）

- 改动：`SaveDialog` 新增 `DefaultSaveFolder()`（系统「图片」下的 `截图`，自动创建，失败退回图片根目录；`SetFolder` 设置默认目录，仍 `ClearClientData()` 不记忆上次目录）；`TrayIcon` 改用 `LoadImageW` 按 `SM_CXSMICON` / `SM_CYSMICON` 加载；`src/res/app.ico` 替换为「双框复制」新图标（7 尺寸）；版本号同步为 v1.0.2。
- `bash scripts/build.sh`：CMake 配置与 MinGW-w64 Release 编译通过，输出 `SnapLite_v1.0.2.exe`、`SnapLite_tests.exe`。
- `bash scripts/test.sh`：doctest **115 / 115 用例、946 / 946 断言通过**；`--selftest` 输出 `OCR: SnapLite 2026`、`QR: https://github.com/mylxnet/SnapLite`，校验通过。
- Windows `GetFileVersionInfo`：`FileVersion=1.0.2`、`ProductVersion=1.0.2`、`OriginalFilename=SnapLite_v1.0.2.exe`；`.rsrc` 中 `RT_ICON` 7 个、`RT_GROUP_ICON` 1 组 7 项，提取的 32×32 图标为墨绿底新图标。
- `bash scripts/package.sh`：生成 `dist/SnapLite_v1.0.2.exe` 与 `dist/SnapLite_v1.0.2_portable.zip`，大小与 SHA256 见第三节。

### 踩坑：目录位置被同名文件占用时 EnsureDir 误判成功

- **现象**：单元测试把 `图片\截图` 的位置放成同名文件后，`DefaultSaveFolder()` 仍返回该路径，没有退回图片根目录。
- **根因**：`paths::EnsureDir` 把 `CreateDirectoryW` 返回的 `ERROR_ALREADY_EXISTS` 一律当成功，未区分已存在的是目录还是同名文件。
- **修复**：`DefaultSaveFolder` 在 `EnsureDir` 返回后再检查 `GetFileAttributesW` 是否含 `FILE_ATTRIBUTE_DIRECTORY`，不是目录则退回图片根目录；测试覆盖通过。
- **教训**：判断目录已存在不能只看 `CreateDirectory` 的错误码，要确认路径属性是目录。

### v1.0.1 验证结果（2026-12-24）

- 改动：`src/util/SaveDialog.cpp` 在 `SetFileTypeIndex(1)` 后补 `SetDefaultExtension(L"png")`；`src/util/SaveDialog.h` 修正注释归因；`src/res/SnapLite.rc` 的版本资源改为数字 ID `1 VERSIONINFO`；版本号同步为 v1.0.1。
- `bash scripts/build.sh`：CMake 配置与 MinGW-w64 Release 编译通过，输出 `SnapLite_v1.0.1.exe`、`SnapLite_tests.exe`。
- `bash scripts/test.sh`：doctest **114 / 114 用例、939 / 939 断言通过**；`--selftest` 输出 `OCR: SnapLite 2026`、`QR: https://github.com/mylxnet/SnapLite`，校验通过。
- Windows `GetFileVersionInfo`：`FileVersion=1.0.1`、`ProductVersion=1.0.1`；修复前调用 `GetFileVersionInfoSizeW` 返回错误 1813（资源类型不存在）。
- `bash scripts/package.sh`：生成 `dist/SnapLite_v1.0.1.exe` 与 `dist/SnapLite_v1.0.1_portable.zip`，大小与 SHA256 见第三节。

### 踩坑：exe 文件属性中的版本号为空

- **现象**：`SnapLite_v1.0.1.exe`（以及 v1.0.0）内嵌字符串中能看到 `1.0.1`，但 Windows 资源管理器文件属性、`FileVersionInfo` 读取的 `FileVersion` / `ProductVersion` 为空；`GetFileVersionInfoSizeW` 返回错误 1813。
- **根因**：`.rc` 里写的是 `VS_VERSION_INFO VERSIONINFO`。windres 2.38 把它当成**字符串名称**的资源（资源目录中为名为 `VS_VERSION_INFO` 的命名条目）；Windows 读取版本信息时只查找 `RT_VERSION` 的数字 ID `1`。
- **修复**：把 `.rc` 改为 `1 VERSIONINFO`，重新编译打包；Windows 读取到 `FileVersion=1.0.1`、`ProductVersion=1.0.1`。
- **教训**：`.rc` 资源标识一律用数字 ID，不要依赖 windres 对助记符的识别；版本号改动用 Windows 的 `FileVersionInfo` 实际核验，而不是只看 exe 内字符串。

### 踩坑：升级 vcpkg.json version 触发全量依赖重编

- **现象**：把 `vcpkg.json` 的 `version` 随程序升到 `1.0.1` 后，`bash scripts/build.sh` 中 vcpkg 判定 24 个包全部需要重建，其中 `zlib:x64-mingw-static@1.4` 报 `ninja: error: manifest 'build.ninja' still dirty after 100 tries, perhaps system time is not set`，配置中断。
- **根因**：vcpkg 二进制缓存的 ABI 哈希包含清单 `version`，改它会让已缓存依赖全部失配；zlib 构建目录反复重生成触发 Ninja 的脏清单保护。
- **修复**：把 `vcpkg.json` 的 `version` 回退为 `1.0.0`（它只是依赖清单版本，不是程序版本），重建成功；在 `CMakeLists.txt` 注释中写明该版本固定不随程序版本升级。
- **教训**：程序递增版本时只改 `CMakeLists.txt` 的 `project(... VERSION)` 及界面 / 文档 / 脚本产物名，不改 `vcpkg.json` 的 `version`，避免全量重编依赖。

## 七、v1.0.3 区域录制（进行中，待 Windows 端运行验证）

> 本机 macOS 按路径 C 只产源码、脚本与文档，不构建、不运行、不测试；以下用例与验收项均需在用户的 Windows 环境执行，环境搭建与命令见 [DEPLOY.md](DEPLOY.md)。
> 本轮代码位于分支 `feature/record-v103`，验收期间 `main` 保持 v1.0.2 不变；公司端需先切到该功能分支再编译，否则测的是旧版。
> 第 3 步接入层（窗口、遮罩、控制条、双热键）没有新增可在 macOS 侧编译的纯逻辑用例；其行为由本节末尾 12 项人工验收清单覆盖。

### 第 1 步已新增纯逻辑用例（`test/test_record.cpp`）

| 用例 | 覆盖内容 |
|---|---|
| R1 | `DefaultVideoSaveName` 与 `DefaultSaveName` 同格式、仅扩展名不同 |
| R2 | `.mp4` 文件名的非法字符、保留名、空白名与「只有扩展名」拦截 |
| R3 | 默认视频目录可注入、自动创建、去末尾分隔符 |
| R4 | 读取 v1.0.2 旧 `settings.json` 时三个录制字段保持默认值 |
| R5 | 录制字段保存后原子落盘并可重新读取，`.tmp` 不残留 |
| R6 | 录制热键与截图热键冲突、帧率非四档、码率越界各自单字段回退 |
| R7 | `IsValidRecordFps` 与 `ValidateSettings` 的录制热键/帧率错误分支 |

### 第 2 步已新增纯逻辑用例（`test/test_record.cpp` R8–R15、`test_trae/test_trae_record.cpp` T-REC-01..06）

| 用例 | 覆盖内容 |
|---|---|
| R8 / T-REC-01 | `AlignEvenDim` / `AlignEvenRect`：奇数向下取偶、1→2 下限、负坐标、`INT32_MAX` 不溢出、只改宽高不改原点 |
| R9 / T-REC-02 | `ToVirtualScreenLocal`：虚拟屏左上为负时的绝对→局部换算及可逆性 |
| R10 / T-REC-03 | 15/24/30/60 FPS 时间戳精确、无累积误差、暂停后按 `written_` 连续；`FrameDurationHns` |
| R11 / T-REC-04 | 有界队列容量 3、满时丢最旧、FIFO、`dropped_` 计数、容量 0 归 1 |
| R12 / T-REC-05 | 状态机正常/暂停恢复/停止/放弃/失败全路径与非法转移不变 |
| R13 / T-REC-06 | `AutoBitrate` 2..12 Mbps 钳制、`FormatElapsed` 边界 |
| R14 | 控制条计时文本 `HH:MM:SS` |
| R15 | 对齐 → 码率 → 时间戳 → 计时的配置闭环 |

命令：`bash scripts/build.sh` → `bash scripts/fetch-tessdata.sh`（首次）→ `bash scripts/package.sh` → `bash scripts/test.sh`（doctest 与 `--selftest` 需 build 与 package 产物）；TRAE 独立复核：`cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae`。用例数与断言数在 Windows 端运行后回填本节。

> 第 2 步的 GDI 抓帧（`FrameGrabber`）、MF 编码（`VideoEncoder`）、双线程生命周期（`RecordController`）无法在本机 macOS 编译验证，只做静态自查；其行为由下方 Windows 端人工验收清单覆盖，重点核对首帧方向、`MF_MT_DEFAULT_STRIDE`、N/KN 提示与长时间内存曲线。

### Windows 端人工验收清单（功能完成后执行）

1. 编译通过、单文件、无新增运行库；`SnapLite_v1.0.3.exe` 属性版本号为 `1.0.3`。
2. `Ctrl+Shift+R` / 托盘「录制区域」→ 框选 → 另存为 → 控制条 → 停止，生成可播放 H.264/MP4。
3. 首帧画面方向正确（不上下颠倒/镜像）；遮罩、控制条、保存对话框均不入画。
4. 多显示器负坐标与 125% / 150% DPI 下区域、尺寸一致。
5. 暂停/继续后视频时长不含暂停段；放弃后文件被删除；不记忆上次保存目录。
6. Windows N/KN 缺 H.264 MFT 时有明确中文提示，不静默、不产出坏文件。
7. 录制中再次触发截图/录制被忽略；结束后截图恢复；托盘气泡文案正确。
8. 1080p 30 / 60 FPS 下内存无持续增长，丢帧计数可在日志查看。
9. 框选内的精简工具栏只有「开始录制 / 取消」；Enter、双击选区、录制按钮三种确认方式等效；ESC 取消不产生文件。
10. 控制条可拖动、计时随暂停冻结、停止期间显示「正在生成视频」不确定态；`WDA_EXCLUDEFROMCAPTURE` 生效时控制条完全不入画。
11. 设置窗口录入快捷键期间两个热键均暂停，关闭后恢复；把 `RecordHotkey` 改成与截图热键相同时启动有中文提示且不注册；保存设置后 `RecordFps` / `RecordBitrateMbps` 不被清空。
12. 录制期间点托盘「退出」不吞掉 `WM_QUIT`；放弃后临时文件删除，托盘文案符合 `PROJECT.md` §5。

### 发布前检查回填（v1.0.3，Windows 端执行后补）

| 项 | 方法 | 结果 |
|---|---|---|
| doctest 用例 / 断言 | `bash scripts/test.sh` 的 `[doctest]` 汇总 | 待回填 |
| TRAE 独立复核 | `cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae` 后运行 | 待回填 |
| exe 体积 / SHA256 | `bash scripts/package.sh` 末尾输出 | 待回填 |
| DLL 依赖 | `x86_64-w64-mingw32-objdump -p dist/SnapLite_v1.0.3.exe` | 待回填：应仍只有系统 DLL，可含 `mfplat` / `mfreadwrite` |
| 版本资源 | Windows `GetFileVersionInfo` | 待回填：应为 `1.0.3` |
| 自检 | `dist/SnapLite_v1.0.3.exe --selftest` | 待回填：既有 OCR / QR 结果不回退 |
