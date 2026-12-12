#pragma once

#include <hypr-radiant/RadiantState.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace hypr_radiant {

struct LayoutRect {
    double x      = 0.0;
    double y      = 0.0;
    double width  = 0.0;
    double height = 0.0;
};

struct WindowCard {
    std::uint64_t stableId    = 0;
    std::int64_t  workspaceId = -1;
    LayoutRect    rect;
    std::string   label;
    std::string   appClass;
    bool          floating    = false;
    bool          fullscreen  = false;
    bool          appGroupStart = false;
};

enum class OverviewMode {
    Spatial,
    Grouped,
    Deck,
    AppExpose,
};

struct WorkspaceCard {
    std::int64_t            workspaceId = -1;
    /// What the card is numbered as on screen: the slot in the monitor's block, or the ID.
    std::int64_t            number      = -1;
    std::string             name;
    LayoutRect              rect;
    std::vector<WindowCard> windows;
    bool                    active      = false;
    bool                    empty       = true;
    bool                    createTarget = false;
};

struct WorkspaceRail {
    LayoutRect bounds;
    bool       overflowLeft  = false;
    bool       overflowRight = false;
};

struct WorkspaceStage {
    std::int64_t              workspaceId = -1;
    std::int64_t              number      = -1;
    std::string               name;
    LayoutRect                bounds;
    std::vector<WindowCard>   windows;
    bool                      empty = true;
};

struct WorkspaceWallFrame {
    std::int64_t               monitorId = -1;
    LayoutRect                 bounds;
    std::vector<WorkspaceCard> workspaces;
    WorkspaceRail  rail;
    WorkspaceStage stage;
    bool                       focusedStage = false;
    bool                       carousel     = false;
    bool                       ribbon       = false;
    std::int64_t               previewWorkspaceId = -1;
};

struct WorkspaceWallOptions {
    int    minimumWorkspaceSlots = 6;
    double outerPadding          = 112.0;
    double cardGap               = 24.0;
    double windowGap             = 10.0;
    double windowInset           = 22.0;
    bool   focusedStage          = false;
    bool   carousel              = false;
    bool   ribbon                = false;
    std::int64_t previewWorkspaceId = -1;
    OverviewMode mode = OverviewMode::Spatial;
    std::string  applicationFilter;
    /// Room reserved inside the Stage shelf above and below its workspace cards, for an
    /// appearance that gives the shelf a heading or a footer. Zero leaves the shelf as it was.
    double railHeaderHeight = 0.0;
    double railFooterHeight = 0.0;
};

[[nodiscard]] WorkspaceWallOptions scaledSpacing(WorkspaceWallOptions options, double multiplier);

class WorkspaceWallLayout {
  public:
    [[nodiscard]] WorkspaceWallFrame compute(
        const RadiantState& state,
        const MonitorSnapshot& monitor,
        const RadiantSize& renderSize,
        const WorkspaceWallOptions& options = {}) const;
};

} // namespace hypr_radiant
