#include <hypr-radiant/compositor/ActivationController.hpp>
#include <hypr-radiant/HyprlandCompat.hpp>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/desktop/view/window/Window.hpp>
#else
#include <hyprland/src/desktop/view/Window.hpp>
#endif

namespace hypr_radiant {
namespace {

PHLWINDOW windowByStableId(std::uint64_t stableId) {
    if (!g_pCompositor)
        return nullptr;

    for (const auto& window : HyprlandCompat::windows()) {
        if (window && HyprlandCompat::windowStableId(window) == stableId)
            return window;
    }

    return nullptr;
}

bool activateWorkspace(std::int64_t workspaceId, std::int64_t monitorId = -1) {
    if (!g_pCompositor)
        return false;

    auto workspace = HyprlandCompat::workspaceById(workspaceId);
    if (!workspace && monitorId >= 0)
        workspace = HyprlandCompat::createWorkspace(workspaceId, monitorId);
    if (!workspace)
        return false;

    const auto monitor = workspace->m_monitor.lock();
    if (!HyprlandCompat::monitorExists(monitor))
        return false;

    monitor->changeWorkspace(workspace, false, false, false);
    return true;
}

} // namespace

bool ActivationController::activate(const OverviewTarget& target) const {
    if (target.type == OverviewTargetType::Workspace || target.type == OverviewTargetType::NewWorkspace)
        return activateWorkspace(target.workspaceId, target.monitorId);

    if (target.type != OverviewTargetType::Window)
        return false;

    const auto window = windowByStableId(target.windowId);
    if (!window || !window->m_workspace)
        return false;

    if (!activateWorkspace(HyprlandCompat::workspaceId(window->m_workspace)))
        return false;

    const auto focus = Desktop::focusState();
    if (!focus)
        return false;

    focus->fullWindowFocus(window, Desktop::FOCUS_REASON_SWITCH_TO_WINDOW_HARD);
    return true;
}

bool ActivationController::moveWindow(std::uint64_t windowId, std::int64_t workspaceId, std::int64_t monitorId) const {
    if (!g_pCompositor || workspaceId <= 0 || monitorId < 0)
        return false;

    const auto window = windowByStableId(windowId);
    if (!window)
        return false;

    auto workspace = HyprlandCompat::workspaceById(workspaceId);
    if (!workspace)
        workspace = HyprlandCompat::createWorkspace(workspaceId, monitorId);
    if (!workspace)
        return false;

    return HyprlandCompat::moveWindowToWorkspace(window, workspace);
}

bool ActivationController::closeWindow(std::uint64_t windowId) const {
    const auto window = windowByStableId(windowId);
    if (!window)
        return false;

    // A polite close, the same request a titlebar close button sends: the client still gets to
    // prompt about unsaved work, and may refuse outright.
    return HyprlandCompat::closeWindow(window);
}

} // namespace hypr_radiant
