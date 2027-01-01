// 阶段 7-0 探针测试：验证纯函数头文件可独立编译链接
#include <doctest/doctest.h>

#include "record/AudioLevel.h"
#include "record/PointerHighlight.h"

TEST_CASE("Stage7Probe: AudioLevel header compiles and ComputeRms handles null")
{
    CHECK(snaplite::record::ComputeRms(nullptr, 0) == 0.0f);
}
