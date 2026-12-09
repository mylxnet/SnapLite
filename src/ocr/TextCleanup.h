#pragma once

#include <string>

namespace snaplite::ocr {

// 整理 OCR 原始文字（PROJECT 5.6）。纯函数，不含窗口 / D2D。
// 规则按顺序：
//   1. \r\n、\r 统一为 \n；
//   2. 每行去掉行尾空白（半角空格、制表符、全角空格 U+3000）；
//   3. 两个 CJK 字符之间的空白删除（中英文之间、英文之间的空格保留）；
//   4. 连续 3 个及以上空行合并为 1 个空行（最多两个连续 \n）；
//   5. 去掉开头和结尾的空行。
std::wstring CleanupText(const std::wstring& raw);

} // namespace snaplite::ocr
