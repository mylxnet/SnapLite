// 阶段 4a 单元测试：纯逻辑模块（TextCleanup / Preprocess / UrlPolicy / Tessdata / Http / Qr）

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include <windows.h>

#include "ocr/TextCleanup.h"
#include "ocr/Preprocess.h"
#include "util/UrlPolicy.h"
#include "ocr/TessdataManager.h"
#include "util/Paths.h"
#include "ocr/IOcrEngine.h"
#include "ocr/TesseractEngine.h"
#include "ocr/HttpApiEngine.h"
#include "qr/QrDecoder.h"
#include "ocr/RecognizeJob.h"

#include <ZXing/BarcodeFormat.h>
#include <ZXing/BitMatrix.h>
#include <ZXing/MultiFormatWriter.h>

using namespace snaplite;

TEST_CASE("T-CLN 换行与行尾空白")
{
    CHECK(ocr::CleanupText(L"a\r\nb\rc") == L"a\nb\nc");
    CHECK(ocr::CleanupText(L"a   \nb\t\nc\u3000") == L"a\nb\nc");
}

TEST_CASE("T-CLN CJK 之间删空白")
{
    // 中英文之间、英文之间的空格保留
    CHECK(ocr::CleanupText(L"SnapLite 截图 工具") == L"SnapLite 截图工具");
    CHECK(ocr::CleanupText(L"hello world") == L"hello world");
    CHECK(ocr::CleanupText(L"中\u3000文") == L"中文");
    CHECK(ocr::CleanupText(L"中 文 测 试") == L"中文测试");
}

TEST_CASE("T-CLN CJK 范围边界")
{
    // U+4DFF 不在 CJK 范围，空格保留；U+4E00 在范围内，空格删除
    CHECK(ocr::CleanupText(L"\u4DFF 文") == L"\u4DFF 文");
    CHECK(ocr::CleanupText(L"\u4E00 文") == L"\u4E00文");
}

TEST_CASE("T-CLN 空行合并与首尾裁剪")
{
    CHECK(ocr::CleanupText(L"a\n\n\n\nb") == L"a\n\nb");
    CHECK(ocr::CleanupText(L"\n\n\na\n\nb\n\n\n") == L"a\n\nb");
    CHECK(ocr::CleanupText(L"a\n\nb") == L"a\n\nb");
}

TEST_CASE("T-CLN 空串与全空白")
{
    CHECK(ocr::CleanupText(L"") == L"");
    CHECK(ocr::CleanupText(L"   \t\u3000\n  ") == L"");
}

namespace {
// 生成纯色 BGRA 图
capture::Image MakeSolid(int w, int h, uint32_t argb)
{
    capture::Image img = capture::Image::Create(w, h);
    const uint8_t b = static_cast<uint8_t>(argb & 0xFF);
    const uint8_t g = static_cast<uint8_t>((argb >> 8) & 0xFF);
    const uint8_t r = static_cast<uint8_t>((argb >> 16) & 0xFF);
    const uint8_t a = static_cast<uint8_t>((argb >> 24) & 0xFF);
    for (size_t i = 0; i < img.pixels.size(); i += 4)
    {
        img.pixels[i] = b;
        img.pixels[i + 1] = g;
        img.pixels[i + 2] = r;
        img.pixels[i + 3] = a;
    }
    return img;
}
} // namespace

TEST_CASE("T-PRE ToGray 系数与四舍五入")
{
    CHECK(ocr::ToGray(MakeSolid(1, 1, 0xFFFF0000u)).pixels[0] == 76);  // 299/1000*255 ≈ 76.2
    CHECK(ocr::ToGray(MakeSolid(1, 1, 0xFF00FF00u)).pixels[0] == 150); // 587/1000*255 ≈ 149.7
    CHECK(ocr::ToGray(MakeSolid(1, 1, 0xFF0000FFu)).pixels[0] == 29);  // 114/1000*255 ≈ 29.1
    CHECK(ocr::ToGray(MakeSolid(1, 1, 0xFFFFFFFFu)).pixels[0] == 255);
    CHECK(ocr::ToGray(MakeSolid(1, 1, 0xFF000000u)).pixels[0] == 0);
}

TEST_CASE("T-PRE 放大规则")
{
    const auto small = ocr::PrepareForOcr(MakeSolid(10, 39, 0xFF808080u));
    CHECK(small.width == 20);
    CHECK(small.height == 78);

    const auto normal = ocr::PrepareForOcr(MakeSolid(10, 40, 0xFF808080u));
    CHECK(normal.width == 10);
    CHECK(normal.height == 40);

    const auto one = ocr::PrepareForOcr(MakeSolid(1, 1, 0xFFFFFFFFu));
    CHECK(one.width == 2);
    CHECK(one.height == 2);
    CHECK(one.pixels[0] == 255);

    const auto empty = ocr::PrepareForOcr(capture::Image{});
    CHECK(empty.Empty());
}

TEST_CASE("T-URL 可打开网址判定")
{
    CHECK(util::IsOpenableUrl(L"HTTPS://a.com"));
    CHECK(util::IsOpenableUrl(L"  http://x  "));
    CHECK(util::IsOpenableUrl(L"http://a.com/path?q=1"));
    CHECK_FALSE(util::IsOpenableUrl(L"javascript:alert(1)"));
    CHECK_FALSE(util::IsOpenableUrl(L"file:///c:/"));
    CHECK_FALSE(util::IsOpenableUrl(L"ftp://a.com"));
    CHECK_FALSE(util::IsOpenableUrl(L"http://a b"));
    CHECK_FALSE(util::IsOpenableUrl(L"http://a\nb"));
    CHECK_FALSE(util::IsOpenableUrl(L""));
    CHECK_FALSE(util::IsOpenableUrl(L"   "));
}

TEST_CASE("T-URL 非法网址不调用 ShellExecute")
{
    std::wstring error;
    CHECK_FALSE(util::OpenUrl(L"javascript:alert(1)", &error));
    CHECK_FALSE(error.empty());
}

namespace {

// 假下载源：不联网，按预设写入指定字节数
struct FakeSource : ocr::ITessdataSource {
    std::vector<std::wstring> urls;
    int calls = 0;
    bool failFirst = false;
    bool failAll = false;
    size_t bytes = 1048577; // 默认大于 1 MB
    int lastPercent = -1;

    bool Download(const std::wstring& url, const std::wstring& path, std::stop_token st,
                  const ocr::ProgressFn& progress, std::wstring* error) override
    {
        ++calls;
        urls.push_back(url);
        if (st.stop_requested())
        {
            if (error)
                *error = L"已取消";
            return false;
        }
        if (failAll || (failFirst && calls == 1))
        {
            if (error)
                *error = L"模拟失败";
            return false;
        }

        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
        {
            if (error)
                *error = L"写入失败";
            return false;
        }
        const std::vector<char> data(bytes, 'x');
        DWORD written = 0;
        WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
        CloseHandle(h);

        if (progress)
        {
            lastPercent = 45;
            progress(ocr::Progress{45, L"正在下载语言包 zzq（45%）"});
        }
        return true;
    }
};

std::wstring TestDir()
{
    return paths::GetExeDir() + L"tessdata";
}

bool WriteSizedFile(const std::wstring& path, size_t bytes)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    const std::vector<char> data(bytes, 'x');
    DWORD written = 0;
    WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(h);
    return true;
}

} // namespace

TEST_CASE("T-TD SplitLanguages")
{
    const auto a = ocr::SplitLanguages(L"chi_sim+eng");
    REQUIRE(a.size() == 2);
    CHECK(a[0] == L"chi_sim");
    CHECK(a[1] == L"eng");

    const auto b = ocr::SplitLanguages(L"eng+eng");
    REQUIRE(b.size() == 1);
    CHECK(b[0] == L"eng");

    const auto c = ocr::SplitLanguages(L" eng + chi_sim ");
    REQUIRE(c.size() == 2);
    CHECK(c[0] == L"eng");
    CHECK(c[1] == L"chi_sim");

    CHECK(ocr::SplitLanguages(L"ENG").empty());   // 大写不合规
    CHECK(ocr::SplitLanguages(L"chi-sim").empty()); // 连字符不合规
    CHECK(ocr::SplitLanguages(L"").empty());
}

TEST_CASE("T-TD IsValidTraineddata 1 MB 边界")
{
    const std::wstring dir = TestDir();
    CHECK(paths::FileExists(dir));
    const std::wstring exact = dir + L"\\zzq_boundary.traineddata";
    const std::wstring over = dir + L"\\zzq_over.traineddata";

    CHECK(WriteSizedFile(exact, 1048576));
    CHECK_FALSE(ocr::IsValidTraineddata(exact)); // 必须大于 1 MB
    CHECK(WriteSizedFile(over, 1048577));
    CHECK(ocr::IsValidTraineddata(over));
    CHECK_FALSE(ocr::IsValidTraineddata(dir + L"\\zzq_missing.traineddata"));

    DeleteFileW(exact.c_str());
    DeleteFileW(over.c_str());
}

TEST_CASE("T-TD EnsureTessdata 假源下载")
{
    const std::wstring target = TestDir() + L"\\zzq.traineddata";
    const std::wstring part = target + L".part";
    DeleteFileW(target.c_str());
    DeleteFileW(part.c_str());

    SUBCASE("第一个 URL 失败后尝试第二个")
    {
        FakeSource src;
        src.failFirst = true;
        std::wstring dir, error;
        const bool okDown = ocr::EnsureTessdata(L"zzq", src, std::stop_token{}, nullptr, &dir, &error);
        CHECK(okDown);
        CHECK(src.calls == 2);
        REQUIRE(src.urls.size() == 2);
        CHECK(src.urls[0].find(L"ghfast.top") != std::wstring::npos);
        CHECK(src.urls[1].find(L"github.com/tesseract-ocr") != std::wstring::npos);
        CHECK(ocr::IsValidTraineddata(target));
        CHECK_FALSE(paths::FileExists(part));
        DeleteFileW(target.c_str());
    }

    SUBCASE("已有有效文件时不下载")
    {
        FakeSource src;
        std::wstring dir, error;
        CHECK(ocr::EnsureTessdata(L"eng", src, std::stop_token{}, nullptr, &dir, &error));
        CHECK(src.calls == 0);
    }

    SUBCASE("下载结果小于 1 MB 视为失败且删除 .part")
    {
        FakeSource src;
        src.bytes = 1024;
        std::wstring dir, error;
        CHECK_FALSE(ocr::EnsureTessdata(L"zzq", src, std::stop_token{}, nullptr, &dir, &error));
        CHECK(error.find(L"也可以手动把 zzq.traineddata 放到") != std::wstring::npos);
        CHECK_FALSE(paths::FileExists(part));
        CHECK_FALSE(paths::FileExists(target));
    }

    SUBCASE("已请求停止时返回失败")
    {
        FakeSource src;
        std::stop_source ss;
        ss.request_stop();
        std::wstring dir, error;
        CHECK_FALSE(ocr::EnsureTessdata(L"zzq", src, ss.get_token(), nullptr, &dir, &error));
        CHECK(error == L"已取消");
        CHECK(src.calls == 0);
        CHECK_FALSE(paths::FileExists(part));
    }
}

TEST_CASE("T-TD 进度消息与百分比透传")
{
    FakeSource src;
    src.bytes = 1048577;
    std::wstring dir, error;
    int seen = -1;
    std::wstring message;
    CHECK(ocr::EnsureTessdata(L"zzq", src, std::stop_token{},
                              [&](const ocr::Progress& p) {
                                  seen = p.percent;
                                  message = p.message;
                              },
                              &dir, &error));
    CHECK(seen == 45);
    CHECK(message == L"正在下载语言包 zzq（45%）");
    DeleteFileW((TestDir() + L"\\zzq.traineddata").c_str());
}

namespace {
// 用 GDI 把文字画到 32 位 DIB，再转成 capture::Image（BGRA，自上而下）
capture::Image MakeTextImage(const wchar_t* text, int w, int h, int fontHeight)
{
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; // 负值表示自上而下
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);

    RECT rc{0, 0, w, h};
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(dc, &rc, white);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    HFONT font = CreateFontW(-fontHeight, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    TextOutW(dc, 20, (h - fontHeight) / 2, text, static_cast<int>(wcslen(text)));
    GdiFlush();

    capture::Image img = capture::Image::Create(w, h);
    if (bits)
        memcpy(img.pixels.data(), bits, static_cast<size_t>(w) * h * 4);
    for (size_t i = 3; i < img.pixels.size(); i += 4)
        img.pixels[i] = 255;

    SelectObject(dc, oldFont);
    DeleteObject(font);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteObject(white);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return img;
}
} // namespace

TEST_CASE("T-TES 真实语言包识别英文")
{
    const capture::Image img = MakeTextImage(L"SnapLite 2026", 460, 110, 52);
    ocr::TesseractEngine engine(L"eng", ocr::WinHttpTessdataSource());
    const ocr::OcrResult r = engine.Recognize(img, std::stop_token{}, nullptr);
    INFO(r.error);
    CHECK(r.ok);
    CHECK(r.text.find(L"SnapLite") != std::wstring::npos);
}

TEST_CASE("T-TES 小字图放大后识别")
{
    const capture::Image img = MakeTextImage(L"SnapLite", 280, 30, 20);
    ocr::TesseractEngine engine(L"eng", ocr::WinHttpTessdataSource());
    const ocr::OcrResult r = engine.Recognize(img, std::stop_token{}, nullptr);
    INFO(r.error);
    CHECK(r.ok);
    CHECK(r.text.find(L"Snap") != std::wstring::npos);
}

TEST_CASE("T-TES 已请求停止返回已取消")
{
    const capture::Image img = MakeTextImage(L"SnapLite", 200, 60, 28);
    ocr::TesseractEngine engine(L"eng", ocr::WinHttpTessdataSource());
    std::stop_source ss;
    ss.request_stop();
    const ocr::OcrResult r = engine.Recognize(img, ss.get_token(), nullptr);
    CHECK_FALSE(r.ok);
    CHECK(r.error == L"已取消");
}

TEST_CASE("T-HTTP BuildMultipart")
{
    const std::vector<uint8_t> png{0x89, 'P', 'N', 'G', 0x00, 0xFF, 0x7F};
    const auto m = ocr::BuildMultipart(png, "BOUNDARY123");
    CHECK(m.boundary == "BOUNDARY123");
    CHECK(m.contentType == "multipart/form-data; boundary=BOUNDARY123");

    const std::string body(m.body.begin(), m.body.end());
    CHECK(body.rfind("--BOUNDARY123\r\n", 0) == 0);
    CHECK(body.find("Content-Disposition: form-data; name=\"image\"; filename=\"capture.png\"") !=
          std::string::npos);
    CHECK(body.find("Content-Type: image/png") != std::string::npos);
    REQUIRE(body.size() >= 17);
    CHECK(body.compare(body.size() - 17, 17, "--BOUNDARY123--\r\n") == 0);

    // 二进制数据原样保留（含 0x00 与 0xFF）
    const std::string binary(reinterpret_cast<const char*>(png.data()), png.size());
    CHECK(body.find(binary) != std::string::npos);
}

TEST_CASE("T-HTTP ParseHttpResponse")
{
    SUBCASE("2xx JSON 字符串")
    {
        const auto r = ocr::ParseHttpResponse(200, R"({"text":"a\r\nb"})");
        CHECK(r.ok);
        CHECK(r.text == L"a\nb");
    }
    SUBCASE("2xx JSON 非字符串字段返回原文")
    {
        const auto r = ocr::ParseHttpResponse(200, R"({"text":1})");
        CHECK(r.ok);
        CHECK(r.text == L"{\"text\":1}");
    }
    SUBCASE("2xx 非 JSON 返回原文")
    {
        const auto r = ocr::ParseHttpResponse(200, "hello");
        CHECK(r.ok);
        CHECK(r.text == L"hello");
    }
    SUBCASE("201 视为成功")
    {
        const auto r = ocr::ParseHttpResponse(201, R"({"text":"ok"})");
        CHECK(r.ok);
        CHECK(r.text == L"ok");
    }
    SUBCASE("非 2xx 带状态码并截断 200 字符")
    {
        const std::string longBody(500, 'a');
        const auto r = ocr::ParseHttpResponse(404, longBody);
        CHECK_FALSE(r.ok);
        const std::wstring prefix = L"接口返回 404：";
        CHECK(r.error.rfind(prefix, 0) == 0);
        CHECK(r.error.size() == prefix.size() + 200);
    }
    SUBCASE("500 失败")
    {
        const auto r = ocr::ParseHttpResponse(500, "err");
        CHECK_FALSE(r.ok);
        CHECK(r.error.find(L"接口返回 500") != std::wstring::npos);
    }
}

TEST_CASE("T-HTTP CreateEngine 选择引擎")
{
    settings::Settings s;
    s.engine = L"HttpApi";
    auto http = ocr::CreateEngine(s, nullptr);
    CHECK(dynamic_cast<ocr::HttpApiEngine*>(http.get()) != nullptr);

    s.engine = L"Tesseract";
    s.language = L"eng";
    auto tess = ocr::CreateEngine(s, &ocr::WinHttpTessdataSource());
    CHECK(dynamic_cast<ocr::TesseractEngine*>(tess.get()) != nullptr);
}

TEST_CASE("T-HTTP 未设置地址时给出提示")
{
    settings::Settings s;
    s.engine = L"HttpApi";
    ocr::HttpApiEngine engine(s);
    const capture::Image img = capture::Image::Create(2, 2);
    const auto r = engine.Recognize(img, std::stop_token{}, nullptr);
    CHECK_FALSE(r.ok);
    CHECK(r.error == L"未设置自定义 API 地址，请到设置中填写");
}

namespace {
void FillWhite(capture::Image& img)
{
    for (size_t i = 0; i < img.pixels.size(); i += 4)
    {
        img.pixels[i] = 0xFF;
        img.pixels[i + 1] = 0xFF;
        img.pixels[i + 2] = 0xFF;
        img.pixels[i + 3] = 0xFF;
    }
}

// 在画布 (ox, oy) 处画一个 size×size 的二维码
void DrawQr(capture::Image& canvas, const std::string& content, int ox, int oy, int size)
{
    ZXing::MultiFormatWriter writer(ZXing::BarcodeFormat::QRCode);
    writer.setMargin(2);
    const ZXing::BitMatrix matrix = writer.encode(content, size, size);
    for (int y = 0; y < matrix.height(); ++y)
    {
        for (int x = 0; x < matrix.width(); ++x)
        {
            const int px = ox + x;
            const int py = oy + y;
            if (px < 0 || py < 0 || px >= canvas.width || py >= canvas.height)
                continue;
            if (!matrix.get(x, y))
                continue;
            uint8_t* p = canvas.pixels.data() + static_cast<size_t>(py) * canvas.stride +
                         static_cast<size_t>(px) * 4;
            p[0] = p[1] = p[2] = 0x00;
            p[3] = 0xFF;
        }
    }
}
} // namespace

TEST_CASE("T-QR 单个二维码解码")
{
    capture::Image canvas = capture::Image::Create(260, 260);
    FillWhite(canvas);
    DrawQr(canvas, "https://example.com/a", 20, 20, 220);

    const auto items = qr::DecodeQr(canvas);
    REQUIRE(items.size() == 1);
    CHECK(items[0].text == L"https://example.com/a");
    CHECK(items[0].box.w > 0);
    CHECK(items[0].box.h > 0);
}

TEST_CASE("T-QR 上下两个二维码与排序")
{
    capture::Image canvas = capture::Image::Create(260, 500);
    FillWhite(canvas);
    DrawQr(canvas, "TOP", 20, 20, 220);
    DrawQr(canvas, "BOTTOM", 20, 260, 220);

    auto items = qr::SortAndDedupe(qr::DecodeQr(canvas));
    REQUIRE(items.size() == 2);
    CHECK(items[0].text == L"TOP");
    CHECK(items[1].text == L"BOTTOM");
    CHECK(items[0].box.y < items[1].box.y);
}

TEST_CASE("T-QR 左右两个二维码")
{
    capture::Image canvas = capture::Image::Create(500, 260);
    FillWhite(canvas);
    DrawQr(canvas, "RIGHT", 260, 20, 220);
    DrawQr(canvas, "LEFT", 20, 20, 220);

    auto items = qr::SortAndDedupe(qr::DecodeQr(canvas));
    REQUIRE(items.size() == 2);
    CHECK(items[0].text == L"LEFT");
    CHECK(items[1].text == L"RIGHT");
}

TEST_CASE("T-QR 纯色图返回空")
{
    capture::Image canvas = capture::Image::Create(120, 120);
    FillWhite(canvas);
    CHECK(qr::DecodeQr(canvas).empty());
    CHECK(qr::DecodeQr(capture::Image{}).empty());
}

TEST_CASE("T-QR SortAndDedupe 同行按 x、去重")
{
    std::vector<qr::QrItem> items{
        {L"B", capture::Rect{300, 102, 100, 100}},
        {L"A", capture::Rect{100, 100, 100, 100}},
        {L"A", capture::Rect{500, 104, 100, 100}}, // 与 A 重复
        {L"C", capture::Rect{100, 400, 100, 100}},
    };
    const auto out = qr::SortAndDedupe(items);
    REQUIRE(out.size() == 3);
    CHECK(out[0].text == L"A");
    CHECK(out[1].text == L"B");
    CHECK(out[2].text == L"C");
}

namespace {
constexpr UINT kMsgDone = WM_APP + 101;
constexpr UINT kMsgProgress = WM_APP + 102;

struct JobReceiver {
    bool done = false;
    ocr::JobResult* result = nullptr;
    int progressCount = 0;
};

LRESULT CALLBACK JobWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* receiver = reinterpret_cast<JobReceiver*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == kMsgDone)
    {
        if (receiver)
        {
            receiver->done = true;
            receiver->result = reinterpret_cast<ocr::JobResult*>(lParam);
        }
        return 0;
    }
    if (msg == kMsgProgress)
    {
        if (receiver)
            ++receiver->progressCount;
        delete reinterpret_cast<ocr::Progress*>(lParam); // 接收方负责释放
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND CreateJobWindow(JobReceiver* receiver)
{
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = JobWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"SnapLiteJobTestWindow";
        RegisterClassW(&wc);
        registered = true;
    }
    HWND hwnd = CreateWindowExW(0, L"SnapLiteJobTestWindow", L"", 0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(receiver));
    return hwnd;
}

bool PumpUntil(JobReceiver& receiver, DWORD timeoutMs)
{
    const DWORD start = GetTickCount();
    while (!receiver.done && GetTickCount() - start < timeoutMs)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(10);
    }
    return receiver.done;
}
} // namespace

TEST_CASE("T-JOB Qr 任务完成收到 JobResult")
{
    capture::Image canvas = capture::Image::Create(260, 260);
    FillWhite(canvas);
    DrawQr(canvas, "JOBQR", 20, 20, 220);

    JobReceiver receiver;
    HWND hwnd = CreateJobWindow(&receiver);
    REQUIRE(hwnd != nullptr);

    settings::Settings s;
    ocr::RecognizeJob job;
    job.Start(hwnd, kMsgDone, kMsgProgress, 42, ocr::JobKind::Qr, canvas, s, nullptr);

    CHECK(PumpUntil(receiver, 15000));
    REQUIRE(receiver.result != nullptr);
    CHECK(receiver.result->token == 42);
    CHECK(receiver.result->kind == ocr::JobKind::Qr);
    REQUIRE(receiver.result->qr.size() == 1);
    CHECK(receiver.result->qr[0].text == L"JOBQR");

    delete receiver.result;
    job.Cancel();
    DestroyWindow(hwnd);
}

TEST_CASE("T-JOB Cancel 后为已取消或不再投递")
{
    capture::Image canvas = capture::Image::Create(260, 260);
    FillWhite(canvas);
    DrawQr(canvas, "CANCELQR", 20, 20, 220);

    JobReceiver receiver;
    HWND hwnd = CreateJobWindow(&receiver);
    REQUIRE(hwnd != nullptr);

    settings::Settings s;
    ocr::RecognizeJob job;
    job.Start(hwnd, kMsgDone, kMsgProgress, 7, ocr::JobKind::Qr, canvas, s, nullptr);
    job.Cancel();

    PumpUntil(receiver, 3000);
    if (receiver.result)
    {
        CHECK(receiver.result->ocr.error == L"已取消");
        delete receiver.result;
    }
    DestroyWindow(hwnd);
}

TEST_CASE("T-JOB 窗口销毁后开始不崩溃")
{
    JobReceiver receiver;
    HWND hwnd = CreateJobWindow(&receiver);
    REQUIRE(hwnd != nullptr);
    DestroyWindow(hwnd); // 先销毁，PostMessage 会失败，由 job 自己 delete

    capture::Image canvas = capture::Image::Create(80, 80);
    FillWhite(canvas);
    settings::Settings s;
    ocr::RecognizeJob job;
    job.Start(hwnd, kMsgDone, kMsgProgress, 1, ocr::JobKind::Qr, canvas, s, nullptr);
    job.Cancel();
    CHECK_FALSE(receiver.done);
}
