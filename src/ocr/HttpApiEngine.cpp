#include "ocr/HttpApiEngine.h"

#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ocr/TextCleanup.h"
#include "util/ImageCodec.h"
#include "util/Strings.h"
#include "util/UrlPolicy.h"

namespace snaplite::ocr {
namespace {

std::wstring Win32ErrorText(DWORD code)
{
    wchar_t* buffer = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = n > 0 ? std::wstring(buffer, n) : L"错误码 " + std::to_wstring(code);
    if (buffer)
        LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' '))
        text.pop_back();
    return text.empty() ? L"错误码 " + std::to_wstring(code) : text;
}

// 解析 http/https URL；失败返回 false
bool ParseUrl(const std::wstring& url, std::wstring* host, INTERNET_PORT* port, std::wstring* path,
              bool* secure)
{
    std::wstring lower = url;
    for (wchar_t& c : lower)
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');

    size_t schemeEnd = 0;
    if (lower.rfind(L"https://", 0) == 0)
    {
        *secure = true;
        *port = INTERNET_DEFAULT_HTTPS_PORT;
        schemeEnd = 8;
    }
    else if (lower.rfind(L"http://", 0) == 0)
    {
        *secure = false;
        *port = INTERNET_DEFAULT_HTTP_PORT;
        schemeEnd = 7;
    }
    else
    {
        return false;
    }

    const size_t pathStart = url.find(L'/', schemeEnd);
    const std::wstring authority =
        url.substr(schemeEnd, pathStart == std::wstring::npos ? std::wstring::npos : pathStart - schemeEnd);

    const size_t colon = authority.find(L':');
    if (colon != std::wstring::npos)
    {
        *host = authority.substr(0, colon);
        *port = static_cast<INTERNET_PORT>(_wtoi(authority.c_str() + colon + 1));
    }
    else
    {
        *host = authority;
    }

    *path = (pathStart == std::wstring::npos) ? L"/" : url.substr(pathStart);
    return !host->empty();
}

std::string MakeBoundary()
{
    static std::atomic<unsigned long long> counter{0};
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "----SnapLiteBoundary%llx%llx",
                  static_cast<unsigned long long>(GetTickCount()),
                  counter.fetch_add(1, std::memory_order_relaxed));
    return buffer;
}

void Append(std::vector<uint8_t>& out, const std::string& text)
{
    out.insert(out.end(), text.begin(), text.end());
}

} // namespace

MultipartBody BuildMultipart(const std::vector<uint8_t>& png, const std::string& boundary)
{
    MultipartBody result;
    result.boundary = boundary;
    result.contentType = "multipart/form-data; boundary=" + boundary;

    // 各部分以 CRLF 分隔；数据前后各一个 CRLF，结尾为 --boundary--
    Append(result.body, "--" + boundary + "\r\n");
    Append(result.body, "Content-Disposition: form-data; name=\"image\"; filename=\"capture.png\"\r\n");
    Append(result.body, "Content-Type: image/png\r\n");
    Append(result.body, "\r\n");
    result.body.insert(result.body.end(), png.begin(), png.end());
    Append(result.body, "\r\n");
    Append(result.body, "--" + boundary + "--\r\n");
    return result;
}

OcrResult ParseHttpResponse(int status, const std::string& body)
{
    if (status < 200 || status >= 300)
    {
        // 只保留前 200 个字符，避免把整页 HTML 塞进面板
        std::wstring text = strings::ToWide(body);
        if (text.size() > 200)
            text = text.substr(0, 200);
        return OcrResult{false, {}, L"接口返回 " + std::to_wstring(status) + L"：" + text};
    }

    const nlohmann::json json = nlohmann::json::parse(body, nullptr, false);
    if (!json.is_discarded() && json.is_object() && json.contains("text") && json["text"].is_string())
    {
        OcrResult result;
        result.ok = true;
        result.text = CleanupText(strings::ToWide(json["text"].get<std::string>()));
        return result;
    }

    // 不是约定的 JSON：把 body 原文当文字返回（README v1 兼容）
    OcrResult result;
    result.ok = true;
    result.text = strings::ToWide(body);
    return result;
}

HttpApiEngine::HttpApiEngine(settings::Settings settings) : settings_(std::move(settings))
{
}

OcrResult HttpApiEngine::Recognize(const capture::Image& img, std::stop_token st,
                                   const ProgressFn& /*progress*/)
{
    if (st.stop_requested())
        return OcrResult{false, {}, L"已取消"};

    if (!util::IsOpenableUrl(settings_.apiUrl))
        return OcrResult{false, {}, L"未设置自定义 API 地址，请到设置中填写"};

    if (img.Empty())
        return OcrResult{false, {}, L"图片为空"};

    std::vector<uint8_t> png;
    std::wstring encodeError;
    if (!util::EncodeImage(img, util::ImageFormat::Png, png, &encodeError))
        return OcrResult{false, {}, L"图片编码失败：" + encodeError};

    const std::string boundary = MakeBoundary();
    const MultipartBody multipart = BuildMultipart(png, boundary);

    std::wstring host;
    INTERNET_PORT port = 0;
    std::wstring requestPath;
    bool secure = false;
    if (!ParseUrl(settings_.apiUrl, &host, &port, &requestPath, &secure))
        return OcrResult{false, {}, L"未设置自定义 API 地址，请到设置中填写"};

    // 请求头：Content-Type + 可选鉴权
    std::wstring headers = L"Content-Type: " + strings::ToWide(multipart.contentType) + L"\r\n";
    if (!settings_.apiHeaderName.empty() && !settings_.apiHeaderValue.empty())
        headers += settings_.apiHeaderName + L": " + settings_.apiHeaderValue + L"\r\n";

    HINTERNET session = WinHttpOpen(L"SnapLite/1.0 (Windows; OCR http api)",
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        return OcrResult{false, {}, L"请求失败：" + Win32ErrorText(GetLastError())};

    // 连接、发送、接收各 30 秒（单位毫秒）
    WinHttpSetTimeouts(session, 30000, 30000, 30000, 30000);

    HINTERNET connect = WinHttpConnect(session, host.c_str(), port, 0);
    if (!connect)
    {
        const DWORD code = GetLastError();
        WinHttpCloseHandle(session);
        return OcrResult{false, {}, L"请求失败：" + Win32ErrorText(code)};
    }

    HINTERNET request = WinHttpOpenRequest(connect, L"POST", requestPath.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           secure ? WINHTTP_FLAG_SECURE : 0);
    if (!request)
    {
        const DWORD code = GetLastError();
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return OcrResult{false, {}, L"请求失败：" + Win32ErrorText(code)};
    }

    auto finish = [&](const OcrResult& result) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return result;
    };

    if (st.stop_requested())
        return finish(OcrResult{false, {}, L"已取消"});

    // 发送：请求体为 multipart bytes，dwTotalLength 与 dwBytesToWrite 均为 body 大小
    if (!WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(-1L),
                            const_cast<LPVOID>(static_cast<const void*>(multipart.body.data())),
                            static_cast<DWORD>(multipart.body.size()),
                            static_cast<DWORD>(multipart.body.size()), 0))
    {
        const DWORD code = GetLastError();
        if (code == ERROR_WINHTTP_TIMEOUT)
            return finish(OcrResult{false, {}, L"请求超时（30 秒）"});
        return finish(OcrResult{false, {}, L"请求失败：" + Win32ErrorText(code)});
    }

    if (!WinHttpReceiveResponse(request, nullptr))
    {
        const DWORD code = GetLastError();
        if (code == ERROR_WINHTTP_TIMEOUT)
            return finish(OcrResult{false, {}, L"请求超时（30 秒）"});
        return finish(OcrResult{false, {}, L"请求失败：" + Win32ErrorText(code)});
    }

    if (st.stop_requested())
        return finish(OcrResult{false, {}, L"已取消"});

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                             WINHTTP_NO_HEADER_INDEX))
    {
        return finish(OcrResult{false, {}, L"请求失败：" + Win32ErrorText(GetLastError())});
    }

    // 响应体上限 16 MB、总时长上限 120 秒，防止异常/恶意服务端无限流式返回耗尽内存
    constexpr size_t kMaxResponseBytes = 16 * 1024 * 1024;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    std::string body;
    std::vector<char> buffer(64 * 1024);
    for (;;)
    {
        if (st.stop_requested())
            return finish(OcrResult{false, {}, L"已取消"});
        if (std::chrono::steady_clock::now() > deadline)
            return finish(OcrResult{false, {}, L"请求超时（总时长超过 120 秒）"});

        DWORD read = 0;
        if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &read))
        {
            const DWORD code = GetLastError();
            if (code == ERROR_WINHTTP_TIMEOUT)
                return finish(OcrResult{false, {}, L"请求超时（30 秒）"});
            return finish(OcrResult{false, {}, L"请求失败：" + Win32ErrorText(code)});
        }
        if (read == 0)
            break;
        if (body.size() + static_cast<size_t>(read) > kMaxResponseBytes)
            return finish(OcrResult{false, {}, L"接口响应过大（超过 16 MB 上限）"});
        body.append(buffer.data(), read);
    }

    return finish(ParseHttpResponse(static_cast<int>(status), body));
}

} // namespace snaplite::ocr
