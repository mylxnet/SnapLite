#pragma once

#include "capture/Geometry.h"
#include "capture/Image.h"

namespace snaplite::capture {

struct VirtualScreen { Rect bounds; };              // 物理像素，bounds.x/y 可为负

// 纯函数：把虚拟屏坐标换算为整屏位图内局部坐标（供 Crop 等使用）。
// local.x = virtualRect.x - vs.bounds.x，local.y = virtualRect.y - vs.bounds.y；宽高不变。
Rect ToVirtualScreenLocal(const Rect& virtualRect, const VirtualScreen& vs);

class IScreenSource {
public:
    virtual ~IScreenSource() = default;
    // 截取整个虚拟屏；失败返回 false（如安全桌面、BitBlt 返回 0）
    virtual bool Capture(Image& out, VirtualScreen& vs) = 0;
    // v1.0.3：只抓虚拟屏物理像素矩形 region（x/y 可为负）；失败返回 false。
    // 默认实现返回 false，保证既有假实现/测试替身无需改动。
    virtual bool CaptureRect(const Rect& region, Image& out) { (void)region; (void)out; return false; }
};

class GdiScreenSource : public IScreenSource {      // BitBlt + CAPTUREBLT
public:
    bool Capture(Image& out, VirtualScreen& vs) override;
    bool CaptureRect(const Rect& region, Image& out) override;
};

} // namespace snaplite::capture
