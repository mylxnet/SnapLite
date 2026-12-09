// 阶段 2a 测试 —— CaptureSession 冒烟（T-SES）
// 依据：doc/tasks/stage2_interfaces.md 第 6 节
// 覆盖：IsRunning() 初始为 false
// 注意：会话交互（Run 模态循环）记为「需人工验收」，不做自动化

#include <doctest/doctest.h>

#include "capture/CaptureSession.h"

using namespace snaplite::capture;

TEST_CASE("T-SES-01 CaptureSession::IsRunning 初始为 false" * doctest::test_suite("CaptureSession"))
{
    // 刚加载 DLL/程序，未调用过 Run → 应为 false
    CHECK(CaptureSession::IsRunning() == false);
}

TEST_CASE("T-SES-NOTE 会话交互需人工验收" * doctest::test_suite("CaptureSession"))
{
    // Run() 是模态消息循环，自动化测试无法可靠驱动 Esc/Enter
    // 人工验收步骤记于此：
    // 1. 按 Ctrl+Shift+O 触发截图会话
    // 2. 拖拽框选 → 松开 → Adjust 状态可见遮罩挖空和手柄
    // 3. Enter 或双击选区 → Confirmed
    // 4. ESC → Cancelled
    // 5. Run 中再次按热键 → IsRunning() 阻止第二个 Run
    WARN("CaptureSession::Run 交互需人工验收，自动化仅测 IsRunning() 初始态");
}
