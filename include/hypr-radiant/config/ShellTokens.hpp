#pragma once

#include <hypr-radiant/config/Color.hpp>
#include <hypr-radiant/config/OmarchyPalette.hpp>

#include <string_view>

namespace hypr_radiant {

/// The subset of the Omarchy shell's design tokens the Omarchy appearance draws with.
///
/// The shell (Quickshell) reads these from the active theme's `shell.toml`; reading the same file
/// keeps the overview in step with a theme that restyles its panels. Every default is the shell's
/// own fallback, so a theme without a `shell.toml` still looks like stock Omarchy.
struct ShellTokens {
    // [controls]: state layers, drawn as the foreground colour at these alphas.
    float normalFill   = 0.04F;
    float normalBorder = 0.40F;
    int   normalBorderWidth = 1;
    float hoverFill    = 0.08F;
    float hoverBorder  = 0.25F;
    int   hoverBorderWidth  = 1;
    float selectedFill = 0.18F;
    float pressedFill  = 0.22F;

    // [popups]: the card every bar panel drops down in.
    RadiantRgba popupBackground;
    RadiantRgba popupBorder;
    int         popupBorderWidth = 2;

    // [tooltip]: used for the key hints.
    RadiantRgba tooltipBackground;
    RadiantRgba tooltipBorder;

    // [menu]: the launcher-style list the search panel follows.
    RadiantRgba menuBackground;
    RadiantRgba menuBorder;
    RadiantRgba menuSelectedText;
    float       menuSelectedFill = 0.08F;
    float       scrimAlpha       = 0.5F;

    // [image-picker]: how a chosen preview is told apart from the rest.
    RadiantRgba selectedPreviewBorder;
    RadiantRgba unselectedPreviewBorder;

    // [font] and [spacing].
    int   fontBaseSize = 12;
    float spacingScale = 1.0F;

    /// True when a `shell.toml` supplied at least one value.
    bool loaded = false;
};

/// The shell's fallbacks for a palette: every surface is the theme background, the panel border
/// is the accent and the menu border the foreground.
[[nodiscard]] ShellTokens defaultShellTokens(const OmarchyPalette& palette);

/// Parses a `shell.toml` payload over the defaults for `palette`. Values may be colours, numbers,
/// references to another key (`"hyprland.active-border"`) or a gradient, whose first stop is used.
[[nodiscard]] ShellTokens parseShellTokens(std::string_view contents, const OmarchyPalette& palette);

/// Tokens for the active theme, or for a named installed theme when `themeSlug` is set. A named
/// theme that ships no `shell.toml` gets the defaults for its own palette, never the desktop's.
[[nodiscard]] ShellTokens loadShellTokens(std::string_view themeSlug, const OmarchyPalette& palette);

} // namespace hypr_radiant
