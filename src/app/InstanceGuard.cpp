#include "app/InstanceGuard.h"

namespace snaplite::app {

InstanceGuard::InstanceGuard()
{
    constexpr const wchar_t* kMutexName = L"Local\\SnapLite.SingleInstance";
    mutex_ = CreateMutexW(nullptr, TRUE, kMutexName);
    const DWORD err = GetLastError();
    if (mutex_ == nullptr || err == ERROR_ALREADY_EXISTS || err == ERROR_ACCESS_DENIED)
    {
        // 已有实例持有了 Mutex：本实例不是主人，关闭句柄后退出
        if (mutex_ != nullptr)
            CloseHandle(mutex_);
        mutex_ = nullptr;
    }
}

InstanceGuard::~InstanceGuard()
{
    if (mutex_ != nullptr)
    {
        ReleaseMutex(mutex_);
        CloseHandle(mutex_);
    }
}

UINT GetWakeupMessage()
{
    static const UINT message = RegisterWindowMessageW(L"SnapLite.Wakeup");
    return message;
}

} // namespace snaplite::app
