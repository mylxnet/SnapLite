#pragma once

namespace snaplite::settings {

// 把旧版 %AppData%\QuickOcr 的配置与语言包迁移到 %AppData%\SnapLite。
// 旧目录只读不改；以 SnapLite\settings.json 是否存在判断是否已迁移。
// 返回 true 表示本次确实复制了配置；失败只记日志，不阻断启动。
bool MigrateFromV1();

} // namespace snaplite::settings
