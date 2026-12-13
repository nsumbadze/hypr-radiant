#include <hypr-radiant/RadiantState.hpp>
#include <hypr-radiant/overview/MonitorWorkspaces.hpp>
#include <hypr-radiant/overview/SearchPanelGeometry.hpp>
#include <hypr-radiant/overview/WorkspaceWallLayout.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

using namespace hypr_radiant;

namespace {

RadiantState sampleState() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 2, .activeWorkspaceName = "2"});
    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 1});
    state.workspaces.push_back({.id = 2, .name = "2", .monitorId = 1});
    state.windows.push_back({
        .stableId = 10,
        .title = "Editor",
        .className = "Code",
        .geometry = {.position = {.x = 120, .y = 90}, .size = {.width = 900, .height = 760}},
        .workspaceId = 2,
        .monitorId = 1,
        .mapped = true,
    });
    return state;
}

WorkspaceWallOptions stageOptions() {
    return WorkspaceWallOptions{
        .outerPadding = 48.0,
        .cardGap      = 20.0,
        .windowGap    = 8.0,
        .windowInset  = 16.0,
        .focusedStage = true,
    };
}

// Two monitors the way Omarchy 4.5 sets them up: DP-1 owns block 0 (workspaces 1-10) and HDMI-A-2
// owns block 1 (11-20), each showing its own as 1-10.
RadiantState blockState() {
    RadiantState state;
    state.monitors.push_back({.id = 0, .name = "DP-1", .geometry = {.size = {.width = 2560, .height = 1440}},
        .activeWorkspaceId = 3, .activeWorkspaceName = "3", .workspaceBlock = 0});
    state.monitors.push_back({.id = 1, .name = "HDMI-A-2", .geometry = {.size = {.width = 2560, .height = 1440}},
        .activeWorkspaceId = 11, .activeWorkspaceName = "11", .workspaceBlock = 1});
    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 0});
    state.workspaces.push_back({.id = 3, .name = "3", .monitorId = 0});
    state.workspaces.push_back({.id = 11, .name = "11", .monitorId = 1});
    return state;
}

std::vector<std::int64_t> workspaceIds(const WorkspaceWallFrame& frame) {
    std::vector<std::int64_t> ids;
    ids.reserve(frame.workspaces.size());
    for (const auto& workspace : frame.workspaces)
        ids.push_back(workspace.workspaceId);
    return ids;
}

void monitorWorkspaceBlocksAreParsedFromOmarchyState() {
    const auto blocks = parseMonitorWorkspaceBlocks("0\tDP-1\tDell Inc. DELL S2722DGM 2LP92P3\n1\tHDMI-A-2\tDell Inc. DELL S2722DGM 90K92P3\n"
                                                "2\t\tUnplugged Monitor\nnot a row\nx\tDP-9\tBad block\n");
    assert(blocks.size() == 2);
    assert(blocks.at("DP-1") == 0);
    assert(blocks.at("HDMI-A-2") == 1);

    assert(blockOfWorkspace(10) == 0 && blockOfWorkspace(11) == 1);
    assert(slotOfWorkspace(11) == 1 && slotOfWorkspace(20) == 10);
    assert(workspaceNumber(11, 1) == 1 && workspaceNumber(11, -1) == 11);
    assert(workspaceForNumber(3, 1) == 13 && workspaceForNumber(3, -1) == 3);
}

void blockMonitorOffersOnlyItsOwnSlots() {
    const auto state = blockState();

    // The second monitor used to be offered 2 and 4-10, the first monitor's slots, and a create
    // target of 12 only by accident of 11 being the highest ID anywhere.
    const auto second = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), {.width = 2560, .height = 1440}, stageOptions());
    assert((workspaceIds(second) == std::vector<std::int64_t>{11, 12}));
    assert(second.workspaces.at(0).number == 1 && second.workspaces.at(0).active);
    assert(second.workspaces.at(1).number == 2 && second.workspaces.at(1).createTarget);
    assert(second.stage.workspaceId == 11 && second.stage.number == 1);

    // The first monitor keeps the hole at 2 reachable and creates 4, inside its own block, rather
    // than 12, which belongs to the other monitor.
    const auto first = WorkspaceWallLayout{}.compute(state, state.monitors.at(0), {.width = 2560, .height = 1440}, stageOptions());
    assert((workspaceIds(first) == std::vector<std::int64_t>{1, 2, 3, 4}));
    assert(first.workspaces.back().createTarget);
}

void blockMonitorListsGuestsAfterItsOwnAndStopsWhenFull() {
    auto state = blockState();
    // Workspace 25 belongs to an unplugged monitor's block and landed on DP-1.
    state.workspaces.push_back({.id = 25, .name = "25", .monitorId = 0});
    const auto guest = WorkspaceWallLayout{}.compute(state, state.monitors.at(0), {.width = 2560, .height = 1440}, stageOptions());
    assert((workspaceIds(guest) == std::vector<std::int64_t>{1, 2, 3, 25, 4}));
    assert(guest.workspaces.at(3).number == 5);

    for (std::int64_t id = 12; id <= 20; ++id)
        state.workspaces.push_back({.id = id, .name = std::to_string(id), .monitorId = 1});
    const auto full = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), {.width = 2560, .height = 1440}, stageOptions());
    assert(full.workspaces.size() == 10);
    assert(std::ranges::none_of(full.workspaces, &WorkspaceCard::createTarget));
}

void blockMonitorShapesEveryWorkspaceView() {
    const auto state = blockState();

    auto carousel     = stageOptions();
    carousel.focusedStage = false;
    carousel.carousel     = true;
    const auto strip = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), {.width = 2560, .height = 1440}, carousel);
    assert((workspaceIds(strip) == std::vector<std::int64_t>{11, 12}));
    assert(strip.workspaces.back().createTarget);

    // The wall pads to its minimum slot count inside the block instead of counting from 1.
    const auto wall = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), {.width = 2560, .height = 1440});
    assert((workspaceIds(wall) == std::vector<std::int64_t>{11, 12, 13, 14, 15, 16}));
    assert(wall.workspaces.front().number == 1 && wall.workspaces.back().number == 6);
}

void shelfHeadingAndFooterMakeRoomWithoutMovingAnythingElse() {
    const auto state = blockState();
    const RadiantSize size{.width = 2560, .height = 1440};
    const auto plain = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), size, stageOptions());

    auto options = stageOptions();
    options.railHeaderHeight = 44.0;
    options.railFooterHeight = 22.0;
    const auto roomy = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), size, options);

    // The shelf grows by exactly the reserved room, the cards drop below the heading and the
    // stage gives up the same height from its top edge.
    assert(roomy.rail.bounds.y == plain.rail.bounds.y);
    assert(roomy.rail.bounds.height == plain.rail.bounds.height + 66.0);
    assert(roomy.workspaces.size() == plain.workspaces.size());
    for (std::size_t index = 0; index < roomy.workspaces.size(); ++index) {
        assert(roomy.workspaces[index].rect.y == plain.workspaces[index].rect.y + 44.0);
        assert(roomy.workspaces[index].rect.x == plain.workspaces[index].rect.x);
        assert(roomy.workspaces[index].rect.height == plain.workspaces[index].rect.height);
    }
    assert(roomy.stage.bounds.y == plain.stage.bounds.y + 66.0);
    assert(roomy.stage.bounds.height == plain.stage.bounds.height - 66.0);
    assert(roomy.stage.bounds.y + roomy.stage.bounds.height == plain.stage.bounds.y + plain.stage.bounds.height);
    const auto& lastCard = roomy.workspaces.back().rect;
    assert(lastCard.y + lastCard.height + 22.0 < roomy.rail.bounds.y + roomy.rail.bounds.height);
}

void gridLayoutFillsMinimumSlots() {
    const auto state = sampleState();
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080});

    assert(frame.monitorId == 1);
    assert(frame.workspaces.size() == 6);
    assert(frame.workspaces.at(1).workspaceId == 2);
    assert(frame.workspaces.at(1).active);
    assert(frame.workspaces.at(1).windows.size() == 1);
    assert(frame.workspaces.at(1).windows.front().label == "Editor");
}

void polishedDefaultsLeaveBreathingRoom() {
    const auto state = sampleState();
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080});

    assert(frame.workspaces.front().rect.x >= 100.0);
    assert(frame.workspaces.front().rect.y >= 100.0);
    assert(std::abs(frame.workspaces.front().rect.width / frame.workspaces.front().rect.height - 1920.0 / 1080.0) < 0.01);
    assert(frame.workspaces.at(1).windows.size() == 1);
    assert(frame.workspaces.at(1).windows.front().rect.x > frame.workspaces.at(1).rect.x + 20.0);
    // The title rail owns the top of the card; live previews begin below it instead of rendering
    // behind the workspace label.
    assert(frame.workspaces.at(1).windows.front().rect.y > frame.workspaces.at(1).rect.y + 48.0);
}

void focusedStageUsesRealWorkspacesPlusEmptyNext() {
    const auto state = sampleState();
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame.workspaces.size() == 3);
    assert(frame.workspaces.at(0).workspaceId == 1);
    assert(frame.workspaces.at(1).workspaceId == 2);
    assert(frame.workspaces.at(2).workspaceId == 3);
    assert(frame.workspaces.at(2).createTarget);
    assert(frame.workspaces.at(0).empty);
    assert(frame.workspaces.at(2).empty);
    assert(!frame.workspaces.at(1).empty);
    assert(frame.workspaces.at(1).active);
}

void focusedStageFillsGapsWithEmptyWorkspaces() {
    // Supersedes the old B3 regression, which asserted gaps stayed collapsed. A hole in the
    // numbering is still reachable by keybind, so the rail renders it as an empty slot: hiding it
    // both made those workspaces look unavailable and shifted every card sideways as they emptied.
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 5, .activeWorkspaceName = "5"});
    state.workspaces.push_back({.id = 1, .name = "one", .monitorId = 1});
    state.workspaces.push_back({.id = 5, .name = "five", .monitorId = 1});

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    // 1 and 5 are real, 2-4 are filled gaps, 6 is the trailing create target.
    assert(frame.workspaces.size() == 6);
    for (std::size_t index = 0; index < frame.workspaces.size(); ++index)
        assert(frame.workspaces.at(index).workspaceId == static_cast<std::int64_t>(index) + 1);
    assert(frame.workspaces.at(5).createTarget);
    assert(!frame.workspaces.at(3).createTarget);
    for (const auto& card : frame.workspaces)
        assert(card.empty);
    assert(frame.workspaces.at(4).active);

    // Filled slots stay in the rail's left-to-right run rather than stacking.
    for (std::size_t index = 1; index < frame.workspaces.size(); ++index)
        assert(frame.workspaces.at(index).rect.x > frame.workspaces.at(index - 1).rect.x);
}

void hugeWorkspaceIdDoesNotExplodeTheRail() {
    // `hyprctl dispatch workspace 5000000` is legal, and the gap fill used to materialise a card per
    // integer up to the highest live ID — one full window scan each — which hung the compositor and
    // exhausted memory. Real workspaces stay listed; only the empty slots between them are bounded.
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 5000000, .activeWorkspaceName = "5000000"});
    state.workspaces.push_back({.id = 1, .name = "one", .monitorId = 1});
    state.workspaces.push_back({.id = 5000000, .name = "far", .monitorId = 1});

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame.workspaces.size() < 128);
    // Both real workspaces survive the cap.
    const auto hasId = [&frame](std::int64_t id) {
        return std::ranges::any_of(frame.workspaces, [id](const WorkspaceCard& card) { return card.workspaceId == id; });
    };
    assert(hasId(1));
    assert(hasId(5000000));
}

void clientLabelsAreTruncated() {
    // Titles are client-controlled and land in a Pango layout plus a texture-cache key, so an
    // unbounded one becomes a multi-megabyte surface.
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 1, .activeWorkspaceName = "1"});
    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 1});
    state.windows.push_back({
        .stableId = 1,
        .title = std::string(64000, 'x'),
        .className = "Test",
        .geometry = {.size = {.width = 800, .height = 600}},
        .workspaceId = 1,
        .monitorId = 1,
        .mapped = true,
    });

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(!frame.stage.windows.empty());
    assert(frame.stage.windows.front().label.size() <= 256);
}

void focusedStageCardSpacingMatchesSpec() {
    const auto state = sampleState();
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame.workspaces.size() == 3);

    const auto& left   = frame.workspaces.at(0);
    const auto& active = frame.workspaces.at(1);
    const auto& right  = frame.workspaces.at(2);

    const auto cardH = std::clamp(1080.0 * 0.145, 96.0, 168.0);
    const auto cardW = cardH * 1920.0 / 1080.0;
    const auto gap   = std::clamp(1920.0 * 0.00625, 8.0, 14.0);

    assert(frame.focusedStage);
    assert(active.rect.width == cardW);
    assert(active.rect.height == cardH);
    assert(std::abs(active.rect.x + active.rect.width / 2.0 - 960.0) < 0.5);
    assert(left.rect.width == cardW);
    assert(right.rect.width == cardW);
    assert(std::abs((active.rect.x - left.rect.x - left.rect.width) - gap) < 0.5);
    assert(std::abs((right.rect.x - active.rect.x - active.rect.width) - gap) < 0.5);
    assert(frame.rail.bounds.y < active.rect.y);
    assert(frame.stage.bounds.y > frame.rail.bounds.y + frame.rail.bounds.height);
    assert(frame.stage.workspaceId == 2);
}

void focusedStageEmptyNextWorkspaceGeometry() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 3, .activeWorkspaceName = "3"});
    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 1});
    state.workspaces.push_back({.id = 2, .name = "2", .monitorId = 1});
    state.workspaces.push_back({.id = 3, .name = "3", .monitorId = 1});

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame.workspaces.size() == 4);
    assert(frame.workspaces.at(0).workspaceId == 1);
    assert(frame.workspaces.at(1).workspaceId == 2);
    assert(frame.workspaces.at(2).workspaceId == 3);
    assert(frame.workspaces.at(3).workspaceId == 4);
    assert(frame.workspaces.at(3).empty);

    for (const auto& workspace : frame.workspaces) {
        assert(workspace.rect.width == frame.workspaces.front().rect.width);
        assert(workspace.rect.height == frame.workspaces.front().rect.height);
    }
    assert(frame.stage.workspaceId == 3);
}

void focusedStageArrangesWindowsAsANonOverlappingLayer() {
    auto state = sampleState();
    state.windows.push_back({
        .stableId = 11,
        .title = "Browser",
        .geometry = {.position = {.x = 1100, .y = 180}, .size = {.width = 700, .height = 620}},
        .workspaceId = 2,
        .monitorId = 1,
        .mapped = true,
    });

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    const auto& active = frame.workspaces.at(1);
    assert(active.windows.size() == 2);
    assert(frame.stage.windows.size() == 2);
    assert(frame.stage.windows.at(0).stableId == 10);
    assert(frame.stage.windows.at(1).stableId == 11);
    assert(frame.stage.windows.at(0).rect.x < frame.stage.windows.at(1).rect.x);
    assert(frame.stage.windows.at(0).rect.x + frame.stage.windows.at(0).rect.width < frame.stage.windows.at(1).rect.x);

    for (const auto& window : frame.stage.windows) {
        assert(window.rect.x >= frame.stage.bounds.x);
        assert(window.rect.y >= frame.stage.bounds.y);
        assert(window.rect.x + window.rect.width <= frame.stage.bounds.x + frame.stage.bounds.width);
        assert(window.rect.y + window.rect.height < frame.stage.bounds.y + frame.stage.bounds.height);
    }

    const auto firstAspect = frame.stage.windows.at(0).rect.width / frame.stage.windows.at(0).rect.height;
    const auto secondAspect = frame.stage.windows.at(1).rect.width / frame.stage.windows.at(1).rect.height;
    assert(std::abs(firstAspect - 900.0 / 760.0) < 0.01);
    assert(std::abs(secondAspect - 700.0 / 620.0) < 0.01);
}

void focusedStageCentersOverflowAroundPreview() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1280, .height = 720}}, .activeWorkspaceId = 1});
    for (std::int64_t id = 1; id <= 9; ++id)
        state.workspaces.push_back({.id = id, .name = std::to_string(id), .monitorId = 1});

    auto options = stageOptions();
    options.previewWorkspaceId = 6;
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1280, .height = 720}, options);

    assert(frame.rail.overflowLeft);
    assert(frame.rail.overflowRight);
    assert(frame.stage.workspaceId == 6);
    const auto& selected = frame.workspaces.at(5);
    assert(std::abs(selected.rect.x + selected.rect.width / 2.0 - 640.0) < 0.5);
}

void multiMonitorPerFrameBounds() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 2, .activeWorkspaceName = "2"});
    state.monitors.push_back({.id = 2, .name = "HDMI-A-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 5, .activeWorkspaceName = "5"});

    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 1});
    state.workspaces.push_back({.id = 2, .name = "2", .monitorId = 1});
    state.workspaces.push_back({.id = 4, .name = "4", .monitorId = 2});
    state.workspaces.push_back({.id = 5, .name = "5", .monitorId = 2});

    const auto frame1 = WorkspaceWallLayout{}.compute(state, state.monitors.at(0), {.width = 1920, .height = 1080}, stageOptions());
    const auto frame2 = WorkspaceWallLayout{}.compute(state, state.monitors.at(1), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame1.monitorId == 1);
    assert(frame1.workspaces.size() == 3);
    assert(frame1.workspaces.at(0).workspaceId == 1);
    assert(frame1.workspaces.at(1).workspaceId == 2);
    assert(frame1.workspaces.at(2).workspaceId == 6);
    assert(frame1.workspaces.at(2).createTarget);

    // 3 is unclaimed so it fills in here, but 1 and 2 live on DP-1 and must not be offered on this
    // rail: activating them would drag the workspace off the monitor it currently occupies.
    assert(frame2.monitorId == 2);
    assert(frame2.workspaces.size() == 4);
    assert(frame2.workspaces.at(0).workspaceId == 3);
    assert(frame2.workspaces.at(1).workspaceId == 4);
    assert(frame2.workspaces.at(2).workspaceId == 5);
    assert(frame2.workspaces.at(3).workspaceId == 6);
    assert(frame2.workspaces.at(3).createTarget);
    assert(frame2.workspaces.at(3).empty);
}

void searchPagingKeepsSelectionInView() {
    std::vector<OverviewTarget> targets;
    targets.reserve(10);
    for (std::int64_t i = 0; i < 10; ++i)
        targets.push_back({.type = OverviewTargetType::Window, .workspaceId = 1, .windowId = static_cast<std::uint64_t>(100 + i)});

    const auto sel = [&](std::size_t i) { return targets[i]; };

    // Fits entirely: always start at 0.
    assert(visibleSearchStart(targets, sel(9), 10) == 0);
    assert(visibleSearchStart(targets, sel(9), 20) == 0);

    // Selection within the first window: no scroll yet.
    assert(visibleSearchStart(targets, sel(0), 4) == 0);
    assert(visibleSearchStart(targets, sel(3), 4) == 0);

    // Selection past the window: it scrolls so the selected row is the last visible one, not off it.
    assert(visibleSearchStart(targets, sel(4), 4) == 1); // rows 1..4 visible, 4 selected
    assert(visibleSearchStart(targets, sel(6), 4) == 3);

    // Selection at the very end clamps to the last full page rather than scrolling past it.
    assert(visibleSearchStart(targets, sel(9), 4) == 6); // 10 - 4
    const auto start = visibleSearchStart(targets, sel(9), 4);
    assert(start + 4 == targets.size());

    // A selection not present in the list is treated as index 0.
    const OverviewTarget absent{.type = OverviewTargetType::Window, .workspaceId = 9, .windowId = 999};
    assert(visibleSearchStart(targets, absent, 4) == 0);
    assert(selectedSearchIndex(targets, absent) == 0);
    assert(selectedSearchIndex(targets, sel(6)) == 6);
}

void searchPanelGeometryMatchesSpec() {
    WorkspaceWallFrame frame;
    frame.bounds = {.x = 0.0, .y = 0.0, .width = 1920.0, .height = 1080.0};

    const auto large = computeSearchPanelGeometry(frame, 6, 2.0);
    assert(large.rowHeight == 112.0 && large.inputH == 96.0);
    assert(large.resultsY + large.capacity * (large.rowHeight + large.rowGap) - large.rowGap <= large.panelY + large.panelH);
    const auto geom = computeSearchPanelGeometry(frame, 4);

    assert(geom.panelW == 680.0);
    assert(geom.panelH == 370.0);
    assert(geom.inputH == 48.0);
    assert(geom.inputW == 640.0);
    assert(geom.inputX == geom.panelX + 20.0);
    assert(geom.inputY == geom.panelY + 20.0);
    assert(geom.rowHeight == 56.0);
    assert(geom.rowGap == 6.0);
    assert(geom.resultsY == geom.inputY + geom.inputH + 20.0);
    assert(geom.capacity == 4);

    const auto centerX = 1920.0 / 2.0;
    assert(std::abs((geom.panelX + geom.panelW / 2.0) - centerX) < 0.5);
    assert(std::abs((geom.panelY + geom.panelH / 2.0) - (1080.0 * 0.35)) < 0.5);
}

void emptySearchPanelReservesResultSpace() {
    WorkspaceWallFrame frame;
    frame.bounds = {.x = 0.0, .y = 0.0, .width = 1920.0, .height = 1080.0};

    const auto geom = computeSearchPanelGeometry(frame, 0);

    assert(geom.panelH == 200.0);
    assert(geom.resultsY + 64.0 <= geom.panelY + geom.panelH - 32.0);
}

void searchPanelGeometryCapsAtScreenSize() {
    WorkspaceWallFrame frame;
    frame.bounds = {.x = 0.0, .y = 0.0, .width = 600.0, .height = 400.0};

    const auto geom = computeSearchPanelGeometry(frame, 2);

    assert(geom.panelW == 552.0);
    assert(geom.panelH <= 304.0);
    assert(geom.inputW == 512.0);
    assert(geom.panelX >= 24.0);
    assert(geom.panelY >= 48.0);
    assert(geom.panelX + geom.panelW <= 576.0);
    assert(geom.panelY + geom.panelH <= 352.0);
}

void tinyRenderSizeDoesNotProduceNegativeRects() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 20, .height = 20}}, .activeWorkspaceId = 1, .activeWorkspaceName = "1"});
    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 1});
    state.windows.push_back({.stableId = 2, .title = "Two", .workspaceId = 1, .monitorId = 1, .mapped = true});
    state.windows.push_back({.stableId = 1, .title = "One", .workspaceId = 1, .monitorId = 1, .mapped = true});

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 20, .height = 20}, stageOptions());

    for (const auto& workspace : frame.workspaces) {
        assert(workspace.rect.width >= 0.0);
        assert(workspace.rect.height >= 0.0);
        for (const auto& window : workspace.windows) {
            assert(window.rect.width >= 0.0);
            assert(window.rect.height >= 0.0);
        }
    }
    for (const auto& window : frame.stage.windows) {
        assert(window.rect.width >= 0.0);
        assert(window.rect.height >= 0.0);
    }
}

void sortsWindowsByStableId() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 1, .activeWorkspaceName = "1"});
    state.workspaces.push_back({.id = 1, .name = "1", .monitorId = 1});
    state.windows.push_back({.stableId = 30, .title = "Thirty", .workspaceId = 1, .monitorId = 1, .mapped = true});
    state.windows.push_back({.stableId = 10, .title = "Ten", .workspaceId = 1, .monitorId = 1, .mapped = true});

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame.workspaces.front().windows.size() == 2);
    assert(frame.workspaces.front().windows.at(0).stableId == 10);
    assert(frame.workspaces.front().windows.at(1).stableId == 30);
}

void fillsEmptySlotsAndFallsBackToClassName() {
    RadiantState state;
    state.monitors.push_back({.id = 7, .name = "HDMI-A-1", .geometry = {.size = {.width = 1280, .height = 720}}, .activeWorkspaceId = 4, .activeWorkspaceName = "4"});
    state.workspaces.push_back({.id = 4, .name = "4", .monitorId = 7});
    state.windows.push_back({.stableId = 44, .className = "Firefox", .workspaceId = 4, .monitorId = 7, .mapped = true});

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1280, .height = 720});

    assert(frame.workspaces.size() == 6);
    assert(frame.workspaces.at(0).workspaceId == 1);
    assert(frame.workspaces.at(3).workspaceId == 4);
    assert(frame.workspaces.at(3).windows.size() == 1);
    assert(frame.workspaces.at(3).windows.front().label == "Firefox");
    assert(frame.workspaces.at(5).empty);
}

void groupedModeOrdersApplicationsAndMarksHeaders() {
    auto state = sampleState();
    state.windows.push_back({.stableId = 11, .title = "Browser", .className = "Firefox", .workspaceId = 2, .monitorId = 1, .mapped = true});
    state.windows.push_back({.stableId = 12, .title = "Second editor", .className = "Code", .workspaceId = 2, .monitorId = 1, .mapped = true});
    auto options = stageOptions();
    options.mode = OverviewMode::Grouped;

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, options);

    assert(frame.stage.windows.size() == 3);
    assert(frame.stage.windows.at(0).appClass == "Code");
    assert(frame.stage.windows.at(0).appGroupStart);
    assert(!frame.stage.windows.at(1).appGroupStart);
    assert(frame.stage.windows.at(2).appClass == "Firefox");
    assert(frame.stage.windows.at(2).appGroupStart);

    const auto editor = std::ranges::find_if(frame.stage.windows, [](const WindowCard& window) { return window.stableId == 10; });
    assert(editor != frame.stage.windows.end());
    const auto editorAspect = editor->rect.width / editor->rect.height;
    assert(std::abs(editorAspect - 900.0 / 760.0) < 0.01);
}

void appExposeFiltersAcrossLocalWorkspaces() {
    auto state = sampleState();
    state.windows.push_back({.stableId = 20, .title = "Other space", .className = "Code", .workspaceId = 1, .monitorId = 1, .mapped = true});
    state.windows.push_back({.stableId = 21, .title = "Other app", .className = "Firefox", .workspaceId = 1, .monitorId = 1, .mapped = true});
    state.windows.push_back({.stableId = 22, .title = "Other monitor", .className = "Code", .workspaceId = 3, .monitorId = 2, .mapped = true});
    auto options = stageOptions();
    options.mode              = OverviewMode::AppExpose;
    options.applicationFilter = "Code";

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, options);

    assert(frame.stage.name == "Code");
    assert(frame.stage.windows.size() == 2);
    assert(frame.stage.windows.at(0).stableId == 20);
    assert(frame.stage.windows.at(1).stableId == 10);
}

void newWorkspaceTargetAvoidsOtherMonitorIds() {
    auto state = sampleState();
    state.workspaces.push_back({.id = 7, .name = "remote", .monitorId = 2});
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, stageOptions());

    assert(frame.workspaces.back().createTarget);
    assert(frame.workspaces.back().workspaceId == 8);
}

void carouselCentersThePreviewAndShowsReadableSideColumns() {
    const auto state = sampleState();
    auto options = WorkspaceWallOptions{};
    options.carousel           = true;
    options.previewWorkspaceId = 2;

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, options);

    assert(frame.carousel);
    assert(frame.previewWorkspaceId == 2);
    assert(frame.workspaces.size() == 3);
    const auto& previous = frame.workspaces.at(0);
    const auto& selected = frame.workspaces.at(1);
    const auto& next = frame.workspaces.at(2);
    assert(selected.rect.width > previous.rect.width * 3.0);
    assert(selected.rect.width > next.rect.width * 3.0);
    assert(previous.rect.width > 220.0);
    assert(next.rect.width == previous.rect.width);
    assert(std::abs(previous.rect.width / previous.rect.height - 1920.0 / 1080.0) < 0.01);
    assert(std::abs(selected.rect.x + selected.rect.width / 2.0 - 960.0) < 0.5);
    assert(previous.rect.x + previous.rect.width < selected.rect.x);
    assert(next.rect.x > selected.rect.x + selected.rect.width);
    for (const auto& workspace : frame.workspaces) {
        assert(workspace.rect.x >= 0.0);
        assert(workspace.rect.y >= 0.0);
        assert(workspace.rect.x + workspace.rect.width <= 1920.0);
        assert(workspace.rect.y + workspace.rect.height <= 1080.0);
    }
    assert(!selected.windows.empty());
    assert(selected.windows.front().rect.x >= selected.rect.x);
    assert(selected.windows.front().rect.x + selected.windows.front().rect.width <= selected.rect.x + selected.rect.width);
    assert(frame.workspaces.back().workspaceId == 3);
    assert(frame.workspaces.back().createTarget);
    assert(frame.workspaces.back().empty);
}

void carouselShowsOnlyRealWorkspacesAndOneCreateTarget() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 5, .activeWorkspaceName = "5"});
    state.workspaces.push_back({.id = 1, .name = "one", .monitorId = 1});
    state.workspaces.push_back({.id = 5, .name = "five", .monitorId = 1});
    state.workspaces.push_back({.id = 8, .name = "remote", .monitorId = 2});

    auto options = WorkspaceWallOptions{};
    options.minimumWorkspaceSlots = 5;
    options.carousel              = true;
    options.previewWorkspaceId    = 5;
    const auto frame = WorkspaceWallLayout{}.compute(
        state, state.monitors.front(), {.width = 1920, .height = 1080}, options);

    assert(frame.workspaces.size() == 3);
    assert(frame.workspaces.at(0).workspaceId == 1);
    assert(frame.workspaces.at(1).workspaceId == 5);
    assert(frame.workspaces.at(2).workspaceId == 9);
    assert(frame.workspaces.at(2).createTarget);
    assert(std::ranges::none_of(frame.workspaces, [](const WorkspaceCard& workspace) {
        return workspace.workspaceId >= 2 && workspace.workspaceId <= 4;
    }));
}

void ribbonMatchesTheOmarchyPickerHierarchy() {
    RadiantState state;
    state.monitors.push_back({.id = 1, .name = "DP-1", .geometry = {.size = {.width = 1920, .height = 1080}}, .activeWorkspaceId = 3});
    for (std::int64_t id = 1; id <= 5; ++id)
        state.workspaces.push_back({.id = id, .name = std::to_string(id), .monitorId = 1});

    auto options = WorkspaceWallOptions{};
    options.minimumWorkspaceSlots = 0;
    options.ribbon                = true;
    options.previewWorkspaceId    = 3;
    const auto frame = WorkspaceWallLayout{}.compute(
        state, state.monitors.front(), {.width = 1920, .height = 1080}, options);

    assert(frame.carousel);
    assert(frame.ribbon);
    assert(frame.previewWorkspaceId == 3);
    assert(frame.workspaces.size() == 6);
    const auto& selected = frame.workspaces.at(2);
    assert(std::abs(selected.rect.width - 768.0) < 0.5);
    assert(std::abs(selected.rect.x + selected.rect.width / 2.0 - 960.0) < 0.5);
    for (std::size_t index = 0; index < frame.workspaces.size(); ++index) {
        if (index == 2)
            continue;
        assert(std::abs(frame.workspaces.at(index).rect.width - 108.0) < 0.5);
        assert(frame.workspaces.at(index).rect.height < selected.rect.height);
    }
    // Consecutive slices overlap by the chooser's 30px rhythm, while neither side covers the hero.
    assert(frame.workspaces.at(0).rect.x + frame.workspaces.at(0).rect.width > frame.workspaces.at(1).rect.x);
    assert(frame.workspaces.at(1).rect.x + frame.workspaces.at(1).rect.width < selected.rect.x);
    assert(frame.workspaces.at(3).rect.x > selected.rect.x + selected.rect.width);
    assert(frame.workspaces.back().createTarget);
}

void deckArrangementBuildsAHeroAndSupportingColumn() {
    auto state = sampleState();
    state.windows.push_back({.stableId = 11, .title = "Browser", .className = "Firefox", .geometry = {.position = {.x = 980, .y = 40}, .size = {.width = 840, .height = 720}}, .workspaceId = 2, .monitorId = 1, .mapped = true});
    state.windows.push_back({.stableId = 12, .title = "Terminal", .className = "Alacritty", .geometry = {.position = {.x = 1000, .y = 780}, .size = {.width = 800, .height = 260}}, .workspaceId = 2, .monitorId = 1, .mapped = true});
    auto options = stageOptions();
    options.mode = OverviewMode::Deck;

    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 1920, .height = 1080}, options);

    assert(frame.stage.windows.size() == 3);
    const auto& hero = frame.stage.windows.front().rect;
    assert(hero.width > frame.stage.windows.at(1).rect.width);
    assert(hero.height > frame.stage.windows.at(1).rect.height);
    assert(hero.x < frame.stage.windows.at(1).rect.x);
    assert(hero.x + hero.width < frame.stage.windows.at(1).rect.x + frame.stage.windows.at(1).rect.width);
    assert(frame.stage.windows.at(1).rect.y < frame.stage.windows.at(2).rect.y);
}

void scalesOnlySpacingMetrics() {
    WorkspaceWallOptions options;
    options.outerPadding = 100.0;
    options.cardGap      = 20.0;
    options.windowGap = 10.0;
    options.windowInset = 8.0;
    assert(scaledSpacing(options, 1.0).outerPadding == 100.0);
    const auto half = scaledSpacing(options, 0.5);
    assert(half.outerPadding == 50.0 && half.cardGap == 10.0 && half.windowGap == 5.0 && half.windowInset == 4.0);
    const auto twice = scaledSpacing(options, 2.0);
    assert(twice.outerPadding == 200.0 && twice.cardGap == 40.0 && twice.windowGap == 20.0 && twice.windowInset == 16.0);

    const auto state = sampleState();
    const auto frame = WorkspaceWallLayout{}.compute(state, state.monitors.front(), {.width = 640, .height = 360},
        scaledSpacing(WorkspaceWallOptions{}, 2.0));
    for (const auto& workspace : frame.workspaces) {
        assert(workspace.rect.width >= 0.0 && workspace.rect.height >= 0.0);
        for (const auto& window : workspace.windows)
            assert(window.rect.width >= 0.0 && window.rect.height >= 0.0);
    }
}

} // namespace

int main() {
    monitorWorkspaceBlocksAreParsedFromOmarchyState();
    blockMonitorOffersOnlyItsOwnSlots();
    blockMonitorListsGuestsAfterItsOwnAndStopsWhenFull();
    blockMonitorShapesEveryWorkspaceView();
    shelfHeadingAndFooterMakeRoomWithoutMovingAnythingElse();
    gridLayoutFillsMinimumSlots();
    polishedDefaultsLeaveBreathingRoom();
    focusedStageUsesRealWorkspacesPlusEmptyNext();
    focusedStageFillsGapsWithEmptyWorkspaces();
    hugeWorkspaceIdDoesNotExplodeTheRail();
    clientLabelsAreTruncated();
    focusedStageCardSpacingMatchesSpec();
    focusedStageEmptyNextWorkspaceGeometry();
    focusedStageArrangesWindowsAsANonOverlappingLayer();
    focusedStageCentersOverflowAroundPreview();
    multiMonitorPerFrameBounds();
    searchPagingKeepsSelectionInView();
    searchPanelGeometryMatchesSpec();
    emptySearchPanelReservesResultSpace();
    searchPanelGeometryCapsAtScreenSize();
    tinyRenderSizeDoesNotProduceNegativeRects();
    sortsWindowsByStableId();
    fillsEmptySlotsAndFallsBackToClassName();
    groupedModeOrdersApplicationsAndMarksHeaders();
    appExposeFiltersAcrossLocalWorkspaces();
    newWorkspaceTargetAvoidsOtherMonitorIds();
    carouselCentersThePreviewAndShowsReadableSideColumns();
    carouselShowsOnlyRealWorkspacesAndOneCreateTarget();
    ribbonMatchesTheOmarchyPickerHierarchy();
    deckArrangementBuildsAHeroAndSupportingColumn();
    scalesOnlySpacingMetrics();
    std::cout << "WorkspaceWallLayoutTest passed\n";
    return 0;
}
