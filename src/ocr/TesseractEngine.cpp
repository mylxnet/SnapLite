#include "ocr/TesseractEngine.h"

#include <windows.h>

#include <tesseract/baseapi.h>

#include <string>
#include <utility>
#include <vector>

#include "ocr/HttpApiEngine.h"
#include "ocr/Preprocess.h"
#include "ocr/TextCleanup.h"
#include "ocr/TessdataManager.h"
#include "util/Strings.h"

namespace snaplite::ocr {

TesseractEngine::TesseractEngine(std::wstring language, ITessdataSource& source)
    : language_(std::move(language)), source_(source)
{
}

TesseractEngine::~TesseractEngine() = default;

void TesseractEngine::ResetApi()
{
    // TessBaseAPI 析构时会调用 End()，这里直接释放即可
    api_.reset();
    initializedLanguage_.clear();
}

void TesseractEngine::DeleteTraineddata(const std::wstring& dir)
{
    for (const std::wstring& lang : SplitLanguages(language_))
    {
        std::wstring path = dir;
        if (!path.empty() && path.back() != L'\\')
            path.push_back(L'\\');
        path += lang + L".traineddata";
        DeleteFileW(path.c_str());
    }
}

bool TesseractEngine::EnsureInitialized(std::stop_token st, const ProgressFn& progress,
                                        std::wstring* error)
{
    if (api_ && initializedLanguage_ == language_)
        return true;

    ResetApi();

    std::wstring dir;
    std::wstring tessdataError;
    if (!EnsureTessdata(language_, source_, st, progress, &dir, &tessdataError))
    {
        *error = tessdataError;
        return false;
    }

    if (st.stop_requested())
    {
        *error = L"已取消";
        return false;
    }

    auto api = std::make_unique<tesseract::TessBaseAPI>();
    // datapath 为 tessdata 目录，保留末尾分隔符；语言串可为 chi_sim+eng
    const std::string utf8Dir = strings::ToUtf8(dir + L"\\");
    const std::string utf8Lang = strings::ToUtf8(language_);
    if (api->Init(utf8Dir.c_str(), utf8Lang.c_str(), tesseract::OEM_LSTM_ONLY) != 0)
    {
        // 初始化失败视为语言包损坏：删除后下次识别会重新下载
        DeleteTraineddata(dir);
        *error = L"语言包损坏，已删除，下次识别会重新下载";
        return false;
    }

    api_ = std::move(api);
    initializedLanguage_ = language_;
    return true;
}

OcrResult TesseractEngine::Recognize(const capture::Image& img, std::stop_token st,
                                     const ProgressFn& progress)
{
    if (img.Empty())
        return OcrResult{false, {}, L"图片为空"};

    if (st.stop_requested())
        return OcrResult{false, {}, L"已取消"};

    const GrayImage gray = PrepareForOcr(img);
    if (gray.Empty())
        return OcrResult{false, {}, L"图片为空"};

    std::wstring error;
    if (!EnsureInitialized(st, progress, &error))
        return OcrResult{false, {}, error};

    if (st.stop_requested())
        return OcrResult{false, {}, L"已取消"};

    // PSM_AUTO：自动判断版面；保留词间空格便于英文单词分开
    api_->SetPageSegMode(tesseract::PSM_AUTO);
    api_->SetVariable("preserve_interword_spaces", "1");
    // 8 位灰度，bytes_per_pixel = 1，bytes_per_line = 宽度（stride = width）
    api_->SetImage(gray.pixels.data(), gray.width, gray.height, 1, gray.width);

    char* utf8 = api_->GetUTF8Text();
    if (!utf8)
    {
        // 每个可能失败的系统调用都要可见：识别失败给出明确原因
        return OcrResult{false, {}, L"识别失败：未取得文字结果"};
    }
    const std::string raw(utf8);
    delete[] utf8;

    if (st.stop_requested())
        return OcrResult{false, {}, L"已取消"};

    OcrResult result;
    result.ok = true;
    result.text = CleanupText(strings::ToWide(raw));
    return result;
}

std::unique_ptr<IOcrEngine> CreateEngine(const settings::Settings& s, ITessdataSource* source)
{
    if (s.engine == L"HttpApi")
        return std::make_unique<HttpApiEngine>(s);

    ITessdataSource& src = source ? *source : WinHttpTessdataSource();
    return std::make_unique<TesseractEngine>(s.language, src);
}

} // namespace snaplite::ocr
