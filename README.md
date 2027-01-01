<div align="center">

<img src="doc/images/banner.png" alt="SnapLite" width="100%">

![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20x64-0078D6?logo=windows&logoColor=white)
![Language](https://img.shields.io/badge/Language-C%2B%2B20-00599C?logo=cplusplus&logoColor=white)
[![Version](https://img.shields.io/badge/version-v1.0.8-4B3FE3)](https://github.com/mylxnet/SnapLite/releases/latest)
[![License](https://img.shields.io/badge/license-MIT-green)](https://opensource.org/licenses/MIT)

[English](#english) | [中文](#中文)

</div>

<a id="中文"></a>

## ✨ 这是什么

- 一个常驻托盘的 Windows 截图工具：按 `Ctrl+Shift+O`（可改）冻结屏幕、拖拽框选，工具栏直接贴在选区旁边。
- 框选后可以画矩形、椭圆、箭头、画笔、文字，打马赛克，撤销；然后复制图片或保存为 PNG / JPG。
- 「识别文字」和「二维码识别」也在工具栏里，结果在可拖动、可编辑的面板中显示；复制成功后自动退出截图。
- 本地识别离线可用；需要更高精度时，可以接入你自己的 HTTP 识别接口。
- 按 `Ctrl+Shift+R`（可改）或托盘「录制区域」把选区录成 MP4（H.264 视频 + 可选 AAC 声音）。v1.0.7 起录制入口与截图工具栏分离：直接进入框选，松开即进入待录制，不再强制先填设置；待录制可拖动 / 缩放选区，点左上角齿轮打开非模态「录制设置」浮层即时调整保存位置、文件名、画质档位、声音与指针高亮，点左上角「开始录制」才真正开录；录制中控制条显示计时与音量电平条；选区实时透出桌面，红框 / 控制条 / 浮层不入画。
- 单文件、免安装、无需 .NET 或其他运行库；开机自启时只在托盘待命，不弹出框选。

项目主页与下载：[github.com/mylxnet/SnapLite](https://github.com/mylxnet/SnapLite)。

## 🎯 核心特性

| 特性 | 描述 |
|---|---|
| 冻结截图 | 触发后先截取整个虚拟屏，画面定格再框选，不会因为界面变化而截错 |
| 框选与微调 | 8 个手柄缩放、拖动选区移动、在选区外重新框选；实时显示像素尺寸 |
| 6 种标注 | 矩形、椭圆、箭头、画笔、文字、马赛克；6 种颜色、3 档粗细、3 档字号 |
| 马赛克 | 支持涂抹和框选两种方式；格子对齐截图坐标，导出结果与屏幕显示一致 |
| 撤销与锁定 | `Ctrl+Z` 逐笔撤销；有标注后锁定选区，避免标注与底图错位 |
| 复制 | 同时写入 `CF_DIBV5` 和 `PNG` 两种剪贴板格式，可直接粘贴到微信、画图、Office |
| 保存 | PNG / JPG 另存为，默认打开系统「图片」下的 `截图` 目录（不存在自动创建）；默认文件名带时间戳，不记忆上次目录 |
| 区域录制 | `Ctrl+Shift+R` 或托盘「录制区域」→ 直接框选（松开即进入待录制）→ 待录制点齿轮打开可选设置浮层 → 点左上角「开始录制」→ 暂停 / 停止 / 放弃；单 MP4：H.264 + AAC（关闭声音时仅 H.264 静音文件） |
| 录制设置与声音 | 画质三档：最小文件（24 FPS · 上限约 2 Mbps · AAC 96 kbps，默认）/ 均衡（30 FPS · 4 Mbps · AAC 128 kbps）/ 高清（30 FPS · 8 Mbps · AAC 160 kbps）；声音默认关闭、不记忆，支持系统声音（WASAPI 回环默认播放设备）/ 麦克风（默认录音设备）/ 两者混合；设置浮层即时写回本次草稿，目录 / 文件名 / 目标文件已存在均实时内联校验，点「开始录制」时兜底校验并定位错误字段；录制中控制条显示实时音量电平条；指针高亮开启后录制画面中鼠标周围显示半透明跟随圆环 |
| 录制不入画 | 热键 / 托盘直接框选，松开鼠标即进入「待录制」，可移动 / 8 手柄缩放选区；录制时保留选区红框、左上角控制条与设置浮层，遮罩用 `WDA_EXCLUDEFROMCAPTURE` 排除捕获，选区内 1:1 实时透出桌面；画面只含选区内容；不覆盖同名已有视频文件 |
| 识别文字 | 本地 Tesseract 5，或自建 HTTP 接口；结果可编辑、可复制 |
| 二维码 | 离线识别一个或多个二维码；网址可一键在浏览器打开，只放行 http / https |
| 系统集成 | 全局热键、托盘菜单、单实例、开机自启、Explorer 重启后自动恢复托盘图标 |
| 旧版迁移 | 首次启动自动读取 QuickOcr v1.0.1 的配置和语言包，旧目录保持不动 |
| 小而轻 | 单文件约 9.5 MB，只依赖 Windows 系统 DLL；托盘空闲内存约 12.7 MB |

## 📸 界面

| 工具栏 + 标注 | 属性栏 + 马赛克 |
|---|---|
| ![工具栏 + 标注](doc/images/toolbar.png) | ![属性栏 + 马赛克](doc/images/annotate.png) |

| 识别文字结果面板 | 设置窗口 |
|---|---|
| ![识别文字结果面板](doc/images/ocr.png) | ![设置窗口](doc/images/settings.png) |

## 🚀 快速开始

### 用户（下载即用）

从 [Releases](https://github.com/mylxnet/SnapLite/releases/latest) 下载：

| 文件 | 说明 |
|---|---|
| `SnapLite_v1.0.8.exe` | 单文件主程序。首次识别时自动下载语言包，需要联网；之后可离线使用 |
| `SnapLite_v1.0.8_portable.zip` | 便携版：exe + `tessdata\` 语言包，解压即用，完全离线 |

使用步骤：

1. 双击 `SnapLite_v1.0.8.exe`，程序启动后直接进入框选；也可以双击托盘图标，或右键托盘图标选「立即截图」。
2. 拖拽框选区域，松开鼠标后选区旁出现工具栏。
3. 需要标注就选工具；不需要就直接点「复制」、按 `Enter` / `Ctrl+C`，或双击选区。
4. 想保存就按 `Ctrl+S`，默认打开系统「图片」下的 `截图` 目录，选 PNG 或 JPG。
5. 想提取文字或二维码，点工具栏对应的按钮，在结果面板里查看、编辑、复制。

录制视频（v1.0.8 入口分离 + 可选设置浮层）：

1. 按 `Ctrl+Shift+R`，或右键托盘图标选「录制区域」；录制入口不再占用截图工具栏，直接进入录制框选。
2. 拖动框选区域，松开鼠标直接进入「待录制」：选区保留 8 个手柄，可拖动内部移动或拖手柄缩放；选区内部实时透出桌面（1:1 比例，不放大、不偏移、不压暗），便于对准正在播放的视频；左上角控制条显示「● 待录制｜齿轮｜开始录制｜取消」并跟随选区，按 `ESC` 或点「取消」退出且不产生文件。
3. 可选调整设置：点控制条上的齿轮展开非模态「录制设置」浮层（位于控制条旁，不阻塞拖动缩放）：
   - **保存位置**：输入框 + 「浏览...」选择文件夹，默认系统「视频」目录，每次重新填写、不记忆；必须为合法 Windows 绝对路径，目录不可用 / 非法字符实时内联提示。
   - **文件名**：默认 `SnapLite_yyyyMMdd_HHmmss.mp4`，可点「重新生成」；必须 `.mp4` 结尾；**若目标文件已存在会实时拦截并提示更换文件名或位置，禁止覆盖已有文件**。
   - **画质档位**：最小文件（默认，24 FPS / 上限约 2 Mbps / AAC 96 kbps）、均衡（30 FPS / 4 Mbps / 128 kbps）、高清（30 FPS / 8 Mbps / 160 kbps）。
   - **声音**：开关默认关闭、不记忆；开启后「声音来源」下拉可选系统声音（默认播放设备回环）、麦克风（默认录音设备）、两者混合（注意扬声器回声）。设备缺失或权限不足会在点「开始录制」时给出明确中文错误。
   - **指针高亮**：开关默认关闭；开启后录制画面中鼠标指针周围显示常驻跟随的半透明高亮圆环。
   - 每项改动即时写入本次待录制草稿（不写磁盘）；收起浮层不丢配置。浮层内按 `ESC` 等同取消待录制；点击遮罩任意位置或再次点击齿轮收起浮层；跨不同缩放比例显示器移动选区时会按新 DPI 重建浮层布局。
4. 点左上角「开始录制」时做最终兜底校验：不合法或目标文件已存在会自动展开浮层并聚焦出错字段，不会开始录制。
5. 录制中保留选区红框，左上角控制条显示 `● 正在录制`、计时、**音量电平条**（仅开启声音时显示，由 UI 线程轮询原子电平刷新）以及「暂停 / 继续」「停止并生成」「放弃」；暂停时变为琥珀色「已暂停」，收尾显示「正在生成视频」。暂停会同时暂停画面与声音，恢复后音画时间轴连续不跳号；停止后等待封装完成，托盘气泡提示结果。边框、控制条与浮层不会出现在成品视频中。

录制热键可在主设置窗口直接修改（默认 `Control|Shift|R`，与截图热键重复时按语义拦截并提示；启动时也会校验并按语义回退）；旧的 `RecordFps` / `RecordBitrateMbps` 字段仅保留做旧配置兼容，v1.0.4 起画质由设置浮层的画质档位决定（每次默认最小文件）。

> 提示：v1.0.8 与旧版共用单实例互斥；如果托盘里还运行着旧版（如 v1.0.4 ~ v1.0.7），请先从托盘退出旧版，再启动 `SnapLite_v1.0.8.exe`，否则会唤起旧窗口。

系统要求：

- Windows 10 / 11（x64）
- 区域录制依赖 Windows 自带的 Media Foundation H.264 编码器与 AAC 编码器；Windows N/KN 等精简版需安装「媒体功能包」，否则录制会给出中文提示
- 声音录制使用系统 WASAPI（默认播放设备回环 / 默认麦克风），不需要额外驱动；无播放设备 / 无麦克风或系统隐私权限未允许时会给出中文提示
- 无需安装 .NET、Visual C++ 运行库或其他依赖
- 无需管理员权限
- 开机自启只写入当前用户的 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`

> 程序没有代码签名。若 SmartScreen 或杀毒软件提示风险，请核对 Release 页面提供的 SHA256 后再决定是否运行；这是未签名 + 全局热键 + 截屏类工具常见的误报。

### 开发者（从源码构建）

环境要求：

- WSL2（或 Linux）与 MinGW-w64 交叉编译工具链（GCC 10，posix 线程模型）
- CMake 3.22+、Ninja、Git
- vcpkg（默认路径 `/opt/vcpkg`，可用 `VCPKG_ROOT` 覆盖）
- 依赖由 vcpkg 安装：Tesseract、Leptonica、ZXing-cpp 2.3.0、nlohmann-json、doctest

```bash
bash scripts/build.sh      # 配置并编译 Release
bash scripts/test.sh       # 运行 doctest 单元测试与 --selftest
bash scripts/package.sh    # 输出 dist/SnapLite_v1.0.8.exe 与 _portable.zip
```

构建中间文件放在 `~/build/quickocr`，不会写入项目目录。

## 🛠️ 技术栈

| 层 | 选型 | 说明 |
|---|---|---|
| 语言 / 框架 | C++20 + Win32 | 单进程、单 UI 线程；不使用 .NET / WPF |
| 界面渲染 | Direct2D + DirectWrite | 遮罩、工具栏、属性栏、标注和文字全部自绘 |
| 截图 | GDI `BitBlt` + `CAPTUREBLT` | 一次截取整个虚拟屏，按物理像素裁剪 |
| 区域录制 | GDI 抓选区帧 + WASAPI 采集 + Media Foundation Sink Writer | 抓帧 / 采音 / 编码三线程；RGB32 → H.264、48 kHz 立体声 16-bit PCM → AAC 合成单 MP4；按活动时间轴对齐音画，暂停不跳号；仅链系统库 `mfplat` / `mfreadwrite` / `mfuuid` / `ole32`，不新增运行库 |
| 图像编解码 | WIC | PNG / JPG 编码、剪贴板位图、导出合成 |
| 文字识别 | Tesseract 5（本地）/ WinHTTP（在线） | 本地离线；在线调用用户自建的 multipart 接口 |
| 二维码 | ZXing-cpp 2.3.0 | 离线识别，支持一图多码 |
| 配置 | nlohmann-json | `%AppData%\SnapLite\settings.json`，原子写入 |
| 构建 | CMake + vcpkg + MinGW-w64 | 静态链接，产物只依赖系统 DLL |
| 测试 | doctest | `test/` 单元测试，`test_trae/` 独立回归测试 |

## 🔒 数据与隐私

- 截图只保存在内存里；只有你点「保存」时才会写到你自己选择的位置，不会生成临时图片文件。
- 录制视频同样只写到你确认的保存路径；放弃录制会删除目标文件，不产生临时图片；声音只在本机采集并封装进 MP4，不上传任何画面或声音。
- 本地识别完全离线，图片不会离开本机。
- 选择「在线识别」时，选区图片会发送到你在设置里填写的接口地址；除此之外没有其他上传行为。
- 日志只记录启动、热键、会话尺寸、识别耗时和错误，不记录识别出的文字或二维码内容；日志保留 14 天。
- 没有统计、遥测或账号系统。

文件位置：

| 内容 | 路径 |
|---|---|
| 配置 | `%AppData%\SnapLite\settings.json` |
| 日志 | `%AppData%\SnapLite\logs\SnapLite_yyyyMMdd.log` |
| 语言包 | `%AppData%\SnapLite\tessdata\*.traineddata`；便携版优先读 exe 同级的 `tessdata\` |
| 默认保存目录 | 系统「图片」文件夹下的 `截图\`（不存在时自动创建；创建失败则使用图片根目录） |
| 视频默认目录 | 系统「视频」文件夹（每次重新填写，不记忆上次目录） |
| 录制设置 | 每次录制在待录制的设置浮层中即时调整，不记忆；仅录制热键 `RecordHotkey` 存于主设置窗口 / 设置文件（旧 `RecordFps` / `RecordBitrateMbps` 仅兼容保留） |

首次启动时，如果 `%AppData%\SnapLite\settings.json` 不存在，程序会从 `%AppData%\QuickOcr\` 复制旧版配置和语言包。旧目录只读，不会被修改或删除，迁移只发生一次。

## 📁 项目结构

```
SnapLite/
├── CMakeLists.txt              # 唯一版本号来源（project VERSION 1.0.8）
├── CMakePresets.json           # mingw-release 预设
├── vcpkg.json                  # 依赖清单
├── vcpkg-configuration.json    # 锁定 vcpkg 基线
├── README.md                   # 本文件
├── CHANGELOG.md                # 更新日志
├── src/
│   ├── main.cpp                # wWinMain：DPI、COM、单实例、启动参数
│   ├── app/                    # App、托盘、热键、单实例、开机自启、对话框策略
│   ├── capture/                # 截图、遮罩窗口、选区、显示器、捕获会话
│   ├── record/                 # 区域录制：录制选项纯逻辑、设置浮层、WASAPI 声音采集、抓帧、H.264/AAC 编码、控制器、指针高亮、音量电平、选区边框与左上角录制控制条
│   ├── ui/                     # Direct2D 封装、工具栏、属性栏、结果面板、布局
│   ├── annotate/               # 标注对象、撤销栈、箭头、马赛克、渲染、导出
│   ├── ocr/                    # Tesseract / HTTP 引擎、预处理、语言包、识别任务
│   ├── qr/                     # ZXing 二维码解码
│   ├── settings/               # 配置读写、校验、语言选项、快捷键录入、迁移
│   ├── dialogs/                # 帮助、关于
│   ├── util/                   # 日志、剪贴板、图片编码、另存为、路径、字符串、网址策略
│   └── res/                    # 图标、版本资源、manifest
├── test/                       # CodeBuddy 单元测试（doctest）
├── test_trae/                  # TRAE 独立测试工程
├── scripts/                    # build.sh / test.sh / package.sh / fetch-tessdata.sh
├── prototype/                  # 交互 demo 与图标设计稿
├── doc/                        # 公司端操作清单（COMPANY_GUIDE.md）、测试（TEST.md）、Windows 端构建验收（DEPLOY.md）、方案（DESIGN.md）、技术细节（PROJECT.md）、状态交接（PROJECT_STATE.md）、截图与 banner（images/）
└── dist/                       # 打包产物（不入库）
```

## 🖱️ 常用操作

| 想做什么 | 怎么做 |
|---|---|
| 开始截图 | 按 `Ctrl+Shift+O`；或双击程序 / 双击托盘图标；或右键托盘图标选「立即截图」 |
| 框选区域 | 按住鼠标左键拖拽，松开后进入微调 |
| 调整选区 | 拖动 8 个手柄缩放；拖动选区内部移动；在选区外重新框选 |
| 添加标注 | 点工具栏的矩形 / 椭圆 / 箭头 / 画笔 / 文字 / 马赛克，再在选区内绘制 |
| 调整样式 | 选中标注工具后，在下方属性栏选颜色、粗细、字号或马赛克方式 |
| 撤销 | `Ctrl+Z`，或点工具栏的撤销按钮 |
| 复制图片 | `Enter`、`Ctrl+C`、双击选区，或点「复制」按钮 |
| 保存图片 | `Ctrl+S`，默认打开系统「图片」下的 `截图` 目录，选择 PNG / JPG 和保存位置 |
| 识别文字 | 点工具栏「识别文字」，在结果面板中查看和编辑 |
| 识别二维码 | 点工具栏「二维码识别」；网址可点「在浏览器打开」 |
| 关闭结果面板 | `ESC`，或点面板右上角 × |
| 开始区域录制 | `Ctrl+Shift+R`；或右键托盘图标 →「录制区域」；不再提供截图工具栏录制入口，直接进入录制框选 |
| 选择保存位置 / 画质 / 声音 | 待录制阶段点控制条齿轮打开「录制设置」浮层：浏览选文件夹、填写文件名（可重新生成）、下拉选画质档位、按需打开声音开关并选来源、按需开启指针高亮；改动即时生效，收起浮层保留；再次点齿轮 / 点击遮罩任意处收起；浮层内 `ESC` 取消待录制 |
| 确认录制区域 | 拖动框选，松开即进入待录制；`ESC` 取消 |
| 调整待录制区域 | 待录制状态下拖动选区内部移动、拖 8 个手柄缩放；左上角控制条「待录制｜齿轮｜开始录制｜取消」跟随移动；点「开始录制」时才做最终校验并开录，点「取消」或按 `ESC` 退出且不产生文件 |
| 暂停 / 继续录制 | 左上角录制控制条上的「暂停 / 继续」，计时随暂停冻结 |
| 停止并生成视频 | 左上角录制控制条上的「停止并生成」，收尾显示「正在生成视频」与动画进度条 |
| 放弃录制 | 左上角录制控制条上的「放弃」，已写入的目标文件会被删除 |
| 打开设置 | 右键托盘图标 →「设置...」 |
| 查看帮助 / 关于 | 右键托盘图标 →「帮助手册」/「关于」 |
| 退出程序 | 右键托盘图标 →「退出」 |

> 选中标注工具时，双击选区会继续绘制，不会触发复制；回到微调状态（再点一次该工具）后双击才会复制。

## 🐛 故障排查

| 症状 | 原因 / 修复 |
|---|---|
| 按快捷键没反应 | 组合键可能被其他程序占用；打开设置换一组。也可能是程序未运行，检查托盘图标 |
| 双击托盘图标没有打开设置 | 双击托盘现在是进入框选；设置请用右键菜单 |
| 双击选区没有复制 | 当前选中了标注工具，双击会继续绘制；再点一次工具取消选中 |
| 第一次识别很慢 | 正在下载语言包（`chi_sim` / `eng` 约几 MB）；下载完成后可离线使用 |
| 提示语言包下载失败 | 网络无法访问镜像或 GitHub。手动下载 `chi_sim.traineddata`、`eng.traineddata`，放到 `%AppData%\SnapLite\tessdata\`，或 exe 同级的 `tessdata\` |
| 识别结果有错字 | Tesseract 对低分辨率、艺术字、复杂背景有限；框选时尽量只包含文字，或改用在线识别 |
| 在线识别报错 | 检查设置里的接口地址是否以 `http://` 或 `https://` 开头，接口是否按约定返回 `{"text": "..."}` |
| 剪贴板复制失败 | 剪贴板被其他程序占用；稍后重试，或改用保存 |
| 保存对话框打不开 | 查看 `%AppData%\SnapLite\logs\` 当天日志中的 HRESULT；重试或换一个目录 |
| 保存对话框没有打开在 `截图` 目录 | 系统图片目录不可访问或无权创建 `截图`；程序会自动退回图片根目录或系统默认位置，详情查看当天日志 |
| 设置文件损坏 | 程序会把损坏文件改名为 `settings.json.bad` 并使用默认值，重新设置即可 |
| 托盘图标消失 | Explorer 重启后程序会自动恢复；若没有，重启 SnapLite |
| 重复启动没有新窗口 | 正常行为：单实例会唤醒已有实例并进入框选 |
| 设置 / 帮助 / 关于打不开第二个 | 正常行为：三个窗口同一时刻只开一个，已打开时会激活并闪烁标题栏 |
| `Ctrl+Shift+R` 没反应 | 组合键可能被其他程序占用，或与截图热键冲突；修改 `settings.json` 的 `RecordHotkey`，冲突时启动会弹中文提示且不注册 |
| 录制提示缺少 H.264 / AAC 编码器 | Windows N/KN 等精简版无 Media Foundation 编码器；安装「媒体功能包」后重试，程序不会产出坏文件 |
| 录制提示未找到默认播放设备 / 麦克风 | 检查系统声音输出 / 录音设备是否存在且启用；麦克风还需在「设置 → 隐私 → 麦克风」允许桌面应用访问；或先在设置浮层关闭声音 |
| 录制无法开始 / 浮层字段标红 | 检查保存位置是否为合法 Windows 绝对路径（如 `C:\Users\你的用户名\Videos`），文件名是否含非法字符或以 `.mp4` 结尾；若提示目标文件已存在请点「重新生成」或更换文件名 / 目录；浮层与启动校验都会给出具体提示 |
| 生成的视频没有声音 | 设置浮层里「录制声音」开关默认关闭；重新录制时开启并选择声音来源（系统声音 / 麦克风 / 两者混合） |
| 视频里出现边框或控制条 | 日志若提示「防自录不可用」并带错误码，说明系统不支持 `WDA_EXCLUDEFROMCAPTURE`（需 Windows 10 2004+）；请升级系统后重试；正常情况下日志应显示「防自录：生效」 |
| 杀毒软件报毒 | 程序未签名，且会注册全局热键、截屏；核对 SHA256，必要时添加信任 |

## 📜 更新日志

详见 [CHANGELOG.md](CHANGELOG.md)。

## 📄 许可证

本项目代码采用 [MIT](https://opensource.org/licenses/MIT) 许可证。

第三方组件：

- Tesseract：Apache 2.0
- Leptonica：BSD-2-Clause
- ZXing-cpp：Apache 2.0
- 语言包数据：[tesseract-ocr/tessdata_fast](https://github.com/tesseract-ocr/tessdata_fast)

<a id="english"></a>

## English

### What is this

SnapLite is a lightweight Windows screenshot tool that lives in the system tray. Press `Ctrl+Shift+O` to freeze the screen, drag to select a region, then copy, save, annotate, or recognize text and QR codes from the floating toolbar.

Since v1.0.4 (live selection preview added in v1.0.5, scale corrected in v1.0.6) it also records a selected screen region. v1.0.7 separates the recording entry from the screenshot toolbar: press `Ctrl+Shift+R` or use the tray menu to go straight into region selection (releasing the mouse enters the armed state with live 1:1 desktop preview inside the selection). Click the gear on the top-left control bar to open a non-modal settings popover (save folder + filename with inline validation including existing-file rejection, quality preset dropdown, optional audio toggle/source, pointer highlight ring; changes apply immediately without remembering across sessions). Click Start Recording for final validation and recording; pause / stop / discard from the bar; the bar also shows a live audio level meter when audio is on. Output is a single MP4 (H.264 + AAC when audio is on, video-only silent MP4 when off), produced by Windows Media Foundation + WASAPI, so no extra runtime is needed. The selection outline, control bar and popover stay visible during recording, excluded from capture via WDA_EXCLUDEFROMCAPTURE, while the area inside stays live and transparent. v1.0.8 fixes a popover focus crash and widens the popover so all helper/error texts display fully.

### Tech Stack

- C++20 + Win32 + Direct2D / DirectWrite
- Tesseract 5 for offline OCR, optional self-hosted HTTP OCR API
- ZXing-cpp for QR decoding
- WIC for PNG / JPEG encoding, Media Foundation Sink Writer for H.264/MP4 recording
- CMake + vcpkg + MinGW-w64 for builds

### Quick Start

Download `SnapLite_v1.0.8.exe` (single file; downloads language data on first OCR) or `SnapLite_v1.0.8_portable.zip` (offline, includes `tessdata\`) from [Releases](https://github.com/mylxnet/SnapLite/releases/latest). Run it, press `Ctrl+Shift+O` to capture or `Ctrl+Shift+R` to record a region, then use the toolbar / control bar. Windows N/KN editions need the Media Feature Pack for H.264/AAC recording.

Build from source:

```bash
bash scripts/build.sh
bash scripts/test.sh
bash scripts/package.sh
```

### Data & Privacy

Screenshots stay in memory and are written to disk only when you save them. Local OCR is fully offline. Online OCR sends the selected image only to the endpoint you configure. Logs never contain recognized text or QR contents.

### License

MIT. Third-party components: Tesseract (Apache 2.0), Leptonica (BSD-2-Clause), ZXing-cpp (Apache 2.0), tessdata_fast language data.
