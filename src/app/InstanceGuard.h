#pragma once

#include <windows.h>

namespace snaplite::app {

// 单实例保护：命名 Mutex Local\SnapLite.SingleInstance
class InstanceGuard
{
public:
    InstanceGuard();
    ~InstanceGuard();

    InstanceGuard(const InstanceGuard&) = delete;
    InstanceGuard& operator=(const InstanceGuard&) = delete;

    bool Acquired() const { return mutex_ != nullptr; }

private:
    HANDLE mutex_ = nullptr;
};

// 唤醒消息 SnapLite.Wakeup（同一进程内多次调用返回同一个值）
UINT GetWakeupMessage();

} // namespace snaplite::app
