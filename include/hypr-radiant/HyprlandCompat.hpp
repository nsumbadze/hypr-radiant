#pragma once

#include <hyprland/src/Compositor.hpp>
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/workspace/HLWorkspace.hpp>
#else
#include <hyprland/src/desktop/Workspace.hpp>
#endif
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/desktop/view/window/Window.hpp>
#else
#include <hyprland/src/desktop/view/Window.hpp>
#endif
#include <hyprland/src/event/EventBus.hpp>

#ifndef HYPR_RADIANT_HYPRLAND_STATE_API
#if __has_include(<hyprland/src/state/MonitorState.hpp>)
#define HYPR_RADIANT_HYPRLAND_STATE_API 1
#else
#define HYPR_RADIANT_HYPRLAND_STATE_API 0
#endif
#endif

#if HYPR_RADIANT_HYPRLAND_STATE_API
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#else
#include <hyprland/src/helpers/Monitor.hpp>
#endif

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/desktop/view/window/WindowMetadata.hpp>
#else
#include <hyprland/src/managers/XWaylandManager.hpp>
#endif

namespace hypr_radiant::HyprlandCompat {

inline const std::vector<PHLWINDOW>& windows() {
    static const std::vector<PHLWINDOW> empty;

#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = Desktop::windowState();
    return state ? state->windows() : empty;
#else
    return g_pCompositor ? g_pCompositor->m_windows : empty;
#endif
}

inline Vector2D windowPosition(const PHLWINDOW& window) {
    if (!window)
        return {};

#if HYPR_RADIANT_HYPRLAND_STATE_API
    // An overview opened while Hyprland is moving a window must lay out the preview at the
    // compositor's settled destination. Capturing CURRENT here freezes an in-flight animation
    // into the session, leaving cards offset or clipped until the overview is reopened.
    return window->position(Desktop::View::IGeometric::GEOMETRIC_GOAL);
#else
    return window->m_realPosition->goal();
#endif
}

inline Vector2D windowSize(const PHLWINDOW& window) {
    if (!window)
        return {};

#if HYPR_RADIANT_HYPRLAND_STATE_API
    return window->size(Desktop::View::IGeometric::GEOMETRIC_GOAL);
#else
    return window->m_realSize->goal();
#endif
}

inline bool windowFullscreen(const PHLWINDOW& window) {
    if (!window)
        return false;

#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& controller = Fullscreen::controller();
    return controller && controller->isFullscreen(window);
#else
    return window->m_fullscreenState.internal != FSMODE_NONE || window->m_fullscreenState.client != FSMODE_NONE;
#endif
}

template <typename Callback>
inline CHyprSignalListener listenWindowDestroy(Callback callback) {
#if HYPR_RADIANT_HYPRLAND_STATE_API
    return Event::bus()->m_events.window.destroy.listen(
        std::function<void(const PHLWINDOWREF&)>{[callback = std::move(callback)](const PHLWINDOWREF& window) mutable {
            callback(window.lock());
        }});
#else
    return Event::bus()->m_events.window.destroy.listen(
        std::function<void(PHLWINDOW)>{[callback = std::move(callback)](PHLWINDOW window) mutable {
            callback(std::move(window));
        }});
#endif
}

inline const std::vector<PHLMONITOR>& monitors() {
    static const std::vector<PHLMONITOR> empty;

#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = State::monitorState();
    return state ? state->monitors() : empty;
#else
    return g_pCompositor ? g_pCompositor->m_monitors : empty;
#endif
}

inline std::vector<PHLWORKSPACE> workspaces() {
#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = State::workspaceState();
    return state ? state->workspacesCopy() : std::vector<PHLWORKSPACE>{};
#else
    return g_pCompositor ? g_pCompositor->getWorkspacesCopy() : std::vector<PHLWORKSPACE>{};
#endif
}

inline bool monitorExists(const PHLMONITOR& monitor) {
    if (!monitor)
        return false;

#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = State::monitorState();
    return state && state->contains(monitor);
#else
    return g_pCompositor && g_pCompositor->monitorExists(monitor);
#endif
}

// Radiant keys workspaces by a signed 64-bit id: positive for numbered workspaces, negative for
// special ones. Hyprland 0.57 no longer gives special workspaces a number at all (their id is an
// empty SWorkspaceSpecialID), so they get a stable synthetic negative id derived from their name.
// Radiant never activates or targets special workspaces by id; it only needs them distinct.
#if HYPR_RADIANT_HYPRLAND_0_57
inline std::int64_t specialWorkspaceId(const std::string& address) {
    return -1 - static_cast<std::int64_t>(std::hash<std::string>{}(address) % 1'000'000'000ULL);
}
#endif

inline std::int64_t workspaceId(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return -1;

#if HYPR_RADIANT_HYPRLAND_0_57
    const auto id = workspace->id();
    if (const auto* numbered = std::get_if<Workspace::SWorkspaceNumberedID>(&id))
        return static_cast<std::int64_t>(numbered->value);
    return specialWorkspaceId(workspace->addressableName());
#else
    return static_cast<std::int64_t>(workspace->m_id);
#endif
}

inline std::string workspaceName(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return "";

#if HYPR_RADIANT_HYPRLAND_0_57
    const auto& name = workspace->displayName();
    return name.empty() ? workspace->addressableName() : name;
#else
    return workspace->m_name;
#endif
}

inline bool workspaceSpecial(const PHLWORKSPACE& workspace) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return workspace && workspace->type() == Workspace::eWorkspaceType::SPECIAL;
#else
    return workspace && workspace->m_isSpecialWorkspace;
#endif
}

// A workspace that is going away: Hyprland keeps it alive briefly without a monitor.
inline bool workspaceInert(const PHLWORKSPACE& workspace) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return !workspace || !workspace->m_monitor;
#else
    return !workspace || workspace->inert();
#endif
}

inline std::uint64_t windowStableId(const PHLWINDOW& window) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return window ? window->metadata().stableID() : 0;
#else
    return window ? window->m_stableID : 0;
#endif
}

inline std::string windowTitle(const PHLWINDOW& window) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return window ? window->metadata().title() : "";
#else
    return window ? window->m_title : "";
#endif
}

inline std::string windowClass(const PHLWINDOW& window) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return window ? window->metadata().appID() : "";
#else
    return window ? window->m_class : "";
#endif
}

inline bool windowMapped(const PHLWINDOW& window) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return window && window->mapped();
#else
    return window && window->m_isMapped;
#endif
}

inline bool windowFloating(const PHLWINDOW& window) {
#if HYPR_RADIANT_HYPRLAND_0_57
    return window && window->isFloating();
#else
    return window && window->m_isFloating;
#endif
}

// A polite close, the same request a titlebar close button sends.
inline bool closeWindow(const PHLWINDOW& window) {
    if (!window)
        return false;

#if HYPR_RADIANT_HYPRLAND_0_57
    window->sendClose();
#else
    if (!g_pXWaylandManager)
        return false;
    g_pXWaylandManager->sendCloseWindow(window);
#endif
    return true;
}

inline PHLWORKSPACE workspaceById(std::int64_t id) {
#if HYPR_RADIANT_HYPRLAND_0_57
    const auto& state = State::workspaceState();
    if (!state)
        return nullptr;
    if (id > 0 && id <= UINT32_MAX)
        return state->query().numbered(Workspace::SWorkspaceNumberedID{static_cast<Workspace::WorkspaceIDContainer>(id)}).run();
    for (const auto& workspace : state->workspacesCopy()) {
        if (workspaceId(workspace) == id)
            return workspace;
    }
    return nullptr;
#elif HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = State::workspaceState();
    return state ? state->query().id(static_cast<WORKSPACEID>(id)).run() : nullptr;
#else
    return g_pCompositor ? g_pCompositor->getWorkspaceByID(static_cast<WORKSPACEID>(id)) : nullptr;
#endif
}

// Only numbered workspaces can be created by id.
inline PHLWORKSPACE createWorkspace(std::int64_t id, std::int64_t monitorId) {
    if (id <= 0 || monitorId < 0)
        return nullptr;

#if HYPR_RADIANT_HYPRLAND_0_57
    const auto& state    = State::workspaceState();
    const auto& monitors = State::monitorState();
    if (!state || !monitors || id > UINT32_MAX)
        return nullptr;
    const auto monitor = monitors->query().id(static_cast<MONITORID>(monitorId)).run();
    if (!monitor)
        return nullptr;
    return state->createNumbered(Workspace::SWorkspaceNumberedID{static_cast<Workspace::WorkspaceIDContainer>(id)}, monitor);
#elif HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = State::workspaceState();
    return state ? state->create(static_cast<WORKSPACEID>(id), static_cast<MONITORID>(monitorId)) : nullptr;
#else
    return g_pCompositor ? g_pCompositor->createNewWorkspace(static_cast<WORKSPACEID>(id), static_cast<MONITORID>(monitorId)) : nullptr;
#endif
}

inline bool moveWindowToWorkspace(const PHLWINDOW& window, const PHLWORKSPACE& workspace) {
    if (!window || !workspace)
        return false;

#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& controller = Desktop::globalWindowController();
    if (!controller)
        return false;
    controller->moveWindowToWorkspace(window, workspace);
#else
    if (!g_pCompositor)
        return false;
    g_pCompositor->moveWindowToWorkspaceSafe(window, workspace);
#endif

    return true;
}

inline PHLMONITOR monitorFromCursor() {
#if HYPR_RADIANT_HYPRLAND_STATE_API
    const auto& state = State::monitorState();
    if (!state || !g_pInputManager)
        return nullptr;
    return state->query().vec(g_pInputManager->getMouseCoordsInternal()).run();
#else
    return g_pCompositor ? g_pCompositor->getMonitorFromCursor() : nullptr;
#endif
}

inline void scheduleFrame(const PHLMONITOR& monitor) {
    if (!monitor)
        return;

#if HYPR_RADIANT_HYPRLAND_STATE_API
    monitor->scheduleFrame();
#else
    if (g_pCompositor)
        g_pCompositor->scheduleFrameForMonitor(monitor);
#endif
}

} // namespace hypr_radiant::HyprlandCompat

#undef HYPR_RADIANT_HYPRLAND_STATE_API
