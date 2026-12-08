#pragma once

#include <string>

namespace snaplite::log {

// 初始化日志目录并清理 14 天前的日志；失败时日志退化为静默
bool Init(const std::wstring& logDir);
void Shutdown();

void Info(const std::string& message);
void Warn(const std::string& message);
void Error(const std::string& message);

// 宽字符入口，内部转成 UTF-8 后写入
void InfoW(const std::wstring& message);
void WarnW(const std::wstring& message);
void ErrorW(const std::wstring& message);

} // namespace snaplite::log
