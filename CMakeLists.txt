cmake_minimum_required(VERSION 3.22)

# 唯一版本号来源；vcpkg.json 的 version 只用于依赖清单，改动会使全部 vcpkg 依赖 ABI 失效并触发全量重编，故固定不随程序版本升级
project(SnapLite VERSION 1.0.8 LANGUAGES C CXX RC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 按 PROJECT.md 第 10.1 节设置编译与链接选项。
# 原方案面向 MSVC；本项目在 WSL 用 MinGW-w64 交叉编译，
# 因此把 /MT、/O1 /GL、/LTCG /OPT:REF /OPT:ICF 等翻译成等价的 GCC 选项。
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
    add_compile_options(/O1 /GL /Gy /W4 /permissive- /utf-8)
    add_link_options(/LTCG /OPT:REF /OPT:ICF)
else()
    add_compile_options(-Os -fdata-sections -ffunction-sections -Wall -Wextra)
    add_link_options(-Wl,--gc-sections -Wl,--strip-all)
endif()

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# version.h 由 project(... VERSION) 生成，.rc / 关于窗口 / 文档共用这一处版本号
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/res/version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/version.h"
    @ONLY
)

# windres 的工作目录是构建目录，图标和 manifest 复制到那里以便 .rc 引用
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/res/app.ico"
    "${CMAKE_CURRENT_BINARY_DIR}/app.ico"
    COPYONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/res/app.manifest"
    "${CMAKE_CURRENT_BINARY_DIR}/app.manifest"
    COPYONLY
)

find_package(Threads REQUIRED)
find_package(Tesseract CONFIG REQUIRED)
find_package(ZXing CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(doctest CONFIG REQUIRED)

# 基础模块源码：主程序与单元测试共用，保证测试覆盖实际交付的代码
set(SNAPLITE_CORE_SOURCES
    src/settings/Settings.cpp
    src/settings/Validate.cpp
    src/settings/LanguageOptions.cpp
    src/settings/HotkeyEdit.cpp
    src/settings/Migration.cpp
    src/util/Logger.cpp
    src/util/Paths.cpp
    src/util/Strings.cpp
    src/app/HotkeyDef.cpp
    src/app/DialogPolicy.cpp
    src/capture/Geometry.cpp
    src/capture/Image.cpp
    src/capture/Selection.cpp
    src/ui/OverlayLayout.cpp
    src/ui/Toolbar.cpp
    src/ui/StyleBar.cpp
    src/ui/ResultPanel.cpp
    src/capture/Monitor.cpp
    src/capture/ScreenShot.cpp
    src/annotate/Style.cpp
    src/annotate/Annotation.cpp
    src/annotate/AnnotationStack.cpp
    src/annotate/Arrow.cpp
    src/annotate/Mosaic.cpp
    src/annotate/Renderer.cpp
    src/annotate/Exporter.cpp
    src/util/ImageCodec.cpp
    src/util/Clipboard.cpp
    src/util/SaveDialog.cpp
    src/ocr/TextCleanup.cpp
    src/ocr/Preprocess.cpp
    src/util/UrlPolicy.cpp
    src/ocr/TessdataManager.cpp
    src/ocr/TesseractEngine.cpp
    src/ocr/HttpApiEngine.cpp
    src/qr/QrDecoder.cpp
    src/ocr/RecognizeJob.cpp
    # v1.0.3 区域录制第 2 步：抓帧与状态机（纯逻辑在 record/RecordMath.h，无 Windows 头）
    src/record/FrameGrabber.cpp
    src/record/RecordController.cpp
    # v1.0.4 录制设置对话框与 WASAPI 音频采集（纯逻辑在 record/RecordOptions.h）
    src/record/AudioCapture.cpp
    # v1.0.7 录制入口与设置交互重构
    src/record/RecordOptions.cpp
    src/record/PointerHighlight.cpp
)
# 阶段 2a：截图会话（遮罩窗口依赖 D2D / DWrite）
# 设置 / 帮助 / 关于窗口使用 comctl32 公共控件（录制边框与左上角控制条为 GDI 自绘）
set(SNAPLITE_CAPTURE_SOURCES
    src/ui/D2D.cpp
    src/ui/ToolbarView.cpp
    src/ui/StyleBarView.cpp
    src/ui/ResultPanelView.cpp
    src/capture/OverlayWindow.cpp
    src/capture/CaptureSession.cpp
    src/record/RecordControlBar.cpp
    src/record/RecordSettingsPopover.cpp
)

add_executable(SnapLite WIN32
    src/main.cpp
    src/app/App.cpp
    src/app/TrayIcon.cpp
    src/app/HotkeyService.cpp
    src/app/InstanceGuard.cpp
    src/app/AutoStart.cpp
    src/settings/SettingsDialog.cpp
    src/dialogs/HelpDialog.cpp
    src/dialogs/AboutDialog.cpp
    src/selftest.cpp
    src/res/SnapLite.rc
    src/record/VideoEncoder.cpp
    ${SNAPLITE_CORE_SOURCES}
    ${SNAPLITE_CAPTURE_SOURCES}
)

set_target_properties(SnapLite PROPERTIES OUTPUT_NAME "SnapLite_v${PROJECT_VERSION}")

# -municode 让启动代码调用 wWinMain 而不是 WinMain；测试 exe 使用 main，不加此项
if(NOT MSVC)
    target_link_options(SnapLite PRIVATE -municode)
endif()

target_include_directories(SnapLite PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(SnapLite PRIVATE
    Tesseract::libtesseract
    ZXing::ZXing
    nlohmann_json::nlohmann_json
    d2d1
    dwrite
    windowscodecs
    winhttp
    comctl32
    shcore
    dwmapi
    shell32
    ole32
    uuid
    dbghelp
    psapi
    # v1.0.3 区域录制：Media Foundation 系统库（无需 vcpkg 依赖）
    mfplat
    mfreadwrite
    mfuuid
)

# 单元测试：同样静态链接，通过 WSL 互操作运行
add_executable(SnapLite_tests
    test/test_main.cpp
    test/test_settings.cpp
    test/test_hotkey.cpp
    test/test_autostart.cpp
    test/test_migration.cpp
    test/test_capture.cpp
    test/test_stage2b.cpp
    test/test_stage3a.cpp
    test/test_stage3b.cpp
    test/test_stage4a.cpp
    test/test_stage4b.cpp
    test/test_stage5.cpp
    test/test_stage7_probe.cpp
    test/test_record.cpp
    src/app/AutoStart.cpp
    src/record/VideoEncoder.cpp
    ${SNAPLITE_CORE_SOURCES}
    ${SNAPLITE_CAPTURE_SOURCES}
)

target_include_directories(SnapLite_tests PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(SnapLite_tests PRIVATE
    doctest::doctest
    Tesseract::libtesseract
    ZXing::ZXing
    nlohmann_json::nlohmann_json
    d2d1
    dwrite
    windowscodecs
    winhttp
    comctl32
    gdi32
    user32
    shell32
    ole32
    advapi32
    mfplat
    mfreadwrite
    mfuuid
)

# 资源脚本引用的图标 / manifest 变化时重新编译 .rc（windres 不会自动跟踪 .rc 里引用的文件）
set_source_files_properties(src/res/SnapLite.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/res/app.ico;${CMAKE_CURRENT_SOURCE_DIR}/src/res/app.manifest")
