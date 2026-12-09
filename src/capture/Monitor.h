#pragma once

#include <vector>

#include "capture/Geometry.h"

namespace snaplite::capture {

struct MonitorDesc { Rect bounds; Rect work; unsigned dpi = 96; };  // 坐标已换算到截图坐标系

class IMonitorProvider {
public:
    virtual ~IMonitorProvider() = default;
    virtual std::vector<MonitorDesc> Monitors() = 0;
};

class SystemMonitorProvider : public IMonitorProvider {             // EnumDisplayMonitors + GetDpiForMonitor
public: explicit SystemMonitorProvider(Point virtualOrigin);       // 传 vs.bounds 的 x/y，用于换算
        std::vector<MonitorDesc> Monitors() override;
private:
    Point origin_;
};

// 与 r 交集面积最大的显示器；都不相交时取离 r 中心最近的；列表为空返回 nullptr
const MonitorDesc* MonitorForRect(const std::vector<MonitorDesc>& monitors, Rect r);

} // namespace snaplite::capture
