// 阶段 2b 测试 —— CaptureSession 扩展（T-SES）
// 依据：doc/tasks/stage2_interfaces.md 第 13 节
// 覆盖：Outcome 新字段默认值；Result 新枚举值；IsRunning 初始 false

#include <doctest/doctest.h>

#include <windows.h>

#include "capture/CaptureSession.h"

using namespace snaplite::capture;

// ================= Outcome 结构 =================

TEST_CASE("T-SES-01 CaptureSession::Result — 新枚举值存在（含 Copied、Saved）" * doctest::test_suite("CaptureSession::Result"))
{
    // 确认枚举值都存在
    CaptureSession::Result r1 = CaptureSession::Result::Cancelled;
    CaptureSession::Result r2 = CaptureSession::Result::Confirmed;  // 保留兼容
    CaptureSession::Result r3 = CaptureSession::Result::Failed;
    CaptureSession::Result r4 = CaptureSession::Result::Copied;
    CaptureSession::Result r5 = CaptureSession::Result::Saved;

    // 转换为 int 确保都有不同值
    CHECK((int)r1 != (int)r2);
    CHECK((int)r2 != (int)r3);
    CHECK((int)r3 != (int)r4);
    CHECK((int)r4 != (int)r5);
    CHECK((int)r5 != (int)r1);
}

TEST_CASE("T-SES-02 CaptureSession::Outcome — 默认构造值" * doctest::test_suite("CaptureSession::Outcome"))
{
    CaptureSession::Outcome o{};
    CHECK(o.result == CaptureSession::Result::Cancelled);  // 枚举默认构造 → 0
    CHECK(o.selection.Empty() == true);
    CHECK(o.savedPath.empty());
    CHECK(o.error.empty());
}

TEST_CASE("T-SES-03 CaptureSession::Outcome — Result::Saved 时 savedPath 可设置" * doctest::test_suite("CaptureSession::Outcome"))
{
    CaptureSession::Outcome o;
    o.result = CaptureSession::Result::Saved;
    o.savedPath = L"C:\\test\\snap.png";
    CHECK(o.savedPath == L"C:\\test\\snap.png");
}

TEST_CASE("T-SES-04 CaptureSession::Outcome — Result::Failed 时 error 可设置" * doctest::test_suite("CaptureSession::Outcome"))
{
    CaptureSession::Outcome o;
    o.result = CaptureSession::Result::Failed;
    o.error = L"截图失败：无法创建遮罩窗口";
    CHECK(o.error.empty() == false);
}

// ================= Services 结构 =================

TEST_CASE("T-SES-05 CaptureSession::Services — 默认全 nullptr" * doctest::test_suite("CaptureSession::Services"))
{
    CaptureSession::Services s{};
    CHECK(s.clipboard == nullptr);
    CHECK(s.saveDialog == nullptr);
}

// ================= IsRunning =================

TEST_CASE("T-SES-06 CaptureSession::IsRunning — 初始 false（进程启动后、未调用 Run 时）" * doctest::test_suite("CaptureSession::IsRunning"))
{
    // 在单元测试进程中，Run 从未被调用过 → 应为 false
    CHECK(CaptureSession::IsRunning() == false);
}
