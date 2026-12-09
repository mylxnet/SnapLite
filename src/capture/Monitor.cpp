#include "capture/Monitor.h"

#include <windows.h>

#include "util/Logger.h"

namespace snaplite::capture {
namespace {

struct EnumContext
{
    std::vector<MonitorDesc>* out = nullptr;
    Point origin{0, 0};
};

// GetDpiForMonitor：shcore 在 Windows 8.1 起才有，动态加载，取不到时按 96 处理
typedef HRESULT (WINAPI* GetDpiForMonitorFn)(HMONITOR, int, UINT*, UINT*);

unsigned QueryDpi(HMONITOR monitor)
{
    static GetDpiForMonitorFn getDpi = []() -> GetDpiForMonitorFn {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        if (!shcore)
            return nullptr;
        // shcore 由系统加载，这里不释放
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
        return reinterpret_cast<GetDpiForMonitorFn>(
            reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor")));
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    }();

    UINT dx = 0, dy = 0;
    if (getDpi && SUCCEEDED(getDpi(monitor, 0 /* MDT_EFFECTIVE_DPI */, &dx, &dy)) && dx > 0)
        return dx;
    return 96;
}

Rect ToScreenshotRect(const RECT& r, Point origin)
{
    Rect out;
    out.x = static_cast<int>(r.left) - origin.x;
    out.y = static_cast<int>(r.top) - origin.y;
    out.w = static_cast<int>(r.right) - static_cast<int>(r.left);
    out.h = static_cast<int>(r.bottom) - static_cast<int>(r.top);
    return out;
}

BOOL CALLBACK EnumProc(HMONITOR monitor, HDC, LPRECT, LPARAM param)
{
    auto* ctx = reinterpret_cast<EnumContext*>(param);

    MONITORINFOEXW info{};   // 用 EX 版本，GetMonitorInfoW 接受
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
        return TRUE;

    MonitorDesc desc;
    desc.bounds = ToScreenshotRect(info.rcMonitor, ctx->origin);
    desc.work = ToScreenshotRect(info.rcWork, ctx->origin);
    desc.dpi = QueryDpi(monitor);
    ctx->out->push_back(desc);
    return TRUE;
}

long long CenterDistance2(Rect a, Rect b)
{
    const long long ax = static_cast<long long>(a.x) * 2 + a.w;
    const long long ay = static_cast<long long>(a.y) * 2 + a.h;
    const long long bx = static_cast<long long>(b.x) * 2 + b.w;
    const long long by = static_cast<long long>(b.y) * 2 + b.h;
    const long long dx = ax - bx;
    const long long dy = ay - by;
    return dx * dx + dy * dy;
}

} // namespace

SystemMonitorProvider::SystemMonitorProvider(Point virtualOrigin)
    : origin_(virtualOrigin)
{
}

std::vector<MonitorDesc> SystemMonitorProvider::Monitors()
{
    std::vector<MonitorDesc> out;
    EnumContext ctx;
    ctx.out = &out;
    ctx.origin = origin_;
    if (!EnumDisplayMonitors(nullptr, nullptr, &EnumProc, reinterpret_cast<LPARAM>(&ctx)))
    {
        log::ErrorW(L"EnumDisplayMonitors 失败，错误码 " + std::to_wstring(GetLastError()));
        out.clear();
    }
    return out;
}

const MonitorDesc* MonitorForRect(const std::vector<MonitorDesc>& monitors, Rect r)
{
    const MonitorDesc* best = nullptr;
    long long bestArea = 0;

    // 第一步：与 r 交集面积最大的显示器
    for (const MonitorDesc& m : monitors)
    {
        const Rect overlap = Intersect(m.bounds, r);
        const long long area = overlap.Empty()
            ? 0
            : static_cast<long long>(overlap.w) * static_cast<long long>(overlap.h);
        if (area > bestArea)
        {
            bestArea = area;
            best = &m;
        }
    }
    if (best)
        return best;

    // 第二步：都不相交时取离 r 中心最近的
    long long bestDist = -1;
    for (const MonitorDesc& m : monitors)
    {
        const long long dist = CenterDistance2(m.bounds, r);
        if (bestDist < 0 || dist < bestDist)
        {
            bestDist = dist;
            best = &m;
        }
    }
    return best;
}

} // namespace snaplite::capture
