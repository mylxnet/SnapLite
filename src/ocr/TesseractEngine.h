#pragma once

#include <memory>
#include <string>

#include "ocr/IOcrEngine.h"

namespace tesseract {
class TessBaseAPI;
}

namespace snaplite::ocr {

class ITessdataSource;

// Tesseract 引擎：首次识别前确保语言包就绪，按语言串缓存已初始化的对象。
// 只能在后台线程使用；同一时间只有一个识别任务（由上层 RecognizeJob 保证）。
class TesseractEngine : public IOcrEngine {
public:
    TesseractEngine(std::wstring language, ITessdataSource& source);
    ~TesseractEngine() override;

    TesseractEngine(const TesseractEngine&) = delete;
    TesseractEngine& operator=(const TesseractEngine&) = delete;

    OcrResult Recognize(const capture::Image& img, std::stop_token st,
                        const ProgressFn& progress) override;

private:
    bool EnsureInitialized(std::stop_token st, const ProgressFn& progress, std::wstring* error);
    void ResetApi();
    void DeleteTraineddata(const std::wstring& dir);

    std::wstring language_;
    ITessdataSource& source_;
    std::unique_ptr<tesseract::TessBaseAPI> api_;
    std::wstring initializedLanguage_;
};

} // namespace snaplite::ocr
