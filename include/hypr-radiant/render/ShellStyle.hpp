#pragma once

#include <hypr-radiant/config/Color.hpp>

namespace hypr_radiant {

/// Colour and type rules of the Omarchy shell (`/usr/share/omarchy/shell`), restated as plain
/// functions so the Omarchy appearance can follow them and tests can pin them down.

/// Per-channel blend from `from` to `to`, always opaque: how the shell makes its row fills.
[[nodiscard]] RadiantRgba shellMix(const RadiantRgba& from, const RadiantRgba& to, float amount);

/// Secondary text. The shell divides the foreground by a fixed factor (`Qt.darker`): 1.4 for
/// section headers, 1.55 for meta lines, 2.1 for the faintest labels. That only reads as quieter on
/// a dark theme, so on a light one the same step is taken toward the background instead.
[[nodiscard]] RadiantRgba shellDarker(const RadiantRgba& foreground, const RadiantRgba& background, float factor);

inline constexpr float SHELL_MUTED_FACTOR   = 1.4F;
inline constexpr float SHELL_DIM_FACTOR     = 1.55F;
inline constexpr float SHELL_FAINTER_FACTOR = 2.1F;

enum class ShellTileState {
    Empty,
    Idle,
    Hover,
    Selected,
};

/// Opaque fill of a row tile, the way the World Clock panel fills a city row: the panel
/// background stepped toward the foreground, further for hover and for the picked row.
[[nodiscard]] RadiantRgba shellTileFill(const RadiantRgba& background, const RadiantRgba& foreground, ShellTileState state);

/// The shell's type scale in points, for a `[font] base-size` given in pixels.
struct ShellType {
    int caption  = 8;
    int small    = 8;
    int body     = 9;
    int subtitle = 10;
    int title    = 11;
    int heading  = 12;
    int display  = 18;
};

[[nodiscard]] ShellType shellTypeScale(int fontBaseSize);

/// Room the Omarchy appearance adds inside the workspace shelf: a two-line heading above the
/// cards and a slot track below them.
inline constexpr double SHELL_SHELF_HEADER_HEIGHT = 52.0;
inline constexpr double SHELL_SHELF_FOOTER_HEIGHT = 22.0;

inline constexpr int SHELL_WEIGHT_REGULAR  = 400;
inline constexpr int SHELL_WEIGHT_MEDIUM   = 500;
inline constexpr int SHELL_WEIGHT_DEMIBOLD = 600;
inline constexpr int SHELL_WEIGHT_BOLD     = 700;

} // namespace hypr_radiant
