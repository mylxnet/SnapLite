# SnapLite v1.0.8 公司端（Windows）构建与验收指南

> 适用版本：**v1.0.8**（区域录制 + 入口分离 / 设置浮层 / 指针高亮 / 音量电平条 + 浮层焦点崩溃与文字截断修复）。
> 开发与验收按**路径 C**：源码、脚本、文档在 Windows 环境（WSL2 + MinGW-w64）产出并 push 到**独立分支 `feature/record-v103`**；**编译、单元测试、真实验收在 Windows 机器上完成**。
> **分支策略（用户 2026-12-28 决定）**：验收期间远端 `main` 与现有 Release **始终保持 v1.0.2（`31342d2`）不变**；只有验收满意、由用户拍板后才合并进 `main` 并打 `v1.0.8` tag。若对区域录制不满意，远端无需任何回滚操作，分支可留可删。
> **公司端先看 [COMPANY_GUIDE.md](COMPANY_GUIDE.md)**：一份从拉取分支、环境准备、构建测试打包、人工验收到结论反馈的完整操作清单；本文件是它的部署与发布细则。
> 测试计划、用例清单与人工验收项见 [TEST.md](TEST.md) 第十一节（v1.0.8 崩溃修复验收 / v1.0.7 录制交互重构与审查整改）、第十节（v1.0.6）、第九节（v1.0.5）、第八节（v1.0.4 历史）；功能与变更见 [CHANGELOG.md](../CHANGELOG.md)。

---

## 一、整体流程

```
macOS 侧：改码 → 本地中文提交 → 说明内容后 push feature/record-v103
                                      ↓
公司端：拉取功能分支 → WSL2 交叉编译 → doctest / --selftest → 打包
                → 按 TEST.md 第七节 12 项人工验收 → 回填发布前检查表
                                      ↓
        有问题则回修再 push 分支（一轮一提交）；满意后再合并 main + 打 v1.0.6 tag
```

- git 是唯一同步通道；二进制产物（exe / zip）**不回传仓库**。
- 验收期间 `main` 不动，所以不满意时**没有回滚成本**：远端从头到尾都是已验证的 v1.0.2。
- 推送、合并 `main`、打 `v1.0.6` tag、发 Release 前先说明内容并等确认，不擅自执行。

---

## 二、公司端环境搭建

### 2.1 系统与工具链

| 项 | 要求 | 说明 |
|---|---|---|
| 操作系统 | Windows 10 / 11 x64 | 录制功能需系统自带 Media Foundation 的 H.264 编码器；N/KN 等精简版需装「媒体功能包」 |
| WSL2 | Ubuntu 22.04（jammy） | `wsl --install -d Ubuntu-22.04`；仓库脚本在 WSL 内运行 |
| 交叉编译器 | MinGW-w64 GCC 10+，**posix 线程模型** | `sudo apt install g++-mingw-w64-x86-64-posix`；`std::jthread` 需要 posix 线程 |
| 构建工具 | CMake 3.22+、Ninja、Git、zip | `sudo apt install cmake ninja-build git zip` |
| vcpkg | 默认 `/opt/vcpkg`，可用 `VCPKG_ROOT` 覆盖 | `CMakePresets.json` 的 `CMAKE_TOOLCHAIN_FILE` 指向 `/opt/vcpkg/scripts/buildsystems/vcpkg.cmake` |
| 依赖 | 由 vcpkg 按 `vcpkg.json` 安装 | Tesseract、Leptonica、ZXing-cpp 2.3.0、nlohmann-json、doctest；首次编译较慢 |
| 语言包 | `bash scripts/fetch-tessdata.sh` | 供 `--selftest` 与便携版打包使用 |

> 国内网络环境建议一律配置国内镜像源（apt / vcpkg 二进制缓存 / GitHub 代理），避免首次依赖拉取失败；镜像配置写在本机环境或 CI 变量中，不改仓库脚本。

### 2.2 关于录制新增的系统库与头文件

录制（含 v1.0.4 引入的声音录制）只链接 Windows 自带系统库，不需要 vcpkg 新依赖：

| 库 | 用途 |
|---|---|
| `mfplat` / `mfreadwrite` / `mfuuid` | Media Foundation Sink Writer（H.264/MP4 编码） |
| `comctl32` | 设置 / 帮助 / 关于窗口的公共控件（录制边框与左上角控制条为 GDI 自绘，不依赖进度条控件） |

v1.0.4 声音采集使用 WASAPI，依赖 MinGW-w64 完整工具链的 `mmdeviceapi.h` / `audioclient.h`；COM 仍链接已有的 `ole32` / `uuid`，**没有新增任何第三方库或系统库**。注意 `audioclient.h`（引入 ksmedia）与 Media Foundation 的 `mfapi.h` 不能出现在同一 `.cpp`，工程已拆分为 `AudioCapture.cpp`（仅 WASAPI）与 `VideoEncoder.cpp`（仅 MF），不要合并。录制设置对话框为纯 Win32 自绘控件，使用已有 `shell32` / `ole32`。

MinGW-w64 交叉工具链下，硬件 MFT 的 GUID 通过 `__MINGW32__` / `__MINGW64__` 条件编译跳过，走 Sink Writer 默认软件 MFT；若编译期报 MF 头文件缺失，优先检查 MinGW-w64 是否为完整版（含 `mfapi.h` / `mfreadwrite.h` / `mfidl.h`），**不要为此引入 vcpkg 依赖**。

> **`vcpkg.json` 的 `version` 固定 `1.0.0`，不要随程序版本升级**：vcpkg 的 ABI 哈希包含清单版本，改它会让已缓存依赖全部失配并触发全量重编（历史踩坑见 [TEST.md](TEST.md) 第六节）。

---

## 三、获取代码

区域录制的代码在分支 `feature/record-v103` 上，`main` 仍是 v1.0.2，**必须切到功能分支**才能看到录制源码与本文档。

```bash
# 首次
git clone https://github.com/mylxnet/SnapLite.git
cd SnapLite
git fetch origin
git checkout -b feature/record-v103 origin/feature/record-v103
# 后续每轮（在该分支上）
git pull --ff-only origin feature/record-v103
git log -3 --oneline
git branch --show-current        # 应输出 feature/record-v103
git tag --list | tail -5
```

核对点：`git branch --show-current` 必须是 `feature/record-v103`；若显示 `main`，`bash scripts/build.sh` 会编译出没有录制功能的 v1.0.2。

若本机 git 尚未设置身份，先配置再提交（自动生成的 `admin@admindeMac-mini.local` 之类身份不会显示在 GitHub 贡献者里）：

```bash
git config user.name "你的名字"
git config user.email "你的邮箱"
```

---

## 四、构建、测试与打包

全部在 WSL 内、仓库根目录执行：

```bash
bash scripts/build.sh            # CMake 配置 + MinGW-w64 Release 编译；中间产物在 ~/build/quickocr
bash scripts/fetch-tessdata.sh   # 首次 / 打包前，语言包到 ~/build/quickocr/tessdata
bash scripts/package.sh          # 输出 dist/SnapLite_v1.0.6.exe 与 SnapLite_v1.0.6_portable.zip
bash scripts/test.sh             # WSL 互操作运行 SnapLite_tests.exe（doctest）+ 主程序 --selftest
```

TRAE 独立复核工程（只读复用 `src/`，另写用例）：

```bash
cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae
```

要点：

- 构建中间文件放 `~/build/quickocr`，不写项目目录；`dist/` 与 `*.exe` / `*.zip` 被 `.gitignore` 排除。
- `test.sh` 依赖 `~/build/quickocr/SnapLite_tests.exe` 与 `dist/SnapLite_v1.0.8.exe`，所以顺序是 **build → fetch-tessdata（首次）→ package → test**；若把 test 提前，会在跑完 doctest 后提示先执行 package 并退出。
- 录制用例在 `test/test_record.cpp`（R1–R31，v1.0.4 新增 R17–R22、v1.0.7 新增 R23–R31）与 `test/test_settings.cpp`（U16 录制热键语义重复回退 `Settings::Load`）、`test_trae/test_trae_record.cpp`（T-REC-08..11）等；v1.0.5 / v1.0.6 为实时预览修复与比例修正，v1.0.8 修复浮层焦点崩溃与文案截断。两个测试目标均已登记 `src/record/*.cpp` 与 MF 系统库；旧 `RecordSettingsDialog.cpp` 已移出主构建（文件保留待确认删除，TRAE 工程 GLOB 会继续编译它，不影响通过）。当前实测：doctest **148 / 148 用例、1316 / 1316 断言**；TRAE 独立复核 **508 / 508 用例、62,402 / 62,402 断言**（`test_trae_toolbar.cpp` 同步 15 项 / 447 宽度）；`--selftest` 通过。
- 版本号唯一来源是 `CMakeLists.txt` 的 `project(SnapLite VERSION 1.0.8 ...)`，`version.h`、exe 版本资源、托盘 tip、产物名由它派生。三处一致核对：CMakeLists ↔ 界面 ↔ 文档 / 产物名。

---

## 五、验收与回填

1. 按 [TEST.md](TEST.md) **第十一节 11.2「人工验收结果（v1.0.8）」**复核（本轮已完成实机验收，同时按第十节 / 第九节 / 第八节项目回归），重点是：
   - **v1.0.8 重点**：截图工具栏 15 项且无录制图标；`Ctrl+Shift+R` / 托盘「录制区域」直接框选进入待录制；齿轮展开非模态设置浮层（保存位置 / 文件名 / 画质 / 声音 / 指针高亮），改动即时生效；**已存在目标文件被浮层实时拦截 + 开始录制兜底 + 聚焦文件名且不崩溃、不覆盖不误删**；点击遮罩任意位置收起浮层；浮层 ESC 取消待录制；跨 DPI 不错位；录制中电平条随音量跳动；指针高亮进入 MP4；浮层宽度 440 后文字无截断；
   - 保存位置 / 文件名非法输入被浮层内联拦截并给出中文修正建议；无播放设备 / 无麦克风 / 拒绝权限时给中文错误气泡且不产生坏文件；Windows N/KN 缺 H.264 / AAC 编码器时有中文提示；
   - 系统声音 / 麦克风 / 两者混合 / 关闭声音分别录制，音画同步、暂停恢复；主设置页可修改录制快捷键且语义重复被拦截；
   - 遮罩、选区红框、控制条、浮层均不入画（日志应有「防自录：生效」）；多显示器负坐标与 125% / 150% DPI；1080p 下内存无持续增长。
2. 把 doctest 用例数 / 断言数、TRAE 复核结果、exe 体积与 SHA256、DLL 依赖、版本资源、`--selftest` 结果回填 [TEST.md](TEST.md) 第八节（当前已由 2027-01-01 环境实测回填，人工结论待用户填写）。
3. 若首帧上下颠倒或出现编码错误，先看 `%AppData%\SnapLite\logs\` 当天日志中的 HRESULT，再按 `doc/PROJECT.md` 的 MF 管线、线程与关闭顺序排查；逐文件接口与状态机也在该文档。`doc/PROJECT_STATE.md` 第六节有踩坑记录（现象—根因—修复—教训），`doc/DESIGN.md` 有方案取舍。这三份文档自 2026-12-28 起随 `feature/record-v103` 分发，clone 后直接可读，无需单独索取。
4. 验收未通过的项按「一轮一提交」回修，再 `git pull --ff-only origin feature/record-v103` 复测，不要在公司端直接改源码后覆盖推送。
5. **验收结论分两种**：不满意 → 不做任何远端操作，`main` 保持 v1.0.2；满意 → 通知 macOS 侧，经确认后按第六节合并与发布。

---

## 六、发布规则（仅验收满意、用户确认后执行）

合并与打 tag 前先说明内容并等用户确认，macOS 侧不擅自执行：

```bash
git checkout main
git pull --ff-only origin main
git merge --ff-only feature/record-v103
git tag v1.0.6
git push origin main --tags
```

- **验收不满意时以上命令全部不执行**：远端 `main` 保持 v1.0.2，Release 不变；需要清理时再单独确认删除远端分支。
- 打语义化 tag `v1.0.6`，建 GitHub Release；附件用 ASCII 文件名 `SnapLite_v1.0.6.exe` / `SnapLite_v1.0.6_portable.zip`，附 SHA256 与下载 / 用法说明。
- 版本号三处一致：`CMakeLists.txt` ↔ 界面（`version.h` 派生 + `by Mr lin`）↔ README / CHANGELOG / 产物名。
- 发布文档（README / CHANGELOG / TEST / 本文件）与代码同步；`doc/DESIGN.md`、`doc/PROJECT.md`、`doc/PROJECT_STATE.md` 自 2026-12-28 起随功能分支分发，供公司端排错查阅；`doc/tasks/` 临时任务清单仍只留本机，不上传。

---

## 七、常见问题

| 症状 | 原因 / 处理 |
|---|---|
| `cmake --preset mingw-release` 找不到 vcpkg | 确认 `/opt/vcpkg` 存在，或设 `VCPKG_ROOT` 与 `VCPKG_INSTALLED_DIR`；`CMakePresets.json` 里 `CMAKE_TOOLCHAIN_FILE` 硬编码为 `/opt/vcpkg` |
| 首次配置极慢 / zlib 反复重生成 ninja 清单 | 检查是否误改了 `vcpkg.json` 的 `version`；回退 `1.0.0` 后清理 `~/build/quickocr/vcpkg_installed` 重建 |
| `std::jthread` / `<jthread>` 相关编译错误 | MinGW-w64 必须是 posix 线程模型的 GCC 10+，且 CMake 使用 C++20 |
| 链接报 `mfplat` / `mfreadwrite` / `mfuuid` 找不到 | 更新完整版 MinGW-w64；这三个是 Windows 系统库，由工具链提供，不是 vcpkg 包 |
| `test.sh` 提示 exe 不存在 | 先跑 `build.sh`，再跑 `package.sh`，最后 `test.sh` |
| 提示缺少 H.264 / AAC 编码器 | Windows N/KN 精简版或 MF 组件被裁剪，安装「媒体功能包」后重试；程序不会静默产出坏文件 |
| 提示未找到默认播放设备 / 麦克风 | 检查系统声音输出 / 录音设备是否启用；麦克风需在系统隐私设置允许桌面应用访问；或先在录制设置关闭声音 |
| 编译报 `audioclient.h` / `TAG_*` 重复定义 | 不要把 WASAPI 头与 Media Foundation 头放进同一 `.cpp`；保持 `AudioCapture.cpp` 与 `VideoEncoder.cpp` 分离 |
| 录制热键不生效 | `RecordHotkey` 与截图热键冲突或被占用，改 `%AppData%\SnapLite\settings.json`；冲突时启动会有中文气泡提示 |
| 拉下来没有 `src/record/`、README 还是 v1.0.2 | 停在 `main` 了；`git checkout -b feature/record-v103 origin/feature/record-v103` 后重拉 |
