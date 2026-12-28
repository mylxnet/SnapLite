# SnapLite v1.0.3 公司端（Windows）构建与验收指南

> 适用版本：**v1.0.3**（区域录制）。
> 开发与验收分工按**路径 C**：源码、脚本、文档在 macOS 侧产出并 push 到**独立分支 `feature/record-v103`**；**编译、单元测试、真实验收全部在公司 Windows 机器上完成**。macOS 侧不构建、不运行、不测试 Windows 程序。
> **分支策略（用户 2026-12-28 决定）**：验收期间远端 `main` 与现有 Release **始终保持 v1.0.2（`31342d2`）不变**；只有验收满意、由用户拍板后才合并进 `main` 并打 `v1.0.3` tag。若对区域录制不满意，远端无需任何回滚操作，分支可留可删。
> **公司端先看 [COMPANY_GUIDE.md](COMPANY_GUIDE.md)**：一份从拉取分支、环境准备、构建测试打包、12 项人工验收到结论反馈的完整操作清单；本文件是它的部署与发布细则。
> 测试计划、用例清单与人工验收项见 [TEST.md](TEST.md) 第七节；功能与变更见 [CHANGELOG.md](../CHANGELOG.md)。

---

## 一、整体流程

```
macOS 侧：改码 → 本地中文提交 → 说明内容后 push feature/record-v103
                                      ↓
公司端：拉取功能分支 → WSL2 交叉编译 → doctest / --selftest → 打包
                → 按 TEST.md 第七节 12 项人工验收 → 回填发布前检查表
                                      ↓
        有问题则回修再 push 分支（一轮一提交）；满意后再合并 main + 打 v1.0.3 tag
```

- git 是唯一同步通道；二进制产物（exe / zip）**不回传仓库**。
- 验收期间 `main` 不动，所以不满意时**没有回滚成本**：远端从头到尾都是已验证的 v1.0.2。
- 推送、合并 `main`、打 `v1.0.3` tag、发 Release 前先说明内容并等确认，不擅自执行。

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

### 2.2 关于 v1.0.3 新增的系统库

录制只链接 Windows 自带系统库，不需要 vcpkg 新依赖：

| 库 | 用途 |
|---|---|
| `mfplat` / `mfreadwrite` / `mfuuid` | Media Foundation Sink Writer（H.264/MP4 编码） |
| `comctl32` | 悬浮控制条的不确定态进度条控件 |

MinGW-w64 交叉工具链下，硬件 MFT 的 GUID 通过 `__MINGW32__` / `__MINGW64__` 条件编译跳过，走 Sink Writer 默认软件 MFT；若编译期报 MF 头文件缺失，优先检查 MinGW-w64 是否为完整版（含 `mfapi.h` / `mfreadwrite.h` / `mfidl.h`），**不要为此引入 vcpkg 依赖**。

> **`vcpkg.json` 的 `version` 固定 `1.0.0`，不要随程序版本升到 `1.0.3`**：vcpkg 的 ABI 哈希包含清单版本，改它会让已缓存依赖全部失配并触发全量重编（历史踩坑见 [TEST.md](TEST.md) 第六节）。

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
bash scripts/package.sh          # 输出 dist/SnapLite_v1.0.3.exe 与 SnapLite_v1.0.3_portable.zip
bash scripts/test.sh             # WSL 互操作运行 SnapLite_tests.exe（doctest）+ 主程序 --selftest
```

TRAE 独立复核工程（只读复用 `src/`，另写用例）：

```bash
cmake -S test_trae -B ~/build/snaplite_trae && cmake --build ~/build/snaplite_trae
```

要点：

- 构建中间文件放 `~/build/quickocr`，不写项目目录；`dist/` 与 `*.exe` / `*.zip` 被 `.gitignore` 排除。
- `test.sh` 依赖 `~/build/quickocr/SnapLite_tests.exe` 与 `dist/SnapLite_v1.0.3.exe`，所以顺序是 **build → fetch-tessdata（首次）→ package → test**；若把 test 提前，会在跑完 doctest 后提示先执行 package 并退出。
- `v1.0.3` 新增用例在 `test/test_record.cpp`（R1–R15）与 `test_trae/test_trae_record.cpp`（T-REC-01..06）；两个测试目标都已登记 `src/record/*.cpp` 与 MF 系统库。
- 版本号唯一来源是 `CMakeLists.txt` 的 `project(SnapLite VERSION 1.0.3 ...)`，`version.h`、exe 版本资源、托盘 tip、产物名由它派生。三处一致核对：CMakeLists ↔ 界面 ↔ 文档 / 产物名。

---

## 五、验收与回填

1. 按 [TEST.md](TEST.md) 第七节 **「Windows 端人工验收清单」12 项**逐项执行，重点是：
   - 首帧方向（无上下颠倒 / 镜像）与 `MF_MT_DEFAULT_STRIDE`；
   - 遮罩、控制条、另存为对话框不入画；
   - 多显示器负坐标与 125% / 150% DPI；
   - 暂停 / 继续后时间戳连续、放弃删除文件；
   - Windows N/KN 缺 H.264 MFT 时有中文提示且不产坏文件；
   - 1080p 30 / 60 FPS 内存无持续增长。
2. 把 doctest 用例数 / 断言数、TRAE 复核结果、exe 体积与 SHA256、DLL 依赖、版本资源、`--selftest` 结果回填 [TEST.md](TEST.md) 第七节末的「发布前检查回填」表。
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
git tag v1.0.3
git push origin main --tags
```

- **验收不满意时以上命令全部不执行**：远端 `main` 保持 v1.0.2，Release 不变；需要清理时再单独确认删除远端分支。
- 打语义化 tag `v1.0.3`，建 GitHub Release；附件用 ASCII 文件名 `SnapLite_v1.0.3.exe` / `SnapLite_v1.0.3_portable.zip`，附 SHA256 与下载 / 用法说明。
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
| 提示缺少 H.264 编码器 | Windows N/KN 精简版或 MF 组件被裁剪，安装「媒体功能包」后重试；程序不会静默产出坏文件 |
| 录制热键不生效 | `RecordHotkey` 与截图热键冲突或被占用，改 `%AppData%\SnapLite\settings.json`；冲突时启动会有中文气泡提示 |
| 拉下来没有 `src/record/`、README 还是 v1.0.2 | 停在 `main` 了；`git checkout -b feature/record-v103 origin/feature/record-v103` 后重拉 |
