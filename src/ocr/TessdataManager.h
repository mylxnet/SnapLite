#pragma once

#include <stop_token>
#include <string>
#include <vector>

#include "ocr/OcrTypes.h"

namespace snaplite::ocr {

// 语言包下载源。可注入假实现，测试不联网。
class ITessdataSource {
public:
    virtual ~ITessdataSource() = default;
    // 下载 url 到 path；progress 为 0..100；成功返回 true；失败返回 false 并写 error。
    virtual bool Download(const std::wstring& url, const std::wstring& path, std::stop_token st,
                          const ProgressFn& progress, std::wstring* error) = 0;
};

// 生产实现：WinHTTP 下载，进度按 Content-Length 计算。
ITessdataSource& WinHttpTessdataSource();

// L"chi_sim+eng" → {chi_sim, eng}；去首尾空白、去重、保序。
// 任一语言不匹配 [a-z_]+ 时返回空。
std::vector<std::wstring> SplitLanguages(const std::wstring& lang);

// exe 同级 tessdata\ 下有 traineddata 文件则用它（便携版），否则 paths::GetTessdataDir()。
std::wstring FindTessdataDir();

// 文件存在且大于 1,048,576 字节（1 MB）。
bool IsValidTraineddata(const std::wstring& path);

// 确保每个语言包存在且有效；缺失时依次尝试内置 URL 下载。
// 下载到 {dir}\{lang}.traineddata.part，校验 > 1 MB 后改名；失败删除 .part。
// 成功时 *dir 为语言包目录，*error 清空。
bool EnsureTessdata(const std::wstring& lang, ITessdataSource& src, std::stop_token st,
                    const ProgressFn& progress, std::wstring* dir, std::wstring* error);

} // namespace snaplite::ocr
