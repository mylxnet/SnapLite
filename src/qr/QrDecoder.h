#pragma once

#include <string>
#include <vector>

#include "capture/Geometry.h"
#include "capture/Image.h"

namespace snaplite::qr {

// 单个二维码：内容与在输入图中的外接矩形（物理像素）
struct QrItem {
    std::wstring text;
    capture::Rect box;
};

// 解码原图选区中的二维码。格式仅 QRCode，开启 TryHarder / TryRotate / TryInvert。
// 不含窗口 / D2D。
std::vector<QrItem> DecodeQr(const capture::Image& img);

// 纯函数：按 box.y 升序、同行（|Δy| < 最小高度/2）按 x 升序排序；
// text 相同只保留排序后的第一个。
std::vector<QrItem> SortAndDedupe(std::vector<QrItem> items);

} // namespace snaplite::qr
