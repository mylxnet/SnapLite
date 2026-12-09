#include "qr/QrDecoder.h"

#include <algorithm>
#include <cstdlib>
#include <unordered_set>

#include <ZXing/Barcode.h>
#include <ZXing/BarcodeFormat.h>
#include <ZXing/ImageView.h>
#include <ZXing/ReadBarcode.h>
#include <ZXing/ReaderOptions.h>

#include "util/Strings.h"

namespace snaplite::qr {

std::vector<QrItem> DecodeQr(const capture::Image& img)
{
    std::vector<QrItem> items;
    if (img.Empty())
        return items;

    ZXing::ReaderOptions options;
    options.setFormats(ZXing::BarcodeFormat::QRCode);
    options.setTryHarder(true);
    options.setTryRotate(true);
    options.setTryInvert(true);

    // 输入为 32 位 BGRA，stride = width * 4（字节）
    const ZXing::ImageView view(img.pixels.data(), img.width, img.height,
                                ZXing::ImageFormat::BGRA, img.stride);
    const ZXing::Barcodes results = ZXing::ReadBarcodes(view, options);

    for (const ZXing::Barcode& barcode : results)
    {
        const ZXing::Position& position = barcode.position();
        int minX = position[0].x, maxX = position[0].x;
        int minY = position[0].y, maxY = position[0].y;
        for (int i = 1; i < 4; ++i)
        {
            minX = std::min(minX, position[i].x);
            maxX = std::max(maxX, position[i].x);
            minY = std::min(minY, position[i].y);
            maxY = std::max(maxY, position[i].y);
        }

        QrItem item;
        item.text = strings::ToWide(barcode.text());
        item.box = capture::Rect{minX, minY, maxX - minX, maxY - minY};
        items.push_back(std::move(item));
    }
    return items;
}

std::vector<QrItem> SortAndDedupe(std::vector<QrItem> items)
{
    if (items.empty())
        return items;

    // 同行判定阈值取所有框中最小高度的一半（没有有效高度时用 1）
    int minHeight = 0;
    for (const QrItem& item : items)
    {
        if (item.box.h > 0 && (minHeight == 0 || item.box.h < minHeight))
            minHeight = item.box.h;
    }
    const int rowThreshold = minHeight > 0 ? minHeight / 2 : 1;

    std::stable_sort(items.begin(), items.end(), [](const QrItem& a, const QrItem& b) {
        if (a.box.y != b.box.y)
            return a.box.y < b.box.y;
        return a.box.x < b.box.x;
    });

    // 按行分组：与本行首个元素的 y 相差小于阈值视为同一行，行内按 x 升序
    std::vector<QrItem> ordered;
    ordered.reserve(items.size());
    size_t rowBegin = 0;
    while (rowBegin < items.size())
    {
        const int rowY = items[rowBegin].box.y;
        size_t rowEnd = rowBegin + 1;
        while (rowEnd < items.size() && std::abs(items[rowEnd].box.y - rowY) < rowThreshold)
            ++rowEnd;

        std::stable_sort(items.begin() + static_cast<long>(rowBegin),
                         items.begin() + static_cast<long>(rowEnd),
                         [](const QrItem& a, const QrItem& b) { return a.box.x < b.box.x; });
        for (size_t i = rowBegin; i < rowEnd; ++i)
            ordered.push_back(items[i]);
        rowBegin = rowEnd;
    }

    // text 相同只保留第一个
    std::vector<QrItem> result;
    std::unordered_set<std::wstring> seen;
    for (QrItem& item : ordered)
    {
        if (seen.insert(item.text).second)
            result.push_back(std::move(item));
    }
    return result;
}

} // namespace snaplite::qr
