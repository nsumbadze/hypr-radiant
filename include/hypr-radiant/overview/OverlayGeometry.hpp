#pragma once

#include <hypr-radiant/RadiantState.hpp>
#include <span>
#include <hypr-radiant/overview/WorkspaceWallLayout.hpp>

namespace hypr_radiant {

struct HintLayout {
    double width = 0;
    double height = 0;
    std::vector<RadiantPoint> positions;
};

// Wrap whole key/action pairs and center each line in the dock.
[[nodiscard]] HintLayout layoutHints(std::span<const double> widths, double available, double gap, double lineHeight);

/// Largest offset that still keeps `size` centred in `available`, never negative.
[[nodiscard]] double centered(double available, double size);

/// Half-open point-in-rect test; false for zero-area rects.
[[nodiscard]] bool contains(const LayoutRect& rect, double x, double y);

/// Whether two rects overlap; false if either is zero-area.
[[nodiscard]] bool intersects(const LayoutRect& lhs, const LayoutRect& rhs);

/// Scales a rect about its own centre, optionally nudged down by `offsetY`.
[[nodiscard]] LayoutRect scaledAroundCenter(const LayoutRect& rect, double scale, double offsetY = 0.0);

/// Shrinks a closing window toward its centre while letting it settle slightly downward.
/// `progress` is 1 for the untouched card and 0 for the fully dismissed card.
[[nodiscard]] LayoutRect windowDismissalRect(const LayoutRect& rect, double progress);

/// Per-component linear interpolation between two rects.
[[nodiscard]] LayoutRect interpolatedRect(const LayoutRect& from, const LayoutRect& to, double progress);

/// Maps `child` from the `source` box into the `target` box, stretching independently per axis.
/// Returns `child` unchanged when `source` has no area.
[[nodiscard]] LayoutRect remapRect(const LayoutRect& child, const LayoutRect& source, const LayoutRect& target);

/// Card that trails the pointer while a window is being dragged. `progress` 0 leaves it sitting in
/// the slot it was picked up from and 1 has it fully lifted and centred on `pointer`, so the
/// pick-up can be animated instead of the card teleporting under the cursor.
[[nodiscard]] LayoutRect dragCardRect(const LayoutRect& source, RadiantPoint pointer, double progress);

/// Where a dropped card comes to rest inside the workspace card it was released over: centred and
/// scaled to fit, so the release reads as the window landing somewhere rather than blinking out.
[[nodiscard]] LayoutRect dragLandingRect(const LayoutRect& card, const LayoutRect& workspace);

/// Horizontal scan line used by the selection and drop-target signal animation. It travels inside
/// the card rather than touching its rounded edge, and clamps progress so interrupted timelines
/// cannot draw outside the destination.
[[nodiscard]] LayoutRect signalSweepRect(const LayoutRect& card, double progress);

/// Vertical offset of the workspace rail while the Stage shelf reveals. At zero the rail is fully
/// above the monitor; at one it is at its layout position. Rendering and hit-testing share this so
/// an off-screen card can never receive pointer input.
[[nodiscard]] double stageRailEntranceOffset(const WorkspaceWallFrame& frame, double shelfProgress);

/// The shrunken stage rectangle shown while the workspace shelf is retracted.
[[nodiscard]] LayoutRect collapsedStageBounds(const WorkspaceWallFrame& frame);

/// Maps a pointer position on the displayed (possibly collapsed) stage back to the source stage
/// coordinates the hit test expects. A visible shelf means no collapse, so the point passes through.
[[nodiscard]] RadiantPoint mapDisplayedStagePoint(const WorkspaceWallFrame& frame, RadiantPoint point, bool shelfVisible);

} // namespace hypr_radiant
