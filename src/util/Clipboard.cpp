#include "util/Clipboard.h"

#include <cstring>

#include "util/ImageCodec.h"

namespace snaplite::util {
namespace {

// 把字节拷进一块可移动的全局内存；失败返回 nullptr
HGLOBAL MakeGlobal(const std::vector<uint8_t>& data)
{
    if (data.empty())
        return nullptr;
    HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE, data.size());
    if (!handle)
        return nullptr;
    void* dst = GlobalLock(handle);
    if (!dst)
    {
        GlobalFree(handle);
        return nullptr;
    }
    std::memcpy(dst, data.data(), data.size());
    GlobalUnlock(handle);
    return handle;
}

void SetError(std::wstring* error, const wchar_t* text)
{
    if (error)
        *error = text;
}

// 打开剪贴板，失败时间隔 intervalMs 再试，共 max(1, retries) 次
bool OpenWithRetry(IClipboard& cb, HWND owner, const ClipboardOptions& opt)
{
    const int attempts = opt.retries < 1 ? 1 : opt.retries;
    for (int i = 1; i < attempts; ++i)
    {
        if (cb.Open(owner))
            return true;
        if (opt.intervalMs > 0)
            Sleep(static_cast<DWORD>(opt.intervalMs));
    }
    return cb.Open(owner);
}

class SystemClipboardImpl : public IClipboard
{
public:
    bool Open(HWND owner) override { return OpenClipboard(owner) != FALSE; }
    void Close() override { CloseClipboard(); }
    bool Empty() override { return EmptyClipboard() != FALSE; }
    bool SetData(UINT format, HGLOBAL data) override { return SetClipboardData(format, data) != nullptr; }
    UINT RegisterFormat(const wchar_t* name) override { return RegisterClipboardFormatW(name); }
};

} // namespace

IClipboard& SystemClipboard()
{
    static SystemClipboardImpl instance;
    return instance;
}

std::vector<uint8_t> MakeDibV5(const capture::Image& img)
{
    std::vector<uint8_t> out;
    if (img.Empty())
        return out;

    BITMAPV5HEADER header{};
    header.bV5Size = sizeof(BITMAPV5HEADER);
    header.bV5Width = img.width;
    header.bV5Height = img.height;          // 正数 = 自下而上
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5SizeImage = static_cast<DWORD>(img.stride) * static_cast<DWORD>(img.height);
    header.bV5RedMask = 0x00FF0000;
    header.bV5GreenMask = 0x0000FF00;
    header.bV5BlueMask = 0x000000FF;
    header.bV5AlphaMask = 0xFF000000;
    // 声明为 sRGB 色彩空间，接收方才会按 BGRA（含 Alpha）解释
    header.bV5CSType = 0x57696E20;   // LCS_WINDOWS_COLOR_SPACE（'Win '，写成数值避免多字符常量警告）

    out.resize(sizeof(header) + static_cast<size_t>(img.stride) * img.height);
    std::memcpy(out.data(), &header, sizeof(header));
    uint8_t* dst = out.data() + sizeof(header);
    // 自下而上：最后一行最先存放
    for (int y = img.height - 1; y >= 0; --y)
    {
        std::memcpy(dst, img.pixels.data() + static_cast<size_t>(y) * img.stride, static_cast<size_t>(img.stride));
        dst += img.stride;
    }
    return out;
}

bool SetImage(IClipboard& cb, HWND owner, const capture::Image& img, ClipboardOptions opt, std::wstring* error)
{
    if (error)
        error->clear();
    if (img.Empty())
    {
        SetError(error, L"图像为空，无法复制");
        return false;
    }

    // 打开剪贴板之前先把两种数据准备好，尽量缩短占用剪贴板的时间
    HGLOBAL dib = MakeGlobal(MakeDibV5(img));
    std::vector<uint8_t> png;
    HGLOBAL pngData = nullptr;
    if (dib && EncodeImage(img, ImageFormat::Png, png, error))
        pngData = MakeGlobal(png);
    if (!dib || !pngData)
    {
        GlobalFree(dib);
        GlobalFree(pngData);
        if (!error || error->empty())
            SetError(error, L"准备剪贴板数据失败");
        return false;
    }

    const UINT pngFormat = cb.RegisterFormat(L"PNG");
    if (pngFormat == 0)
    {
        GlobalFree(dib);
        GlobalFree(pngData);
        SetError(error, L"注册 PNG 剪贴板格式失败");
        return false;
    }

    if (!OpenWithRetry(cb, owner, opt))
    {
        GlobalFree(dib);
        GlobalFree(pngData);
        SetError(error, L"剪贴板被占用");
        return false;
    }

    bool ok = cb.Empty();
    if (ok)
    {
        ok = cb.SetData(CF_DIBV5, dib);
        if (ok)
            dib = nullptr;   // 所有权已交给剪贴板
    }
    if (ok)
    {
        ok = cb.SetData(pngFormat, pngData);
        if (ok)
            pngData = nullptr;
    }
    if (!ok)
    {
        // 不要留下只有一半数据的剪贴板内容
        cb.Empty();
        SetError(error, L"写入剪贴板失败");
    }
    cb.Close();

    // 失败时释放仍归本函数所有的内存
    GlobalFree(dib);
    GlobalFree(pngData);
    return ok;
}

bool SetText(IClipboard& cb, HWND owner, const std::wstring& text, ClipboardOptions opt)
{
    // CF_UNICODETEXT 以两个零字节结尾
    std::vector<uint8_t> data((text.size() + 1) * sizeof(wchar_t), 0);
    std::memcpy(data.data(), text.c_str(), text.size() * sizeof(wchar_t));

    HGLOBAL handle = MakeGlobal(data);
    if (!handle)
        return false;

    if (!OpenWithRetry(cb, owner, opt))
    {
        GlobalFree(handle);
        return false;
    }

    bool ok = cb.Empty();
    if (ok)
    {
        ok = cb.SetData(CF_UNICODETEXT, handle);
        if (ok)
            handle = nullptr;
    }
    if (!ok)
        cb.Empty();
    cb.Close();

    GlobalFree(handle);
    return ok;
}

} // namespace snaplite::util
