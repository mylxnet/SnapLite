#include "ocr/TessdataManager.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "util/Paths.h"

namespace snaplite::ocr {
namespace {

constexpr const wchar_t* kUrlTemplates[] = {
    L"https://ghfast.top/https://github.com/tesseract-ocr/tessdata_fast/raw/main/{lang}.traineddata",
    L"https://github.com/tesseract-ocr/tessdata_fast/raw/main/{lang}.traineddata",
};

constexpr uint64_t kMinTraineddataBytes = 1048576;        // 1 MB
constexpr uint64_t kMaxTraineddataBytes = 64 * 1048576ULL; // 64 MB 上限，防止异常下载写满磁盘
constexpr auto kDownloadTotalDeadline = std::chrono::minutes(10);

bool IsSpace(wchar_t c)
{
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == L'\u3000';
}

std::wstring Trim(const std::wstring& s)
{
    size_t begin = 0;
    while (begin < s.size() && IsSpace(s[begin]))
        ++begin;
    size_t end = s.size();
    while (end > begin && IsSpace(s[end - 1]))
        --end;
    return s.substr(begin, end - begin);
}

bool IsValidLangToken(const std::wstring& s)
{
    if (s.empty())
        return false;
    for (wchar_t c : s)
    {
        if (!((c >= L'a' && c <= L'z') || c == L'_'))
            return false;
    }
    return true;
}

std::wstring UrlForLang(const wchar_t* tpl, const std::wstring& lang)
{
    std::wstring url(tpl);
    const std::wstring placeholder = L"{lang}";
    const size_t pos = url.find(placeholder);
    if (pos != std::wstring::npos)
        url.replace(pos, placeholder.size(), lang);
    return url;
}

// 从 {lang}.traineddata.part 路径取出语言名，用于进度消息
std::wstring LanguageFromPath(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");
    std::wstring name = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
    const std::wstring suffix = L".traineddata.part";
    if (name.size() >= suffix.size() &&
        _wcsicmp(name.c_str() + (name.size() - suffix.size()), suffix.c_str()) == 0)
        name.erase(name.size() - suffix.size());
    return name;
}

std::wstring Win32ErrorText(DWORD code)
{
    wchar_t* buffer = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = n > 0 ? std::wstring(buffer, n) : L"错误码 " + std::to_wstring(code);
    if (buffer)
        LocalFree(buffer);
    text = Trim(text);
    return text.empty() ? L"错误码 " + std::to_wstring(code) : text;
}

// URL 只支持 http/https；解析出主机、端口与请求路径
bool ParseUrl(const std::wstring& url, std::wstring* host, INTERNET_PORT* port, std::wstring* path,
              bool* secure)
{
    const std::wstring lower = [&url] {
        std::wstring s = url;
        for (wchar_t& c : s)
            if (c >= L'A' && c <= L'Z')
                c = static_cast<wchar_t>(c - L'A' + L'a');
        return s;
    }();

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

// WinHTTP 下载实现（进度按 Content-Length）
class WinHttpSource : public ITessdataSource {
public:
    bool Download(const std::wstring& url, const std::wstring& path, std::stop_token st,
                  const ProgressFn& progress, std::wstring* error) override
    {
        const std::wstring lang = LanguageFromPath(path);
        auto report = [&](int percent) {
            if (!progress)
                return;
            Progress p;
            p.percent = percent;
            p.message = percent >= 0
                            ? L"正在下载语言包 " + lang + L"（" + std::to_wstring(percent) + L"%）"
                            : L"正在下载语言包 " + lang;
            progress(p);
        };

        std::wstring host;
        INTERNET_PORT port = 0;
        std::wstring requestPath;
        bool secure = false;
        if (!ParseUrl(url, &host, &port, &requestPath, &secure))
        {
            if (error)
                *error = L"下载地址无效";
            return false;
        }

        if (st.stop_requested())
        {
            if (error)
                *error = L"已取消";
            return false;
        }

        HINTERNET session = WinHttpOpen(L"SnapLite/1.0 (Windows; OCR tessdata downloader)",
                                        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session)
        {
            if (error)
                *error = L"初始化网络失败：" + Win32ErrorText(GetLastError());
            return false;
        }
        // 连接、发送、接收各 30 秒（单位毫秒）
        WinHttpSetTimeouts(session, 30000, 30000, 30000, 30000);

        HINTERNET connect = WinHttpConnect(session, host.c_str(), port, 0);
        if (!connect)
        {
            if (error)
                *error = L"连接服务器失败：" + Win32ErrorText(GetLastError());
            WinHttpCloseHandle(session);
            return false;
        }

        HINTERNET request = WinHttpOpenRequest(connect, L"GET", requestPath.c_str(), nullptr,
                                               WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               secure ? WINHTTP_FLAG_SECURE : 0);
        if (!request)
        {
            if (error)
                *error = L"创建请求失败：" + Win32ErrorText(GetLastError());
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            return false;
        }

        bool ok = false;
        HANDLE file = INVALID_HANDLE_VALUE;
        bool requestSent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                              WINHTTP_NO_REQUEST_DATA, 0, 0, 0) != FALSE;
        if (!requestSent)
        {
            if (error)
                *error = L"发送请求失败：" + Win32ErrorText(GetLastError());
        }
        else if (!WinHttpReceiveResponse(request, nullptr))
        {
            if (error)
                *error = L"接收响应失败：" + Win32ErrorText(GetLastError());
        }
        else
        {
            DWORD status = 0;
            DWORD statusSize = sizeof(status);
            if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                     WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                                     WINHTTP_NO_HEADER_INDEX))
            {
                if (error)
                    *error = L"读取状态码失败：" + Win32ErrorText(GetLastError());
            }
            else if (status != 200)
            {
                if (error)
                    *error = L"HTTP 状态码 " + std::to_wstring(status);
            }
            else
            {
                uint64_t total = 0;
                DWORD totalSize = sizeof(total);
                if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                                         WINHTTP_HEADER_NAME_BY_INDEX, &total, &totalSize,
                                         WINHTTP_NO_HEADER_INDEX))
                {
                    total = 0; // 无 Content-Length（分块传输），进度显示不确定
                }

                if (total > kMaxTraineddataBytes)
                {
                    if (error)
                        *error = L"语言包大小异常（超过 64 MB 上限）";
                }
                else
                {
                file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
                if (file == INVALID_HANDLE_VALUE)
                {
                    if (error)
                        *error = L"创建文件失败：" + Win32ErrorText(GetLastError());
                }
                else
                {
                    report(0);
                    uint64_t downloaded = 0;
                    int lastPercent = -1;
                    const auto deadline = std::chrono::steady_clock::now() + kDownloadTotalDeadline;
                    std::vector<uint8_t> buffer(64 * 1024); // 每次读取 64 KB
                    for (;;)
                    {
                        if (st.stop_requested())
                        {
                            if (error)
                                *error = L"已取消";
                            break;
                        }
                        if (std::chrono::steady_clock::now() > deadline)
                        {
                            if (error)
                                *error = L"下载超时（总时长超过 10 分钟）";
                            break;
                        }

                        DWORD read = 0;
                        if (!WinHttpReadData(request, buffer.data(),
                                             static_cast<DWORD>(buffer.size()), &read))
                        {
                            if (error)
                                *error = L"读取数据失败：" + Win32ErrorText(GetLastError());
                            break;
                        }
                        if (read == 0)
                        {
                            ok = true;
                            break;
                        }
                        if (downloaded + static_cast<uint64_t>(read) > kMaxTraineddataBytes)
                        {
                            if (error)
                                *error = L"语言包大小异常（超过 64 MB 上限）";
                            break;
                        }

                        DWORD written = 0;
                        if (!WriteFile(file, buffer.data(), read, &written, nullptr) || written != read)
                        {
                            if (error)
                                *error = L"写入文件失败：" + Win32ErrorText(GetLastError());
                            break;
                        }

                        downloaded += read;
                        const int percent =
                            total > 0 ? static_cast<int>(std::min<uint64_t>(100, downloaded * 100 / total)) : -1;
                        if (percent != lastPercent)
                        {
                            lastPercent = percent;
                            report(percent);
                        }
                    }

                    if (ok && total > 0 && downloaded < total)
                    {
                        ok = false;
                        if (error)
                            *error = L"下载不完整";
                    }
                    if (ok)
                        report(100);
                }
                }
            }
        }

        if (file != INVALID_HANDLE_VALUE)
        {
            CloseHandle(file);
            if (!ok)
                DeleteFileW(path.c_str());
        }
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return ok;
    }
};

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name)
{
    std::wstring out = dir;
    if (!out.empty() && out.back() != L'\\')
        out.push_back(L'\\');
    out += name;
    return out;
}

bool HasTraineddataFile(const std::wstring& dir)
{
    WIN32_FIND_DATAW data{};
    const std::wstring pattern = JoinPath(dir, L"*.traineddata");
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE)
        return false;
    bool found = false;
    do
    {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            found = true;
            break;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return found;
}

} // namespace

ITessdataSource& WinHttpTessdataSource()
{
    static WinHttpSource source;
    return source;
}

std::vector<std::wstring> SplitLanguages(const std::wstring& lang)
{
    std::vector<std::wstring> result;
    size_t start = 0;
    for (;;)
    {
        const size_t plus = lang.find(L'+', start);
        const std::wstring token = Trim(lang.substr(start, plus == std::wstring::npos ? std::wstring::npos
                                                                                      : plus - start));
        if (!IsValidLangToken(token))
            return {};
        if (std::find(result.begin(), result.end(), token) == result.end())
            result.push_back(token);
        if (plus == std::wstring::npos)
            break;
        start = plus + 1;
    }
    return result;
}

std::wstring FindTessdataDir()
{
    const std::wstring portable = paths::GetExeDir() + L"tessdata";
    if (HasTraineddataFile(portable))
        return portable;
    return paths::GetTessdataDir();
}

bool IsValidTraineddata(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data))
        return false;
    if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        return false;
    const uint64_t size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    return size > kMinTraineddataBytes && size <= kMaxTraineddataBytes;
}

bool EnsureTessdata(const std::wstring& lang, ITessdataSource& src, std::stop_token st,
                    const ProgressFn& progress, std::wstring* dir, std::wstring* error)
{
    if (error)
        error->clear();

    const std::vector<std::wstring> languages = SplitLanguages(lang);
    if (languages.empty())
    {
        if (error)
            *error = L"语言设置无效：" + lang;
        return false;
    }

    const std::wstring tessdataDir = FindTessdataDir();
    // 目录已存在时不再逐级创建：便携版的 tessdata 可能与 exe 一起放在
    // UNC 路径（\\server\share\...）下，逐级 CreateDirectoryW 会被拒绝。
    if (!paths::FileExists(tessdataDir) && !paths::EnsureDir(tessdataDir))
    {
        if (error)
            *error = L"无法创建语言包目录：" + tessdataDir;
        return false;
    }

    for (const std::wstring& name : languages)
    {
        const std::wstring target = JoinPath(tessdataDir, name + L".traineddata");
        if (IsValidTraineddata(target))
            continue;

        if (st.stop_requested())
        {
            if (error)
                *error = L"已取消";
            return false;
        }

        const std::wstring part = target + L".part";
        DeleteFileW(part.c_str()); // 清掉可能残留的半截文件

        bool downloaded = false;
        std::wstring reason;
        for (const wchar_t* tpl : kUrlTemplates)
        {
            if (st.stop_requested())
            {
                DeleteFileW(part.c_str());
                if (error)
                    *error = L"已取消";
                return false;
            }

            std::wstring downloadError;
            const std::wstring url = UrlForLang(tpl, name);
            if (!src.Download(url, part, st, progress, &downloadError))
            {
                if (!downloadError.empty())
                    reason = downloadError;
                DeleteFileW(part.c_str());
                if (st.stop_requested())
                {
                    if (error)
                        *error = L"已取消";
                    return false;
                }
                continue;
            }

            // 校验大小后再改名，避免把错误页面当成语言包
            if (!IsValidTraineddata(part))
            {
                reason = L"文件过小（可能不是语言包）";
                DeleteFileW(part.c_str());
                continue;
            }

            if (!MoveFileExW(part.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
            {
                reason = L"重命名失败：" + Win32ErrorText(GetLastError());
                DeleteFileW(part.c_str());
                continue;
            }

            downloaded = true;
            break;
        }

        if (!downloaded)
        {
            if (reason.empty())
                reason = L"未知原因";
            DeleteFileW(part.c_str());
            if (error)
                *error = L"语言包下载失败：" + reason + L"。也可以手动把 " + name +
                         L".traineddata 放到 " + tessdataDir;
            return false;
        }
    }

    if (dir)
        *dir = tessdataDir;
    if (error)
        error->clear();
    return true;
}

} // namespace snaplite::ocr
