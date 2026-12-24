#pragma once

#include <windows.h>

#include <string>

#include "util/ImageCodec.h"

namespace snaplite::util {

// 默认文件名 SnapLite_yyyyMMdd_HHmmss.png（纯函数，时间可注入）
std::wstring DefaultSaveName(const SYSTEMTIME& t);
// 文件名非法字符检查：\ / : * ? " < > | 及控制字符；空白名、只有扩展名、保留名（CON、PRN、AUX、NUL、COM1–9、LPT1–9，不区分大小写，含扩展名时也算）返回 false
bool IsValidFileName(const std::wstring& name);

class ISaveDialog {
public:
    virtual ~ISaveDialog() = default;
    // 用户取消返回 false；成功返回完整路径和所选格式
    virtual bool Show(HWND owner, const std::wstring& defaultName, std::wstring& path, ImageFormat& fmt) = 0;
    // 上一次 Show 返回 false 时：true = 对话框打不开（出错），false = 用户取消
    virtual bool LastFailed() const { return false; }
};
// IFileSaveDialog：类型 PNG / JPG，Show 前调用 SetDefaultExtension(L"png") 显式设置默认扩展名，
// 切换文件类型时对话框自动更新为对应类型的第一个扩展名；FOS_STRICTFILETYPES 仅限制只能选指定扩展名；
// 不调用 SetFolder（不记忆上次目录，§八.7），SetClientGuid 使用固定 GUID 并在显示前 ClearClientData()
ISaveDialog& SystemSaveDialog();

} // namespace snaplite::util
