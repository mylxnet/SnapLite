#pragma once

#include "capture/Geometry.h"
#include "capture/Image.h"

namespace snaplite::capture {

struct VirtualScreen { Rect bounds; };              // 物理像素，bounds.x/y 可为负

class IScreenSource {
public:
    virtual ~IScreenSource() = default;
    // 截取整个虚拟屏；失败返回 false（如安全桌面、BitBlt 返回 0）
    virtual bool Capture(Image& out, VirtualScreen& vs) = 0;
};

class GdiScreenSource : public IScreenSource {      // BitBlt + CAPTUREBLT
public: bool Capture(Image& out, VirtualScreen& vs) override;
};

} // namespace snaplite::capture
