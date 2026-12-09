#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "capture/Image.h"

namespace snaplite::util {

enum class ImageFormat { Png, Jpeg };
// WIC 编码到内存；JPEG 质量 0.92、去 Alpha；失败返回 false 并写 error
bool EncodeImage(const capture::Image& img, ImageFormat fmt, std::vector<uint8_t>& out, std::wstring* error);
// 写文件：先写 <path>.tmp 再 MoveFileExW(REPLACE_EXISTING)；失败返回 false，error 为系统错误文字
bool SaveImageFile(const capture::Image& img, ImageFormat fmt, const std::wstring& path, std::wstring* error);
// 由扩展名判断格式：.png → Png；.jpg/.jpeg → Jpeg（大小写不敏感）；其他返回 false
bool FormatFromPath(const std::wstring& path, ImageFormat& fmt);

} // namespace snaplite::util
