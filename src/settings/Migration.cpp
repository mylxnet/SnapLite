#include "settings/Migration.h"

#include <windows.h>

#include "util/Logger.h"
#include "util/Paths.h"

namespace snaplite::settings {

bool MigrateFromV1()
{
    const std::wstring destination = paths::GetSettingsPath();
    const std::wstring source = paths::GetLegacySettingsPath();

    // 迁移只发生一次：目标配置存在即认为已经迁移过
    if (paths::FileExists(destination))
    {
        log::InfoW(L"SnapLite 配置已存在，跳过旧版迁移");
        return false;
    }
    if (!paths::FileExists(source))
    {
        log::InfoW(L"旧版 QuickOcr 配置不存在，跳过迁移");
        return false;
    }

    if (!paths::EnsureDir(paths::GetAppDataDir()))
    {
        log::ErrorW(L"无法创建 SnapLite 数据目录，迁移失败");
        return false;
    }

    // 旧目录只读：CopyFileW 的第三个参数为 TRUE，不覆盖目标
    if (!CopyFileW(source.c_str(), destination.c_str(), TRUE))
    {
        log::ErrorW(L"复制旧版配置失败，错误码 " +
                    std::to_wstring(GetLastError()));
        return false;
    }
    log::InfoW(L"已迁移旧版配置：" + source + L" -> " + destination);

    // 旧语言包只在目标不存在时复制，逐个复制，不修改旧目录
    const std::wstring sourceTessdata = paths::GetLegacyTessdataDir();
    const std::wstring destinationTessdata = paths::GetTessdataDir();
    const std::wstring pattern = sourceTessdata + L"\\*.traineddata";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        if (paths::EnsureDir(destinationTessdata))
        {
            do
            {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    continue;
                const std::wstring from = sourceTessdata + L"\\" + fd.cFileName;
                const std::wstring to = destinationTessdata + L"\\" + fd.cFileName;
                if (paths::FileExists(to))
                {
                    log::InfoW(L"语言包已存在，跳过：" + std::wstring(fd.cFileName));
                    continue;
                }
                if (CopyFileW(from.c_str(), to.c_str(), TRUE))
                    log::InfoW(L"已迁移语言包：" + std::wstring(fd.cFileName));
                else
                    log::WarnW(L"复制语言包失败：" + std::wstring(fd.cFileName));
            } while (FindNextFileW(h, &fd));
        }
        FindClose(h);
    }

    log::InfoW(L"旧版配置迁移完成");
    return true;
}

} // namespace snaplite::settings
