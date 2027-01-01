# SnapLite v1.0.8 公司电脑操作说明

> 从拉取功能分支到验收结论的完整操作清单。
> 适用：公司 Windows 10 / 11 x64 电脑 · 2027-01-02 · 目标版本 `v1.0.8`（区域录制 + 入口分离 / 设置浮层 / 指针高亮 / 音量电平条 + 浮层焦点崩溃与文字截断修复）· 分支 `feature/record-v103`
> 本文件随 `feature/record-v103` 分发；更细的环境与发布规则见 [DEPLOY.md](DEPLOY.md)，用例与实机验收结果见 [TEST.md](TEST.md) 第十一节（v1.0.8 / v1.0.7）、第十节（v1.0.6）、第九节（v1.0.5）与第八节（v1.0.4）。

## TL;DR · 先看这 4 条

1. 公司电脑负责编译、跑测试、打包、按人工验收清单（`TEST.md` 第八节 8.4）验收、回填结果并反馈结论。
2. 代码只在分支 `feature/record-v103` 上；远端 `main` 与现有 Release 全程保持 `v1.0.2`，验收期间任何人不许动。
3. 有问题不要在公司端直接改源码推送，把现象、日志 HRESULT、当前 commit 发回，按「一轮一提交」回修后再拉分支复测。
4. exe / zip 等二进制产物不回传仓库；验收满意、由用户拍板后，合并 `main` 与打 `v1.0.6` tag 由发布方执行。

区域录制功能基于 Media Foundation Sink Writer（H.264 / AAC / MP4）与 WASAPI 声音采集，只链 Windows 系统库，不新增第三方运行库。

**三条红线**：不要动 `main`、不要打 tag、不要发 Release、不要 force push；不要在公司端改源码后覆盖推送；`vcpkg.json` 的 `version` 固定 `1.0.0`，不随程序版本升级（改它会触发依赖缓存全量失配与重编）。

验收期间 `main` 不动，意味着如果区域录制不满意，远端从头到尾都是已验证的 v1.0.2，零回滚成本。git 是唯一同步通道，二进制产物不入库。

---

## 一、先搞清分工与边界

| 角色 | 做什么 | 不做什么 |
|---|---|---|
| 发布侧 | 源码、脚本文档、本地中文提交、push 功能分支、验收满意后合并与发版 | 不擅自推送 / 打 tag |
| 公司 Windows 端 | 拉取功能分支、WSL2 交叉编译、doctest / TRAE / `--selftest`、打包、人工验收、回填与反馈 | 不动 `main`、不打 tag、不发 Release、不改源码后覆盖推送 |

---

## 二、环境准备

全部构建动作在公司电脑的 WSL2 Ubuntu 22.04 内、仓库根目录执行；真机人工验收在 Windows 桌面侧执行。国内网络建议先配置 apt / vcpkg 二进制缓存 / GitHub 代理等国内镜像源，镜像配置写在本机环境或环境变量中，不改仓库脚本。

| 项 | 要求 | 说明 |
|---|---|---|
| 操作系统 | Windows 10 / 11 x64 | 录制需系统自带 Media Foundation 的 H.264 / AAC 编码器与可用声音设备（关闭声音可无设备）；N / KN 精简版需装「媒体功能包」 |
| WSL2 | Ubuntu 22.04（jammy） | `wsl --install -d Ubuntu-22.04`；仓库脚本在 WSL 内运行 |
| 交叉编译器 | MinGW-w64 GCC 10+，**posix 线程模型** | `sudo apt install g++-mingw-w64-x86-64-posix`；`std::jthread` 需要 posix 线程 |
| 构建工具 | CMake 3.22+、Ninja、Git、zip | `sudo apt install cmake ninja-build git zip` |
| vcpkg | 默认 `/opt/vcpkg`，可用 `VCPKG_ROOT` 覆盖 | `CMakePresets.json` 的 `CMAKE_TOOLCHAIN_FILE` 指向 `/opt/vcpkg/scripts/buildsystems/vcpkg.cmake`；确认该路径已有可用安装 |
| 依赖 | 由 vcpkg 按 `vcpkg.json` 安装 | Tesseract、Leptonica、ZXing-cpp 2.3.0、nlohmann-json、doctest；首次编译较慢 |
| 语言包 | `bash scripts/fetch-tessdata.sh` | 下载 eng / chi_sim 到 `~/build/quickocr/tessdata`，供 `--selftest` 与便携版打包 |

```bash
wsl --install -d Ubuntu-22.04
sudo apt update
sudo apt install -y g++-mingw-w64-x86-64-posix cmake ninja-build git zip
```

录制链接的系统库是 `mfplat` / `mfreadwrite` / `mfuuid`（Media Foundation Sink Writer）与 `comctl32`（状态条控件），都是 Windows 系统库，由 MinGW-w64 完整版工具链提供，不要为此引入 vcpkg 依赖。若报 MF 头文件缺失，先检查工具链是否含 `mfapi.h` / `mfreadwrite.h` / `mfidl.h`；v1.0.4 起音频采集还需 `mmdeviceapi.h` / `audioclient.h`（同样由 MinGW-w64 完整工具链提供，无新增链接库；切勿把 WASAPI 头与 MF 头放进同一 `.cpp`）。

---

## 三、获取代码（只认功能分支）

区域录制的代码只在 `feature/record-v103` 分支，`main` 仍是 v1.0.2。

```bash
# 首次
git clone https://github.com/mylxnet/SnapLite.git
cd SnapLite
git fetch origin
git checkout -b feature/record-v103 origin/feature/record-v103
# 后续每轮（已在该分支上）
git pull --ff-only origin feature/record-v103
git log -3 --oneline
git branch --show-current        # 必须是 feature/record-v103
```

> **核对点**：`git branch --show-current` 必须是 `feature/record-v103`。若显示 `main`，`bash scripts/build.sh` 会编译出没有录制功能的 v1.0.2，后面所有验收都白做。

本机 git 若尚未设置身份，先执行 `git config user.name "你的名字"` 与 `git config user.email "你的邮箱"`；自动生成的身份不会显示在 GitHub 贡献者里。

---

## 四、构建、测试与打包

注意顺序：`test.sh` 既跑 doctest 又跑 `--selftest`，后者需要 `dist/SnapLite_v1.0.6.exe`，所以必须先 `package` 再 `test`。语言包要在 `package` 前取回，否则便携 zip 里会缺 `tessdata`。

```bash
bash scripts/build.sh            # CMake 配置 + MinGW-w64 Release 编译
bash scripts/fetch-tessdata.sh    # 首次 / 打包前，取回语言包
bash scripts/package.sh           # dist/SnapLite_v1.0.6.exe 与 _portable.zip，末尾打印体积与 SHA256
bash scripts/test.sh              # doctest + 主程序 --selftest
# TRAE 独立复核工程（只读复用 src/，另写用例）
cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae
```

- 构建中间文件放 `~/build/quickocr`，不写项目目录；`dist/` 与 `*.exe` / `*.zip` 被 `.gitignore` 排除。
- 录制用例在 `test/test_record.cpp`（R1–R31；v1.0.4 新增 R17–R22、v1.0.7 新增 R23–R31）、`test/test_settings.cpp`（U16 录制热键语义回退）与 `test_trae/test_trae_record.cpp`（T-REC-08..11）等；v1.0.7 还新增 `RecordOptions`、`RecordSettingsPopover` 定位、`PointerHighlight`、`ComputeRms` 等用例。两个测试目标都已登记 `src/record/*.cpp` 与 MF 系统库；旧 `RecordSettingsDialog.cpp` 已移出主构建（文件暂留待确认删除）。当前实测：doctest **148/148 用例、1316/1316 断言**；TRAE 独立复核 **508/508 用例、62,402/62,402 断言**（`test_trae_toolbar.cpp` 同步 15 项 / 447 宽度）；`--selftest` 通过。
- 版本号唯一来源是 `CMakeLists.txt` 的 `project(SnapLite VERSION 1.0.8 ...)`，`version.h`、exe 版本资源、托盘 tip、产物名由它派生。核对三处一致：CMakeLists ↔ 界面 ↔ 文档 / 产物名。

---

## 五、人工验收清单（v1.0.8 崩溃修复 + 新流程 + 审查整改 + 历史回归）

先按 [TEST.md](TEST.md) 第十一节 11.2 验收 v1.0.8（入口分离、设置浮层、目标文件已存在拦截、浮层焦点不崩溃、指针高亮、电平条、录制热键），再回归下表 v1.0.4 / v1.0.5 / v1.0.6 项目（表中「设置对话框」旧流程已改为待录制阶段齿轮浮层）。本轮代理实机验收结果已回填 [TEST.md](TEST.md) 11.2，下表保留给公司端复核，逐项执行后在「结论」列填通过 / 不通过 + 现象。

| 项 | 验收内容 | 结论 |
|---|---|---|
| 1 | 编译通过、单文件、无新增运行库；`SnapLite_v1.0.8.exe` 属性版本号为 `1.0.8`；启动前已退出旧版托盘实例；截图工具栏 15 项且无录制图标 | 待填 |
| 1b | `Ctrl+Shift+R` / 托盘「录制区域」直接框选进入待录制；控制条「待录制｜齿轮｜开始录制｜取消」；选区内 1:1 实时透出；`ESC` 取消不产文件（v1.0.8 入口分离） | 待填 |
| 2 | 点齿轮展开非模态「录制设置」浮层：保存位置 / 浏览、文件名 / 重新生成、画质档位、声音开关 + 来源、指针高亮；改动即时生效、收起浮层保留、不写盘；点击遮罩任意位置或再点齿轮收起；浮层内 `ESC` 取消待录制；跨高 DPI 不错位 | 待填 |
| 3 | 校验：保存位置空 / 相对 / 非法字符，文件名缺 `.mp4` / 非法字符 / 保留名 / 只有扩展名，以及**目标文件已存在**，均被浮层红字实时拦截并聚焦；点开始录制自动展开浮层定位，不开始录制；已有文件内容不变 | 待填 |
| 4 | 待录制可拖动 / 8 手柄缩放、控制条与浮层跟随；点「开始录制」才开录；取消 / `ESC` 退出且目标目录无文件 | 待填 |
| 5 | 声音：系统声音 / 麦克风 / 两者混合生成的单 MP4 音画同步、播放器正常；关闭声音生成静音 MP4；三档画质体积小 → 中 → 大；录制中电平条随音量跳动 | 待填 |
| 6 | 指针高亮开启后录制并移动鼠标，成品 MP4 中指针周围可见高亮圆环；关闭后无圆环 | 待填 |
| 7 | 暂停 / 继续：暂停 1 秒后恢复，音画均不含暂停段且同步；放弃后新文件删除且不误删已有文件；停止收尾显示「正在生成视频」 | 待填 |
| 8 | 遮罩、选区红框、控制条、设置浮层均不入画（日志「防自录：生效」）；首帧方向正确；选区外不压暗、内部实时透出桌面且鼠标穿透 | 待填 |
| 9 | 无播放设备 / 无麦克风 / 拒绝权限 / N-KN 缺 H.264-AAC 编码器时有明确中文提示，不静默、不产坏文件 | 待填 |
| 10 | 多显示器负坐标与 125% / 150% DPI 下区域、控制条、浮层位置与尺寸一致；1080p 内存无持续增长 | 待填 |
| 11 | 录制中再次触发截图 / 录制被忽略；托盘「退出」不吞 `WM_QUIT`；主设置窗口「录制快捷键」可修改，与截图热键语义重复（含大小写 / 别名）被拦截；手工改 `settings.json` 语义重复时加载回退默认 | 待填 |
| 12 | 旧配置兼容：含 `RecordFps` / `RecordBitrateMbps` 的旧 `settings.json` 正常启动，录制以浮层档位为准 | 待填 |

---

## 六、回填与反馈

把下列结果回填 [TEST.md](TEST.md) 第十一节 11.2，并把表、人工验收结论、日志与当前 commit hash 一起发回发布侧。

| 项 | 方法 | 结果 |
|---|---|---|
| doctest 用例 / 断言 | `bash scripts/test.sh` 的 `[doctest]` 汇总 | 148 / 148 用例、1316 / 1316 断言通过；`--selftest` 通过 |
| TRAE 独立复核 | `cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae` 后运行 | 508 / 508 用例、62,402 / 62,402 断言通过 |
| exe 体积 / SHA256 | `bash scripts/package.sh` 末尾输出 | `SnapLite_v1.0.8.exe` 9,540,608 字节 SHA256 `e4176926da081ca19eb518d932105c894b6b962a437318042638139d85992ba6`；便携包 `SnapLite_v1.0.8_portable.zip` 8,014,947 字节 SHA256 `9acc6b364c63e585959fe1305b804632c3ec512738ba32b3ec0afb58f624c8d6` |
| 代理实机验收 | 按 `doc/TEST.md` 第十一节 11.2 执行 | 已完成并回填：1–7 项主体通过；高 DPI / 多屏、无麦克风 / 拒绝权限、网络边界未测（详见 TEST.md 11.2） |
| DLL 依赖 | `x86_64-w64-mingw32-objdump -p dist/SnapLite_v1.0.6.exe` | 已实测：仅系统 DLL（ADVAPI32、COMCTL32、DWrite、GDI32、KERNEL32、MFPlat、MFReadWrite、PSAPI、SHELL32、USER32、WINHTTP、WS2_32、d2d1、dbghelp、msvcrt、ole32） |
| 版本资源 | Windows `GetFileVersionInfo` | 已实测：`FileVersion=1.0.6`、`ProductVersion=1.0.6`、`OriginalFilename=SnapLite_v1.0.6.exe` |
| 自检 | `dist/SnapLite_v1.0.6.exe --selftest` | 已实测：通过（OCR 含 SnapLite，二维码一致） |

反馈信息建议固定包含：

- 当前 commit（`git log -1 --oneline`）；
- 失败项编号与复现步骤；
- `%AppData%\SnapLite\logs\` 当天日志片段与 HRESULT；
- doctest / `--selftest` 输出、exe SHA256 与体积；
- 是否需要 macOS 侧回修。

回修按「一轮一提交」push 到 `feature/record-v103`，公司端再 `git pull --ff-only origin feature/record-v103` 复测。

---

## 七、排错索引与常见问题

顺序建议：先看 `%AppData%\SnapLite\logs\` 当天日志中的 HRESULT，再查 [PROJECT.md](PROJECT.md) 的 MF 管线、线程与关闭顺序（逐文件接口与状态机也在其中），再看 [PROJECT_STATE.md](PROJECT_STATE.md) 第六节踩坑记录（现象—根因—修复—教训），方案取舍看 [DESIGN.md](DESIGN.md)。这几份过程文档自 2026-12-28 起随功能分支分发，clone 后直接可读；公司端环境搭建与验收入口看 [DEPLOY.md](DEPLOY.md)。

| 症状 | 原因 / 处理 |
|---|---|
| `cmake --preset mingw-release` 找不到 vcpkg | 确认 `/opt/vcpkg` 存在，或设 `VCPKG_ROOT` 与 `VCPKG_INSTALLED_DIR`；`CMakePresets.json` 里 `CMAKE_TOOLCHAIN_FILE` 硬编码为 `/opt/vcpkg` |
| 首次配置极慢 / zlib 反复重生成 ninja 清单 | 检查是否误改了 `vcpkg.json` 的 `version`；回退 `1.0.0` 后清理 `~/build/quickocr/vcpkg_installed` 重建 |
| `std::jthread` / `<jthread>` 相关编译错误 | MinGW-w64 必须是 posix 线程模型的 GCC 10+，且 CMake 使用 C++20 |
| 链接报 `mfplat` / `mfreadwrite` / `mfuuid` 找不到 | 更新完整版 MinGW-w64；这三个是 Windows 系统库，由工具链提供，不是 vcpkg 包 |
| `test.sh` 提示 exe 不存在 | 先跑 `build.sh`，再跑 `package.sh`，最后 `test.sh` |
| 提示缺少 H.264 编码器 | Windows N / KN 精简版或 MF 组件被裁剪，安装「媒体功能包」后重试；程序不会静默产出坏文件 |
| 录制热键不生效 | `RecordHotkey` 与截图热键冲突或被占用，改 `%AppData%\SnapLite\settings.json`；冲突时启动会有中文气泡提示 |
| 拉下来没有 `src/record/`、README 还是 v1.0.2 | 停在 `main` 了；`git checkout -b feature/record-v103 origin/feature/record-v103` 后重拉 |

---

## 八、验收结论与后续

结论只有两种，公司端只需反馈结论，不执行合并与发版动作。

```
开始验收 → 编译 / 测试 / 打包 → 12 项验收
    ├─ 不满意 / 有问题 → 回传现象 + 日志 + commit → macOS 侧一轮一提交回修 → 再拉取复测（回到验收）
    └─ 满意 → 回传结论 → 用户拍板 → macOS 侧合并 + 打 tag + 发 Release
```

- **不满意**：不做任何远端操作，`main` 保持 v1.0.2、Release 不变，分支可留可删；公司端无需任何回滚。
- **满意**：通知发布侧，由用户拍板后才执行 `git checkout main` → `git pull --ff-only origin main` → `git merge --ff-only feature/record-v103` → `git tag v1.0.6` → `git push origin main --tags`，并建 GitHub Release（附件 ASCII 名 `SnapLite_v1.0.6.exe` / `SnapLite_v1.0.6_portable.zip`，附 SHA256 与下载 / 用法说明）。
- 发布前核对版本号三处一致：`CMakeLists.txt` ↔ 界面（`version.h` 派生 + `by Mr lin`）↔ README / CHANGELOG / 产物名。

---

## 九、附录：命令速查与关键路径

| 命令 / 路径 | 作用 |
|---|---|
| `git pull --ff-only origin feature/record-v103` | 每轮回修后拉取最新功能分支 |
| `bash scripts/build.sh` | CMake 配置 + 编译，中间产物 `~/build/quickocr` |
| `bash scripts/fetch-tessdata.sh` | 语言包到 `~/build/quickocr/tessdata` |
| `bash scripts/package.sh` | `dist/` 下 exe 与便携 zip，输出体积 / SHA256 |
| `bash scripts/test.sh` | doctest + `--selftest`，需 build 与 package 产物 |
| `cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae` | TRAE 独立复核工程 |
| `%AppData%\SnapLite\logs\` | 运行日志与 HRESULT，排错第一现场 |
| `%AppData%\SnapLite\settings.json` | `RecordHotkey` / `RecordFps` / `RecordBitrateMbps` 配置 |
| `doc/COMPANY_GUIDE.md` | 本文件，公司端操作总清单 |
| `doc/DEPLOY.md` · `doc/TEST.md` · `doc/PROJECT.md` · `doc/PROJECT_STATE.md` · `doc/DESIGN.md` | 部署、测试、技术细节、踩坑记录、方案取舍 |

本说明依据仓库内 `doc/DEPLOY.md`、`doc/TEST.md` 第七节与 `scripts/` 下脚本整理，命令与版本以仓库当前 `feature/record-v103` 分支为准；脚本行为有出入时以脚本实际输出为准并反馈 macOS 侧同步修订文档。
