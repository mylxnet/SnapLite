#pragma once

namespace snaplite::selftest {

// 阶段 0 的 Tesseract / ZXing 验证代码集中在这里，不进入正式模块。
// 结果写到 exe 同级 selftest_result.txt；成功返回 0。
int RunSelfTest();

} // namespace snaplite::selftest
