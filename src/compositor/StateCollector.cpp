#include <hypr-radiant/compositor/StateCollector.hpp>
#include <hypr-radiant/HyprlandCompat.hpp>
#include <hypr-radiant/Log.hpp>
#include <hypr-radiant/overview/MonitorWorkspaces.hpp>

#include <hyprland/src/Compositor.hpp>
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/desktop/view/window/Window.hpp>
#else
#include <hyprland/src/desktop/view/Window.hpp>
#endif
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/workspace/HLWorkspace.hpp>
#else
#include <hyprland/src/desktop/Workspace.hpp>
#endif

#include <cstdint>

namespace hypr_radiant {
namespace {

RadiantGeometry geometryFrom(const Vector2D& position, const Vector2D& size) {
    return {
        .position = {.x = position.x, .y = position.y},
        .size     = {.width = size.x, .height = size.y},
    };
}

std::int64_t monitorId(const PHLMONITOR& monitor) {
    if (!monitor)
        return -1;

    return static_cast<std::int64_t>(monitor->m_id);
}

std::int64_t workspaceId(const PHLWORKSPACE& workspace) {
    return valid(workspace) ? HyprlandCompat::workspaceId(workspace) : -1;
}

std::string workspaceName(const PHLWORKSPACE& workspace) {
    return valid(workspace) ? HyprlandCompat::workspaceName(workspace) : "";
}

} // namespace

RadiantState StateCollector::collect() const {
    RadiantState state;

    if (!g_pCompositor) {
        log::warn("cannot collect state: Hyprland compositor is not available");
        return state;
    }

    // Read on every collection rather than cached: Omarchy rewrites the file whenever a monitor
    // is plugged in, and a collection only happens when the overview opens or the desktop changes.
    const auto workspaceBlocks = loadMonitorWorkspaceBlocks();

    for (const auto& monitor : HyprlandCompat::monitors()) {
        if (!HyprlandCompat::monitorExists(monitor))
            continue;

        const auto activeWorkspace = monitor->m_activeWorkspace;
        const auto block           = workspaceBlocks.find(monitor->m_name);

        state.monitors.push_back({
            .id                  = monitorId(monitor),
            .name                = monitor->m_name,
            .geometry            = geometryFrom(monitor->m_position, monitor->m_size),
            .activeWorkspaceId   = workspaceId(activeWorkspace),
            .activeWorkspaceName = workspaceName(activeWorkspace),
            .workspaceBlock      = block == workspaceBlocks.end() ? -1 : block->second,
        });
    }

    for (const auto& workspace : HyprlandCompat::workspaces()) {
        if (HyprlandCompat::workspaceInert(workspace))
            continue;

        const auto monitor      = workspace->m_monitor.lock();
        const auto validMonitor = HyprlandCompat::monitorExists(monitor);

        state.workspaces.push_back({
            .id             = workspaceId(workspace),
            .name           = workspaceName(workspace),
            .monitorId      = validMonitor ? monitorId(monitor) : -1,
            .special        = HyprlandCompat::workspaceSpecial(workspace),
        });
    }

    for (const auto& window : HyprlandCompat::windows()) {
        if (!window)
            continue;

        const auto workspace    = window->m_workspace;
        const auto monitor      = window->m_monitor.lock();
        const auto validMonitor = HyprlandCompat::monitorExists(monitor);

        state.windows.push_back({
            .stableId      = HyprlandCompat::windowStableId(window),
            .title         = HyprlandCompat::windowTitle(window),
            .className     = HyprlandCompat::windowClass(window),
            .geometry      = geometryFrom(HyprlandCompat::windowPosition(window), HyprlandCompat::windowSize(window)),
            .workspaceId   = workspaceId(workspace),
            .monitorId     = validMonitor ? monitorId(monitor) : -1,
            .mapped        = HyprlandCompat::windowMapped(window),
            .floating      = HyprlandCompat::windowFloating(window),
            .fullscreen    = HyprlandCompat::windowFullscreen(window),
        });
    }

    return state;
}

} // namespace hypr_radiant
