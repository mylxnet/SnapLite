#include "app/DialogPolicy.h"

namespace snaplite::app {
namespace {

DialogKind g_kind = DialogKind::None;
HWND g_hwnd = nullptr;

} // namespace

DialogAction DecideDialog(DialogKind open, DialogKind want)
{
    (void)want;   // 无论请求哪一种，只要已有窗口就激活它
    return open == DialogKind::None ? DialogAction::OpenNew : DialogAction::ActivateExisting;
}

void RegisterDialog(DialogKind kind, HWND hwnd)
{
    g_kind = kind;
    g_hwnd = hwnd;
}

void UnregisterDialog(HWND hwnd)
{
    if (g_hwnd == hwnd)
    {
        g_hwnd = nullptr;
        g_kind = DialogKind::None;
    }
}

DialogKind CurrentDialogKind()
{
    if (g_hwnd && !IsWindow(g_hwnd))
    {
        g_hwnd = nullptr;
        g_kind = DialogKind::None;
    }
    return g_kind;
}

HWND CurrentDialogHwnd()
{
    if (g_hwnd && !IsWindow(g_hwnd))
    {
        g_hwnd = nullptr;
        g_kind = DialogKind::None;
    }
    return g_hwnd;
}

} // namespace snaplite::app
