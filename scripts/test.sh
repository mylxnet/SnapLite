#!/usr/bin/env bash
# 测试脚本：通过 WSL 互操作运行 Windows 测试 exe，再运行主程序 --selftest
set -eo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${HOME}/build/quickocr"
LOG_DIR="${BUILD_DIR}/logs"
DIST="${ROOT}/dist"
TEST_EXE="${BUILD_DIR}/SnapLite_tests.exe"
EXE="${DIST}/SnapLite_v1.0.0.exe"
RESULT="${DIST}/selftest_result.txt"
mkdir -p "$LOG_DIR"

if [ ! -f "$TEST_EXE" ]; then
    echo "未找到 ${TEST_EXE}，请先执行 bash scripts/build.sh"
    exit 1
fi

echo "=== [1/2] 运行 doctest 单元测试（WSL 互操作） ==="
"$TEST_EXE" 2>&1 | tee "${LOG_DIR}/doctest.log"
echo "=== doctest 汇总 ==="
grep -E '\[doctest\]|test cases:|assertions:' "${LOG_DIR}/doctest.log" || true

if [ ! -f "$EXE" ]; then
    echo "未找到 ${EXE}，请先执行 bash scripts/build.sh 与 bash scripts/package.sh"
    exit 1
fi

rm -f "$RESULT"
echo "=== [2/2] 运行 --selftest ==="
"$EXE" --selftest

if [ ! -f "$RESULT" ]; then
    echo "未生成 ${RESULT}"
    exit 1
fi

echo "=== selftest_result.txt ==="
cat "$RESULT"

echo "=== 检查 ==="
grep -q '^OCR: .*SnapLite' "$RESULT" || { echo "OCR 结果不含 SnapLite"; exit 1; }
grep -q '^QR: https://github.com/mylxnet/SnapLite$' "$RESULT" || { echo "二维码内容不一致"; exit 1; }
echo "验证通过：OCR 含 SnapLite，二维码内容完全一致"
