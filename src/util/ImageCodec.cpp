#include "util/ImageCodec.h"

#include <wincodec.h>

#include <cstdio>

#include "util/Logger.h"

namespace snaplite::util {
namespace {

// 不依赖 libuuid 里的符号：GUID / IID 的数值取自 wincodec.h 的 DEFINE_GUID
constexpr GUID kClsidWicImagingFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
constexpr IID kIidWicImagingFactory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
constexpr GUID kContainerPng = {0x1b7cfaf4, 0x713f, 0x473c, {0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf}};
constexpr GUID kContainerJpeg = {0x19e4a5aa, 0x5662, 0x4fc5, {0xa0, 0xc0, 0x17, 0x58, 0x02, 0x8e, 0x10, 0x57}};
constexpr GUID kPixelFormatBgra = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f}};

template <typename T>
void Release(T* ptr)
{
    if (ptr)
        ptr->Release();
}

// 保证本线程已初始化 COM（主程序已初始化；单元测试可能没有）。
// 返回 S_FALSE 说明原本就已初始化，配对的 CoUninitialize 由本类负责。
class ComScope
{
public:
    ComScope() { uninit_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)); }
    ~ComScope() {
        if (uninit_)
            CoUninitialize();
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    bool uninit_ = false;
};

// 把系统错误码转成系统错误文字，去掉末尾的换行
std::wstring SystemErrorText(DWORD code)
{
    wchar_t* text = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                      FORMAT_MESSAGE_IGNORE_INSERTS,
                                  nullptr, code, 0, reinterpret_cast<wchar_t*>(&text), 0, nullptr);
    std::wstring out;
    if (n > 0 && text)
        out = text;
    if (text)
        LocalFree(text);
    while (!out.empty() && (out.back() == L'\r' || out.back() == L'\n' || out.back() == L' '))
        out.pop_back();
    if (out.empty())
    {
        wchar_t buf[64]{};
        std::swprintf(buf, 64, L"错误码 %lu", static_cast<unsigned long>(code));
        out = buf;
    }
    return out;
}

void SetError(std::wstring* error, const std::wstring& text)
{
    if (error)
        *error = text;
}

} // namespace

bool EncodeImage(const capture::Image& img, ImageFormat fmt, std::vector<uint8_t>& out, std::wstring* error)
{
    out.clear();
    if (error)
        error->clear();
    if (img.Empty())
    {
        SetError(error, L"图像为空，无法编码");
        return false;
    }
    if (img.stride != img.width * 4 || img.pixels.size() < static_cast<size_t>(img.stride) * img.height)
    {
        SetError(error, L"图像数据与尺寸不一致，无法编码");
        return false;
    }

    ComScope com;
    const bool isJpeg = fmt == ImageFormat::Jpeg;

    IWICImagingFactory* factory = nullptr;
    IStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    IPropertyBag2* options = nullptr;
    bool ok = false;

    // 输出用可增长的内存流（HGLOBAL，随流自动释放）
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    if (SUCCEEDED(hr))
        hr = CoCreateInstance(kClsidWicImagingFactory, nullptr, CLSCTX_INPROC_SERVER, kIidWicImagingFactory,
                              reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(hr))
        hr = factory->CreateEncoder(isJpeg ? kContainerJpeg : kContainerPng, nullptr, &encoder);
    if (SUCCEEDED(hr))
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr))
        hr = encoder->CreateNewFrame(&frame, &options);
    // 编码参数必须在 frame->Initialize 之前写入
    if (SUCCEEDED(hr) && isJpeg)
    {
        // JPEG 质量 0.92
        PROPBAG2 option{};
        option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT value{};
        value.vt = VT_R4;
        value.fltVal = 0.92f;
        hr = options->Write(1, &option, &value);
    }
    if (SUCCEEDED(hr))
        hr = frame->Initialize(options);
    if (SUCCEEDED(hr))
        hr = frame->SetSize(static_cast<UINT>(img.width), static_cast<UINT>(img.height));
    // 统一提交 BGRA；编码器不支持该格式时 SetPixelFormat 会改写成它支持的格式，
    // 由 WIC 自动转换（JPEG 没有 Alpha 通道，转换时即去掉 Alpha）
    GUID pixelFormat = kPixelFormatBgra;
    if (SUCCEEDED(hr))
        hr = frame->SetPixelFormat(&pixelFormat);
    if (SUCCEEDED(hr))
    {
        hr = frame->WritePixels(static_cast<UINT>(img.height), static_cast<UINT>(img.stride),
                                static_cast<UINT>(img.pixels.size()), const_cast<BYTE*>(img.pixels.data()));
    }
    if (SUCCEEDED(hr))
        hr = frame->Commit();
    if (SUCCEEDED(hr))
        hr = encoder->Commit();

    // 取出编码结果
    if (SUCCEEDED(hr))
    {
        HGLOBAL handle = nullptr;
        hr = GetHGlobalFromStream(stream, &handle);
        if (SUCCEEDED(hr))
        {
            const SIZE_T size = GlobalSize(handle);
            const void* data = GlobalLock(handle);
            if (data && size > 0)
            {
                out.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
            }
            else
            {
                hr = E_FAIL;
            }
            if (data)
                GlobalUnlock(handle);
        }
    }

    if (FAILED(hr))
    {
        out.clear();
        wchar_t hex[16]{};
        std::swprintf(hex, 16, L"%08lX", static_cast<unsigned long>(hr));
        SetError(error, std::wstring(isJpeg ? L"编码 JPEG 失败" : L"编码 PNG 失败") + L"（错误码 0x" + hex + L"）");
        log::ErrorW(std::wstring(L"图片编码失败，HRESULT 0x") + hex);
    }
    else
        ok = true;

    Release(options);
    Release(frame);
    Release(encoder);
    Release(stream);
    Release(factory);
    return ok;
}

bool SaveImageFile(const capture::Image& img, ImageFormat fmt, const std::wstring& path, std::wstring* error)
{
    if (error)
        error->clear();
    if (path.empty())
    {
        SetError(error, L"保存路径为空");
        return false;
    }

    std::vector<uint8_t> data;
    if (!EncodeImage(img, fmt, data, error))
        return false;

    // 先写临时文件，成功后再替换目标，避免写坏已有文件
    const std::wstring tmp = path + L".tmp";
    HANDLE file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        SetError(error, SystemErrorText(GetLastError()));
        return false;
    }

    DWORD written = 0;
    const BOOL writeOk = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    const DWORD writeError = GetLastError();
    const BOOL closed = CloseHandle(file);
    const DWORD closeError = GetLastError();
    if (!writeOk || written != data.size())
    {
        SetError(error, SystemErrorText(writeError));
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!closed)
    {
        SetError(error, SystemErrorText(closeError));
        DeleteFileW(tmp.c_str());
        return false;
    }

    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        SetError(error, SystemErrorText(GetLastError()));
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

bool FormatFromPath(const std::wstring& path, ImageFormat& fmt)
{
    const size_t dot = path.find_last_of(L".\\/");
    if (dot == std::wstring::npos || path[dot] != L'.')
        return false;
    const std::wstring ext = path.substr(dot + 1);
    if (_wcsicmp(ext.c_str(), L"png") == 0)
    {
        fmt = ImageFormat::Png;
        return true;
    }
    if (_wcsicmp(ext.c_str(), L"jpg") == 0 || _wcsicmp(ext.c_str(), L"jpeg") == 0)
    {
        fmt = ImageFormat::Jpeg;
        return true;
    }
    return false;
}

} // namespace snaplite::util
