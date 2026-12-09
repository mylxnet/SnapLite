#pragma once

#include <memory>
#include <stop_token>

#include "capture/Image.h"
#include "ocr/OcrTypes.h"
#include "settings/Settings.h"

namespace snaplite::ocr {

class ITessdataSource;

// 识别引擎接口。Recognize 在后台线程调用，不得操作窗口 / D2D。
class IOcrEngine {
public:
    virtual ~IOcrEngine() = default;
    // 输入为原图选区（capture::Crop(shot, sel)，不含标注）。
    // st 已请求停止时返回 ok=false, error=L"已取消"。
    virtual OcrResult Recognize(const capture::Image& img, std::stop_token st,
                                const ProgressFn& progress) = 0;
};

// engine == L"HttpApi" → HttpApiEngine；其他 → TesseractEngine。
// source 为 nullptr 时使用 WinHttpTessdataSource()。
std::unique_ptr<IOcrEngine> CreateEngine(const settings::Settings& s, ITessdataSource* source = nullptr);

} // namespace snaplite::ocr
