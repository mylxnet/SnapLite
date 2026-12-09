#pragma once

#include <windows.h>

#include <string>

namespace snaplite::app {

// 开机自启：HKCU\Software\Microsoft\Windows\CurrentVersion\Run\SnapLite
class AutoStart
{
public:
    static bool IsEnabled();
    static bool Apply(bool enable);
    static std::wstring QuotedExePath();
    static std::wstring RunCommand();   // QuotedExePath() + L" --background"

    // 仅供测试：把 Run 键替换为 root 下的 subKey；传 nullptr 恢复默认（HKCU\...\Run）
    static void SetRegistryRootForTest(HKEY root, const std::wstring& subKey);
};

} // namespace snaplite::app
