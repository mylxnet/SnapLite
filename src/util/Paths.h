#pragma once

#include <string>

namespace snaplite::paths {

// 单元测试注入 AppData 根目录（临时目录），生产环境不要调用。
// 注入后 GetAppDataDir() 指向 <root>/SnapLite，GetLegacyAppDataDir() 指向 <root>/QuickOcr。
void SetAppDataRootForTest(const std::wstring& root);
void ResetAppDataRootForTest();

std::wstring GetExePath();
std::wstring GetExeDir();             // 末尾保留一个反斜杠

std::wstring GetAppDataDir();         // %AppData%/SnapLite
std::wstring GetLegacyAppDataDir();   // %AppData%/QuickOcr（仅迁移读取）
std::wstring GetLogDir();             // %AppData%/SnapLite/logs
std::wstring GetTessdataDir();        // %AppData%/SnapLite/tessdata
std::wstring GetLegacyTessdataDir();  // %AppData%/QuickOcr/tessdata（仅迁移读取）

std::wstring GetSettingsPath();
std::wstring GetLegacySettingsPath();

bool EnsureDir(const std::wstring& dir);
bool FileExists(const std::wstring& path);

} // namespace snaplite::paths
