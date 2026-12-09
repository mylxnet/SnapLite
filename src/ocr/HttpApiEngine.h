#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ocr/IOcrEngine.h"
#include "settings/Settings.h"

namespace snaplite::ocr {

// multipart/form-data 请求体。字段名 image，文件名 capture.png，Content-Type image/png。
struct MultipartBody {
    std::string boundary;
    std::vector<uint8_t> body;
    std::string contentType; // "multipart/form-data; boundary=<boundary>"
};

// 纯函数：按给定 boundary 构造请求体（CRLF 换行，结尾 --boundary--）。
MultipartBody BuildMultipart(const std::vector<uint8_t>& png, const std::string& boundary);

// 纯函数：解析接口响应。
//   2xx 且 body 是 JSON 对象且有字符串字段 "text" → ok, text = CleanupText(text)
//   2xx 但不是约定 JSON → ok, text = body 原文（UTF-8 → UTF-16）
//   非 2xx → !ok, error = L"接口返回 <status>：" + body 前 200 个字符
OcrResult ParseHttpResponse(int status, const std::string& body);

// 自定义 HTTP API 引擎（POST PNG，可选鉴权头）。
class HttpApiEngine : public IOcrEngine {
public:
    explicit HttpApiEngine(settings::Settings settings);

    OcrResult Recognize(const capture::Image& img, std::stop_token st,
                        const ProgressFn& progress) override;

private:
    settings::Settings settings_;
};

} // namespace snaplite::ocr
