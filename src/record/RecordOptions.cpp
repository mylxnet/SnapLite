// v1.0.7 录制选项辅助实现：默认文件名生成、目标文件存在性校验
#include "record/RecordOptions.h"

#include <windows.h>

#include <cwchar>

namespace snaplite::record {

std::wstring DefaultFileName()
{
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t buf[64]{};
    std::swprintf(buf, 64, L"SnapLite_%04d%02d%02d_%02d%02d%02d.mp4",
                  t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

std::wstring ValidateRecordTarget(const std::wstring& dir, const std::wstring& fileName)
{
    std::wstring err = ValidateRecordDir(dir);
    if (!err.empty())
        return err;
    err = ValidateRecordFileName(fileName);
    if (!err.empty())
        return err;

    const std::wstring full = JoinRecordPath(dir, fileName);
    if (full.empty())
        return L"保存路径为空";
    const DWORD attr = GetFileAttributesW(full.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES)
        return L"目标文件已存在，请更换文件名或保存位置，避免覆盖已有文件";
    return {};
}

} // namespace snaplite::record
