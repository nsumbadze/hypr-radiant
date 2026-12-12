#include <hypr-radiant/render/ShellStyle.hpp>

#include <algorithm>
#include <cmath>

namespace hypr_radiant {

RadiantRgba shellMix(const RadiantRgba& from, const RadiantRgba& to, float amount) {
    const auto mix = std::clamp(amount, 0.0F, 1.0F);
    return {
        .red   = std::lerp(from.red, to.red, mix),
        .green = std::lerp(from.green, to.green, mix),
        .blue  = std::lerp(from.blue, to.blue, mix),
        .alpha = 1.0F,
    };
}

RadiantRgba shellDarker(const RadiantRgba& foreground, const RadiantRgba& background, float factor) {
    const auto divisor = std::max(1.0F, factor);
    if (relativeLuminance(background) > 0.5F) {
        auto quieter  = shellMix(foreground, background, 1.0F - 1.0F / divisor);
        quieter.alpha = foreground.alpha;
        return quieter;
    }
    return {
        .red   = foreground.red / divisor,
        .green = foreground.green / divisor,
        .blue  = foreground.blue / divisor,
        .alpha = foreground.alpha,
    };
}

RadiantRgba shellTileFill(const RadiantRgba& background, const RadiantRgba& foreground, ShellTileState state) {
    switch (state) {
    case ShellTileState::Empty:
        return shellMix(background, foreground, 0.035F);
    case ShellTileState::Idle:
        return shellMix(background, foreground, 0.07F);
    case ShellTileState::Hover:
        return shellMix(background, foreground, 0.12F);
    case ShellTileState::Selected:
        return shellMix(background, foreground, 0.15F);
    }
    return shellMix(background, foreground, 0.07F);
}

ShellType shellTypeScale(int fontBaseSize) {
    const auto base = static_cast<double>(std::clamp(fontBaseSize, 8, 24));
    // The shell sizes text in pixels as a multiple of the base size; the renderer takes points.
    const auto points = [base](double multiplier) {
        const auto pixels = std::max(1.0, std::round(base * multiplier));
        return std::max(6, static_cast<int>(std::round(pixels * 0.75)));
    };
    return {
        .caption  = points(0.833),
        .small    = points(0.917),
        .body     = points(1.0),
        .subtitle = points(1.083),
        .title    = points(1.167),
        .heading  = points(1.333),
        .display  = points(2.0),
    };
}

} // namespace hypr_radiant
