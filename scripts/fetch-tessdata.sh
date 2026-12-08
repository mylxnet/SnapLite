#!/usr/bin/env bash
# 下载 tessdata_fast 语言包（eng、chi_sim）到 WSL 构建目录
# 来源顺序：国内镜像 → GitHub，下载后校验大于 1 MB
set -eo pipefail

DEST="${HOME}/build/quickocr/tessdata"
mkdir -p "$DEST"

MIRRORS=(
    "https://gitee.com/mirrors/tessdata_fast/raw/main"
    "https://github.com/tesseract-ocr/tessdata_fast/raw/main"
)

for lang in eng chi_sim; do
    target="${DEST}/${lang}.traineddata"

    if [ -s "$target" ] && [ "$(stat -c%s "$target")" -gt 1048576 ]; then
        echo "${lang}.traineddata 已存在且大小正常，跳过"
        continue
    fi

    ok=0
    for base in "${MIRRORS[@]}"; do
        url="${base}/${lang}.traineddata"
        echo "尝试下载：${url}"
        if wget -q -O "${target}.tmp" "$url" \
           && [ -s "${target}.tmp" ] \
           && [ "$(stat -c%s "${target}.tmp")" -gt 1048576 ]; then
            mv "${target}.tmp" "$target"
            echo "成功：${target} ($(stat -c%s "$target") 字节)"
            ok=1
            break
        fi
        rm -f "${target}.tmp"
    done

    if [ "$ok" -ne 1 ]; then
        echo "下载失败：${lang}.traineddata"
        exit 1
    fi
done
