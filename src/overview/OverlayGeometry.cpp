#include <hypr-radiant/overview/OverlayGeometry.hpp>

#include <hypr-radiant/overview/StageTransform.hpp>

#include <algorithm>
#include <cmath>

namespace hypr_radiant {

HintLayout layoutHints(std::span<const double> widths, double available, double gap, double lineHeight) {
    HintLayout layout;
    for (std::size_t first = 0; first < widths.size();) {
        auto end = first + 1;
        double width = widths[first];
        while (end < widths.size() && width + gap + widths[end] <= available)
            width += gap + widths[end++];
        layout.width = std::max(layout.width, width);
        double x = -width / 2.0;
        for (; first < end; ++first) {
            layout.positions.push_back({x, layout.height});
            x += widths[first] + gap;
        }
        layout.height += lineHeight;
    }
    for (auto& point : layout.positions)
        point.x += layout.width / 2.0;
    return layout;
}

double centered(double available, double size) {
    return std::max(0.0, (available - size) / 2.0);
}

bool contains(const LayoutRect& rect, double x, double y) {
    return rect.width > 0.0 && rect.height > 0.0 && x >= rect.x && y >= rect.y && x < rect.x + rect.width && y < rect.y + rect.height;
}

bool intersects(const LayoutRect& lhs, const LayoutRect& rhs) {
    return lhs.width > 0.0 && lhs.height > 0.0 && rhs.width > 0.0 && rhs.height > 0.0 && lhs.x < rhs.x + rhs.width &&
        lhs.x + lhs.width > rhs.x && lhs.y < rhs.y + rhs.height && lhs.y + lhs.height > rhs.y;
}

LayoutRect scaledAroundCenter(const LayoutRect& rect, double scale, double offsetY) {
    const auto width  = rect.width * scale;
    const auto height = rect.height * scale;
    return {
        .x      = rect.x - (width - rect.width) / 2.0,
        .y      = rect.y - (height - rect.height) / 2.0 + offsetY,
        .width  = width,
        .height = height,
    };
}

LayoutRect windowDismissalRect(const LayoutRect& rect, double progress) {
    const auto clamped = std::clamp(progress, 0.0, 1.0);
    return scaledAroundCenter(rect, std::lerp(0.84, 1.0, clamped), 5.0 * (1.0 - clamped));
}

LayoutRect interpolatedRect(const LayoutRect& from, const LayoutRect& to, double progress) {
    return {
        .x      = std::lerp(from.x, to.x, progress),
        .y      = std::lerp(from.y, to.y, progress),
        .width  = std::lerp(from.width, to.width, progress),
        .height = std::lerp(from.height, to.height, progress),
    };
}

LayoutRect remapRect(const LayoutRect& child, const LayoutRect& source, const LayoutRect& target) {
    if (source.width <= 0.0 || source.height <= 0.0)
        return child;

    return {
        .x      = target.x + (child.x - source.x) * target.width / source.width,
        .y      = target.y + (child.y - source.y) * target.height / source.height,
        .width  = child.width * target.width / source.width,
        .height = child.height * target.height / source.height,
    };
}

LayoutRect dragCardRect(const LayoutRect& source, RadiantPoint pointer, double progress) {
    // Clamped so a card picked up from a dense wall is still readable and one picked up from a
    // full-screen stage window does not follow the pointer as a wall of its own.
    const auto width  = std::clamp(source.width * 0.58, 180.0, 320.0);
    const auto aspect = source.height > 0.0 ? source.width / source.height : 16.0 / 9.0;
    const auto height = std::clamp(width / std::max(0.2, aspect), 100.0, 220.0);
    const LayoutRect lifted{
        .x      = pointer.x - width / 2.0,
        .y      = pointer.y - height / 2.0,
        .width  = width,
        .height = height,
    };

    return interpolatedRect(source, lifted, std::clamp(progress, 0.0, 1.0));
}

LayoutRect dragLandingRect(const LayoutRect& card, const LayoutRect& workspace) {
    if (card.width <= 0.0 || card.height <= 0.0 || workspace.width <= 0.0 || workspace.height <= 0.0)
        return card;

    // Never grows the card: landing is a settling motion, and a card that swelled into the
    // destination would read as the drop being undone.
    constexpr auto landingFill = 0.46;
    const auto     scale        = std::min({1.0, workspace.width * landingFill / card.width, workspace.height * landingFill / card.height});
    const auto     width        = card.width * scale;
    const auto     height       = card.height * scale;

    return {
        .x      = workspace.x + (workspace.width - width) / 2.0,
        .y      = workspace.y + (workspace.height - height) / 2.0,
        .width  = width,
        .height = height,
    };
}

LayoutRect signalSweepRect(const LayoutRect& card, double progress) {
    if (card.width <= 0.0 || card.height <= 0.0)
        return {};

    const auto inset     = std::min({12.0, card.width * 0.08, card.height * 0.08});
    const auto thickness = std::clamp(card.height * 0.018, 1.0, 3.0);
    const auto travel    = std::max(0.0, card.height - inset * 2.0 - thickness);
    return {
        .x      = card.x + inset,
        .y      = card.y + inset + travel * std::clamp(progress, 0.0, 1.0),
        .width  = std::max(0.0, card.width - inset * 2.0),
        .height = thickness,
    };
}

double stageRailEntranceOffset(const WorkspaceWallFrame& frame, double shelfProgress) {
    constexpr auto clearance = 14.0;
    return -(1.0 - std::clamp(shelfProgress, 0.0, 1.0)) *
        (frame.rail.bounds.y + frame.rail.bounds.height + clearance);
}

LayoutRect collapsedStageBounds(const WorkspaceWallFrame& frame) {
    const auto bottom     = frame.stage.bounds.y + frame.stage.bounds.height;
    const auto collapsedY = std::min(bottom, frame.rail.bounds.y + 70.0);
    const auto sideInset  = std::min(24.0, frame.bounds.width * 0.025);
    return {
        .x      = sideInset,
        .y      = collapsedY,
        .width  = std::max(0.0, frame.bounds.width - sideInset * 2.0),
        .height = std::max(0.0, bottom - collapsedY),
    };
}

RadiantPoint mapDisplayedStagePoint(const WorkspaceWallFrame& frame, RadiantPoint point, bool shelfVisible) {
    if (shelfVisible)
        return point;

    const auto displayed = collapsedStageBounds(frame);
    return mapStagePointToSource(frame.stage.bounds, displayed, point).value_or(point);
}

} // namespace hypr_radiant
