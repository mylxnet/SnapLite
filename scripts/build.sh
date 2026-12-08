#!/usr/bin/env bash
# 构建脚本：配置 + 编译 Release（所有中间产物放 WSL 的 ~/build/quickocr）
set -eo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${HOME}/build/quickocr"
LOG_DIR="${BUILD_DIR}/logs"
mkdir -p "$BUILD_DIR" "$LOG_DIR"

# vcpkg 与依赖缓存都放在构建目录，项目目录内不产生 build/、vcpkg_installed/
export VCPKG_ROOT="${VCPKG_ROOT:-/opt/vcpkg}"
export VCPKG_INSTALLED_DIR="${BUILD_DIR}/vcpkg_installed"
export VCPKG_OVERLAY_PORTS="${BUILD_DIR}/overlays"

echo "=== [1/2] CMake 配置 ==="
cmake -S "$ROOT" --preset mingw-release 2>&1 | tee "${LOG_DIR}/cmake_configure.log"

echo "=== [2/2] 编译 Release ==="
cmake --build --preset mingw-release 2>&1 | tee "${LOG_DIR}/cmake_build.log"

echo "构建完成：${BUILD_DIR}/SnapLite_v1.0.0.exe"
