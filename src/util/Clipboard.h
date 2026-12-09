#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "capture/Image.h"

namespace snaplite::util {

class IClipboard {                 // 可注入
public:
    virtual ~IClipboard() = default;
    virtual bool Open(HWND owner) = 0;
    virtual void Close() = 0;
    virtual bool Empty() = 0;
    virtual bool SetData(UINT format, HGLOBAL data) = 0;    // 成功后所有权归剪贴板
    virtual UINT RegisterFormat(const wchar_t* name) = 0;
};
IClipboard& SystemClipboard();

struct ClipboardOptions { int retries = 3; int intervalMs = 50; };
// 放 CF_DIBV5（自下而上、32bpp、BI_BITFIELDS）和注册格式 "PNG" 两种；Open 失败按 options 重试；
// 任一步失败时释放已分配内存并返回 false
bool SetImage(IClipboard& cb, HWND owner, const capture::Image& img, ClipboardOptions opt = {}, std::wstring* error = nullptr);
bool SetText(IClipboard& cb, HWND owner, const std::wstring& text, ClipboardOptions opt = {});   // 阶段 4 用，2b 先实现

// 测试辅助（纯函数）：Image → CF_DIBV5 字节（含 BITMAPV5HEADER）
std::vector<uint8_t> MakeDibV5(const capture::Image& img);

} // namespace snaplite::util
