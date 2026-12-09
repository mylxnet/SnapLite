#pragma once

#include <functional>
#include <string>

namespace snaplite::ocr {

// 识别结果：ok 为 true 时 text 是整理后的文字（空串表示未识别到）；
// !ok 时 error 是可直接显示在结果面板里的中文原因。
struct OcrResult {
    bool ok = false;
    std::wstring text;
    std::wstring error;
};

// 进度：percent 取值 0..100；percent < 0 表示不确定进度（界面上显示转圈）。
struct Progress {
    int percent = -1;
    std::wstring message;
};

// 进度回调。可能在工作线程调用，实现方不要直接操作界面，需自行 Post 回 UI 线程。
using ProgressFn = std::function<void(const Progress&)>;

} // namespace snaplite::ocr
