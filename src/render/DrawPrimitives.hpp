#pragma once

// Drawing helpers shared by the overlay renderer's translation units. Private to src/render: they
// reach straight into Hyprland's render pass and are not part of the plugin's own interfaces.

#include <hypr-radiant/HyprlandCompat.hpp>
#include "RenderPass.hpp"
#include <hypr-radiant/overview/OverlayGeometry.hpp>
#include <hypr-radiant/overview/WorkspaceWallLayout.hpp>
#include <hypr-radiant/render/ChromeStyle.hpp>

#include <hyprland/src/Compositor.hpp>
#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/desktop/view/window/Window.hpp>
#else
#include <hyprland/src/desktop/view/Window.hpp>
#endif
#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/BorderPassElement.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace hypr_radiant {

inline double easedProgress(double value) {
    const auto clamped = std::clamp(value, 0.0, 1.0);
    return clamped * clamped * (3.0 - 2.0 * clamped);
}

inline CBox boxFor(const LayoutRect& rect) {
    return CBox{std::round(rect.x), std::round(rect.y), std::round(rect.width), std::round(rect.height)};
}

inline CBox insetBox(const CBox& box, double amount) {
    return CBox{
        box.x + amount,
        box.y + amount,
        std::max(0.0, box.w - amount * 2.0),
        std::max(0.0, box.h - amount * 2.0),
    };
}

inline void drawRect(const CBox& box, CHyprColor color, const CRegion& damage, int round = 0, bool blur = false) {
    if (!RenderPass::available() || box.w <= 0.0 || box.h <= 0.0)
        return;

    (void)damage;

    CRectPassElement::SRectData data;
    data.box   = box;
    data.color = color;
    data.round = round;
    data.blur  = blur;
    data.blurA = color.a;

    RenderPass::add(makeUnique<CRectPassElement>(data));
}

// Single-stop border. Folds in the g_pHyprRenderer guard that four of the seven old call sites were
// missing, so a border can never be the thing that dereferences a null renderer.
inline void drawBorder(const CBox& box, CHyprColor color, int round, int borderSize) {
    if (!RenderPass::available() || box.w <= 0.0 || box.h <= 0.0 || borderSize <= 0)
        return;

    CBorderPassElement::SBorderData border;
    border.box        = box;
    border.grad1      = Config::CGradientValueData{color};
    border.a          = static_cast<float>(color.a);
    border.round      = round;
    border.borderSize = borderSize;
    RenderPass::add(makeUnique<CBorderPassElement>(border));
}

// Two-stop gradient border at an angle — Hyprland's own border idiom, used by the dock rim.
inline void drawBorder(const CBox& box, CHyprColor from, CHyprColor to, float angle, float alpha, int round, int borderSize) {
    if (!RenderPass::available() || box.w <= 0.0 || box.h <= 0.0 || borderSize <= 0)
        return;

    CBorderPassElement::SBorderData border;
    border.box        = box;
    border.grad1      = Config::CGradientValueData{std::vector<CHyprColor>{from, to}, angle};
    border.a          = alpha;
    border.round      = round;
    border.borderSize = borderSize;
    RenderPass::add(makeUnique<CBorderPassElement>(border));
}

inline void drawBorder(const CBox& box, const BorderGradient& gradient, float alpha, int round, int borderSize) {
    if (!RenderPass::available() || box.w <= 0.0 || box.h <= 0.0 || borderSize <= 0 || gradient.stops.empty())
        return;

    std::vector<CHyprColor> colors;
    colors.reserve(gradient.stops.size());
    for (const auto& stop : gradient.stops)
        colors.emplace_back(stop.red, stop.green, stop.blue, stop.alpha);

    CBorderPassElement::SBorderData border;
    border.box        = box;
    border.grad1      = Config::CGradientValueData{std::move(colors), gradient.angle};
    border.a          = alpha;
    border.round      = round;
    border.borderSize = borderSize;
    RenderPass::add(makeUnique<CBorderPassElement>(border));
}

inline CHyprColor withAlpha(CHyprColor color, double multiplier) {
    color.a *= multiplier;
    return color;
}

inline CHyprColor tintedSurface(CHyprColor surface, CHyprColor tint, double amount) {
    const auto mix = static_cast<float>(std::clamp(amount, 0.0, 1.0));
    surface.r = std::lerp(surface.r, tint.r, mix);
    surface.g = std::lerp(surface.g, tint.g, mix);
    surface.b = std::lerp(surface.b, tint.b, mix);
    return surface;
}

inline PHLWINDOW findLiveWindow(std::uint64_t stableId) {
    if (!g_pCompositor)
        return nullptr;

    const auto& windows = HyprlandCompat::windows();
    const auto it = std::ranges::find_if(windows,
        [stableId](const PHLWINDOW& window) { return HyprlandCompat::windowStableId(window) == stableId && HyprlandCompat::windowMapped(window); });
    return it == windows.end() ? nullptr : *it;
}

} // namespace hypr_radiant
