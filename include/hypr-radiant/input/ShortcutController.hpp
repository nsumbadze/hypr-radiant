#pragma once

#include <hyprland/src/helpers/memory/Memory.hpp>
#include <hyprland/src/helpers/signal/Signal.hpp>
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/keybinds/Manager.hpp>
#else
#include <hyprland/src/managers/KeybindManager.hpp>
#endif

#include <functional>

namespace hypr_radiant {

class ShortcutController {
  public:
    using EnabledFn = std::function<bool()>;
    // Hyprland 0.57 binds hold a callback instead of a dispatcher name, so the controller needs
    // the action itself; older releases route through the radiant:toggle dispatcher instead.
    using ActionFn = std::function<void()>;

    void install(EnabledFn enabled, ActionFn action);
    void uninstall();

  private:
    void installBinding();
    void removeBinding();

    EnabledFn          m_enabled;
    ActionFn           m_action;
#if HYPR_RADIANT_HYPRLAND_0_57
    Keybinds::PBind    m_binding;
#else
    SP<SKeybind>       m_binding;
#endif
    CHyprSignalListener m_preReloadListener;
    CHyprSignalListener m_reloadedListener;
};

} // namespace hypr_radiant
