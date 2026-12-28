#pragma once

#include <windows.h>

#include <string>

#include "util/ImageCodec.h"

namespace snaplite::util {

// 默认文件名 SnapLite_yyyyMMdd_HHmmss.png（纯函数，时间可注入）
std::wstring DefaultSaveName(const SYSTEMTIME& t);

// 默认保存目录：系统「图片」文件夹下的「截图」子目录（不存在时自动创建）；
// 子目录创建失败退回图片根目录；取不到图片目录返回空串。
// 单元测试可注入图片根目录；传入空串恢复使用系统目录（生产环境不要调用）。
void SetPicturesDirForTest(const std::wstring& root);
std::wstring DefaultSaveFolder();
// 文件名非法字符检查：\ / : * ? " < > | 及控制字符；空白名、只有扩展名、保留名（CON、PRN、AUX、NUL、COM1–9、LPT1–9，不区分大小写，含扩展名时也算）返回 false
bool IsValidFileName(const std::wstring& name);

class ISaveDialog {
public:
    virtual ~ISaveDialog() = default;
    // 用户取消返回 false；成功返回完整路径和所选格式
    virtual bool Show(HWND owner, const std::wstring& defaultName, std::wstring& path, ImageFormat& fmt) = 0;
    // 录制用 MP4 另存为（v1.0.3 新增）：用户取消返回 false；成功返回完整路径。
    // 默认实现返回 false，便于测试桩只实现需要的方法。
    virtual bool ShowVideo(HWND owner, const std::wstring& defaultName, std::wstring& path)
    {
        (void)owner;
        (void)defaultName;
        (void)path;
        return false;
    }
    // 上一次 Show / ShowVideo 返回 false 时：true = 对话框打不开（出错），false = 用户取消
    virtual bool LastFailed() const { return false; }
};

// 默认文件名 SnapLite_yyyyMMdd_HHmmss.mp4（纯函数，时间可注入，与 DefaultSaveName 同格式）
std::wstring DefaultVideoSaveName(const SYSTEMTIME& t);

// 默认视频保存目录：系统「视频」文件夹（不存在时自动创建）；取不到返回空串。
// 单元测试可注入视频根目录；传入空串恢复使用系统目录（生产环境不要调用）。
void SetVideosDirForTest(const std::wstring& root);
std::wstring DefaultVideoSaveFolder();
// IFileSaveDialog：图片模式类型 PNG / JPG、默认扩展名 png、默认目录 DefaultSaveFolder()（系统图片\截图）；
// 视频模式（ShowVideo）类型 MP4、默认扩展名 mp4、默认目录 DefaultVideoSaveFolder()（系统「视频」）。
// Show 前显式 SetDefaultExtension；FOS_STRICTFILETYPES 只限制可选扩展名；
// 每次显示都用固定 GUID + ClearClientData() 保证不记忆上次目录（§八.7）
ISaveDialog& SystemSaveDialog();

} // namespace snaplite::util
