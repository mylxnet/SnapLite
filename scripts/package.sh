#!/usr/bin/env bash
# 打包脚本：把 exe 和语言包复制到 dist/，并生成便携版 zip
set -eo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${HOME}/build/quickocr"
DIST="${ROOT}/dist"
EXE_NAME="SnapLite_v1.0.0.exe"
ZIP_NAME="SnapLite_v1.0.0_portable.zip"

mkdir -p "$DIST"
cp "${BUILD_DIR}/${EXE_NAME}" "${DIST}/${EXE_NAME}"

# 语言包从构建目录复制到 dist，便携运行时从 exe 同级 tessdata\ 读取
if [ -d "${BUILD_DIR}/tessdata" ]; then
    rm -rf "${DIST}/tessdata"
    cp -r "${BUILD_DIR}/tessdata" "${DIST}/tessdata"
    echo "已复制语言包：${DIST}/tessdata"
else
    echo "警告：${BUILD_DIR}/tessdata 不存在，请先运行 scripts/fetch-tessdata.sh"
fi

# 便携版：exe + tessdata，放到同一个 zip
rm -f "${DIST}/${ZIP_NAME}"
(
    cd "$DIST"
    zip -q -r "$ZIP_NAME" "$EXE_NAME" tessdata
)

echo "=== 产物信息 ==="
for f in "$EXE_NAME" "$ZIP_NAME"; do
    echo "文件: ${DIST}/${f}"
    echo "大小: $(stat -c%s "${DIST}/${f}") 字节"
    echo "修改时间: $(stat -c%y "${DIST}/${f}")"
    echo -n "SHA256: "
    sha256sum "${DIST}/${f}" | awk '{print $1}'
done
