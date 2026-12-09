#include "ui/ResultPanel.h"

namespace snaplite::ui {

capture::Rect PlaceResultPanel(capture::Rect sel, capture::Size panel, capture::Rect work, int gap)
{
    // 面板比工作区还宽时缩窄到工作区宽度，保证不超出 work
    const int w = (work.w > 0 && panel.w > work.w) ? work.w : panel.w;
    const int h = panel.h;

    // 1) 首选选区右侧；gap 为面板与选区之间的水平间距（物理像素）
    int x = sel.Right() + gap;

    // 2) 右侧超出工作区 → 换到选区左侧
    if (x + w > work.Right())
    {
        x = sel.x - w - gap;

        // 3) 左侧也超出 → 贴选区内右侧（面板右边与选区右边对齐）
        if (x < work.x)
            x = sel.Right() - w;
    }

    // 水平钳制在 work 内；面板比工作区还宽时贴工作区左边（w 已在上面缩窄）
    if (x + w > work.Right())
        x = work.Right() - w;
    if (x < work.x)
        x = work.x;

    // 4) 纵向与选区顶对齐，钳制在 work 内；放不下时贴 work 顶部
    int y = sel.y;
    if (y + h > work.Bottom())
        y = work.Bottom() - h;
    if (y < work.y)
        y = work.y;

    return capture::Rect{x, y, w, h};
}

} // namespace snaplite::ui
