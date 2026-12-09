cmake_minimum_required(VERSION 3.22)

# 独立测试工程：不修改主工程的 CMakeLists.txt，单独配置和编译
project(SnapLite_trae_tests VERSION 1.0.0 LANGUAGES C CXX RC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 复用主工程的编译选项（Release 优化 + 静态链接）
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
    add_compile_options(/O1 /GL /Gy /W4 /permissive- /utf-8)
    add_link_options(/LTCG /OPT:REF /OPT:ICF)
else()
    add_compile_options(-Os -fdata-sections -ffunction-sections -Wall -Wextra)
    add_link_options(-Wl,--gc-sections -Wl,--strip-all -static -static-libgcc -static-libstdc++)
endif()

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# 生成 version.h（与主工程相同的 configure_file）
set(MAIN_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
configure_file(
    "${MAIN_SOURCE_DIR}/src/res/version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/version.h"
    @ONLY
)

find_package(Threads REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(doctest CONFIG REQUIRED)
find_package(Tesseract CONFIG REQUIRED)
find_package(ZXing CONFIG REQUIRED)

# 直接编译主工程的 src 代码（除 main.cpp、selftest.cpp、.rc）
set(CORE_SOURCES
    "${MAIN_SOURCE_DIR}/src/settings/Settings.cpp"
    "${MAIN_SOURCE_DIR}/src/settings/Migration.cpp"
    "${MAIN_SOURCE_DIR}/src/app/HotkeyDef.cpp"
    "${MAIN_SOURCE_DIR}/src/app/HotkeyService.cpp"
    "${MAIN_SOURCE_DIR}/src/app/AutoStart.cpp"
    "${MAIN_SOURCE_DIR}/src/app/InstanceGuard.cpp"
    "${MAIN_SOURCE_DIR}/src/app/TrayIcon.cpp"
    "${MAIN_SOURCE_DIR}/src/app/App.cpp"
)

# 自动发现 util/、capture/、ui/、annotate/、ocr/、qr/ 下的全部 .cpp
file(GLOB UTIL_SOURCES    CONFIGURE_DEPENDS "${MAIN_SOURCE_DIR}/src/util/*.cpp")
file(GLOB CAPTURE_SOURCES CONFIGURE_DEPENDS "${MAIN_SOURCE_DIR}/src/capture/*.cpp")
file(GLOB UI_SOURCES      CONFIGURE_DEPENDS "${MAIN_SOURCE_DIR}/src/ui/*.cpp")
file(GLOB ANNOTATE_SOURCES CONFIGURE_DEPENDS "${MAIN_SOURCE_DIR}/src/annotate/*.cpp")
file(GLOB OCR_SOURCES     CONFIGURE_DEPENDS "${MAIN_SOURCE_DIR}/src/ocr/*.cpp")
file(GLOB QR_SOURCES      CONFIGURE_DEPENDS "${MAIN_SOURCE_DIR}/src/qr/*.cpp")

# 工具链文件：直接 include mingw-w64.cmake 的内容（由 preset 引用时生效）
# 测试文件：自动发现 test_trae_*.cpp（阶段 0/1/2a 全部一起编译）
file(GLOB TEST_FILES CONFIGURE_DEPENDS "test_trae_*.cpp")

add_executable(SnapLite_trae_tests
    test_main.cpp
    ${TEST_FILES}
    ${CORE_SOURCES}
    ${UTIL_SOURCES}
    ${CAPTURE_SOURCES}
    ${UI_SOURCES}
    ${ANNOTATE_SOURCES}
    ${OCR_SOURCES}
    ${QR_SOURCES}
)

target_include_directories(SnapLite_trae_tests PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${MAIN_SOURCE_DIR}/src"
)

target_link_libraries(SnapLite_trae_tests PRIVATE
    doctest::doctest
    nlohmann_json::nlohmann_json
    Tesseract::libtesseract
    ZXing::ZXing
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
    gdi32
    user32
    advapi32
)
