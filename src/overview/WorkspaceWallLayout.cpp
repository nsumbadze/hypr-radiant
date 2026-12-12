#include <hypr-radiant/overview/WorkspaceWallLayout.hpp>
#include <hypr-radiant/overview/MonitorWorkspaces.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace hypr_radiant {

WorkspaceWallOptions scaledSpacing(WorkspaceWallOptions options, double multiplier) {
    const auto scale = std::clamp(multiplier, 0.5, 2.0);
    options.outerPadding *= scale;
    options.cardGap *= scale;
    options.windowGap *= scale;
    options.windowInset *= scale;
    return options;
}

namespace {

bool containsPositiveWorkspaceId(const WorkspaceSnapshot& workspace) {
    return workspace.id > 0 && !workspace.special;
}

// Titles and classes are set by the client, so their length is not ours to trust. They are laid out
// by Pango and used as a texture-cache key; an unbounded one turns into a multi-megabyte surface and
// a stall on first paint. Far more than this never fits a card anyway.
constexpr std::size_t maxLabelBytes = 256;

std::string truncatedLabel(const std::string& value) {
    if (value.size() <= maxLabelBytes)
        return value;

    // Step back off a UTF-8 continuation byte so the cut never splits a code point.
    auto end = maxLabelBytes;
    while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80)
        --end;

    return value.substr(0, end);
}

std::string labelFor(const WindowSnapshot& window) {
    if (!window.title.empty())
        return truncatedLabel(window.title);

    if (!window.className.empty())
        return truncatedLabel(window.className);

    return "Window";
}

LayoutRect inset(const LayoutRect& rect, double amount) {
    return {.x = rect.x + amount, .y = rect.y + amount, .width = std::max(0.0, rect.width - amount * 2.0), .height = std::max(0.0, rect.height - amount * 2.0)};
}

// Workspace IDs come straight from the compositor and are user-chosen: `hyprctl dispatch workspace
// 5000000` is legal. Filling every slot up to the highest live ID would allocate a card per integer
// and rescan every window per card, so the fill is bounded. Real workspaces above the cap are still
// listed; only the empty slots between them stop being generated.
constexpr std::int64_t maxFilledSlots = 64;

double centered(double available, double size) {
    return std::max(0.0, (available - size) / 2.0);
}

double stableNoise(std::uint64_t value, std::uint64_t salt) {
    value ^= salt + 0x9e3779b97f4a7c15ULL + (value << 6U) + (value >> 2U);
    value ^= value >> 30U;
    value *= 0xbf58476d1ce4e5b9ULL;
    value ^= value >> 27U;
    value *= 0x94d049bb133111ebULL;
    value ^= value >> 31U;
    return static_cast<double>(value & 0xffffU) / 65535.0;
}

// Square-ish grid dimensions for `count` cells: columns = ceil(sqrt), rows to cover the rest.
struct GridDims {
    int columns;
    int rows;
};

GridDims gridDims(std::size_t count) {
    const auto columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count)))));
    const auto rows    = std::max(1, static_cast<int>(std::ceil(static_cast<double>(count) / columns)));
    return {.columns = columns, .rows = rows};
}

// Largest size with `sourceAspect` that fits within the available box, no cropping.
RadiantSize aspectFit(double sourceAspect, double availableWidth, double availableHeight) {
    auto width  = availableWidth;
    auto height = width / sourceAspect;
    if (height > availableHeight) {
        height = availableHeight;
        width  = height * sourceAspect;
    }
    return {.width = width, .height = height};
}

WorkspaceWallFrame computeGridFrame(
    const RadiantState& state, const MonitorSnapshot& monitor, const RadiantSize& renderSize, const WorkspaceWallOptions& options,
    WorkspaceWallFrame frame, const std::map<std::int64_t, WorkspaceSnapshot>& workspaceById,
    const std::vector<std::int64_t>& workspaceIds, std::int64_t createTargetId = -1) {
    const auto [cols, rows] = gridDims(workspaceIds.size());

    const auto gridWidth  = std::max(1.0, renderSize.width - options.outerPadding * 2.0);
    const auto gridHeight = std::max(1.0, renderSize.height - options.outerPadding * 2.0);
    const auto cellWidth  = std::max(0.0, gridWidth - options.cardGap * static_cast<double>(cols - 1)) / static_cast<double>(cols);
    const auto cellHeight = std::max(0.0, gridHeight - options.cardGap * static_cast<double>(rows - 1)) / static_cast<double>(rows);
    const auto monitorAspect = monitor.geometry.size.height > 0.0 ?
        monitor.geometry.size.width / monitor.geometry.size.height :
        std::max(1.0, renderSize.width) / std::max(1.0, renderSize.height);
    const auto cardSize   = aspectFit(std::max(0.2, monitorAspect), cellWidth, cellHeight);
    const auto cardWidth  = cardSize.width;
    const auto cardHeight = cardSize.height;
    const auto packedWidth = cardWidth * static_cast<double>(cols) + options.cardGap * static_cast<double>(cols - 1);
    const auto packedHeight = cardHeight * static_cast<double>(rows) + options.cardGap * static_cast<double>(rows - 1);
    const auto cardsX = options.outerPadding + centered(gridWidth, packedWidth);
    const auto cardsY = options.outerPadding + centered(gridHeight, packedHeight);

    for (std::size_t position = 0; position < workspaceIds.size(); ++position) {
        const auto id    = workspaceIds[position];
        const auto index = static_cast<int>(position);
        const auto row   = index / cols;
        const auto col   = index % cols;

        const auto found = workspaceById.find(id);
        const auto name  = found != workspaceById.end() && !found->second.name.empty() ? found->second.name : std::to_string(id);

        WorkspaceCard card{
            .workspaceId = id,
            .number      = workspaceNumber(id, monitor.workspaceBlock),
            .name        = name,
            .rect        = {
                .x = cardsX + static_cast<double>(col) * (cardWidth + options.cardGap),
                .y = cardsY + static_cast<double>(row) * (cardHeight + options.cardGap),
                .width = cardWidth,
                .height = cardHeight,
            },
            .windows = {},
            .active = monitor.activeWorkspaceId == id,
            .empty  = true,
            .createTarget = id == createTargetId,
        };

        auto inner = inset(card.rect, options.windowInset);
        // Reserve a real title rail instead of placing the workspace name over the first preview.
        // The rail scales with the card but stays compact enough for small overview surfaces.
        const auto titleRailHeight = std::clamp(cardHeight * 0.12, 24.0, 38.0);
        inner.y += titleRailHeight;
        inner.height = std::max(0.0, inner.height - titleRailHeight);
        std::vector<WindowSnapshot> windows;
        for (const auto& window : state.windows) {
            if (!window.mapped || window.workspaceId != id)
                continue;

            if (window.monitorId != monitor.id && window.monitorId != -1)
                continue;

            windows.push_back(window);
        }
        std::sort(windows.begin(), windows.end(), [](const WindowSnapshot& lhs, const WindowSnapshot& rhs) {
            return lhs.stableId < rhs.stableId;
        });

        const auto windowCount = windows.size();
        if (windowCount > 0) {
            card.empty = false;
            const auto [winCols, winRows] = gridDims(windowCount);
            const auto winW    = std::max(0.0, inner.width - options.windowGap * static_cast<double>(winCols - 1)) / static_cast<double>(winCols);
            const auto winH    = std::max(0.0, inner.height - options.windowGap * static_cast<double>(winRows - 1)) / static_cast<double>(winRows);

            for (std::size_t i = 0; i < windows.size(); ++i) {
                const auto winRow = static_cast<int>(i) / winCols;
                const auto winCol = static_cast<int>(i) % winCols;
                card.windows.push_back({
                    .stableId    = windows[i].stableId,
                    .workspaceId = id,
                    .rect        = {
                        .x = inner.x + static_cast<double>(winCol) * (winW + options.windowGap),
                        .y = inner.y + static_cast<double>(winRow) * (winH + options.windowGap),
                        .width = winW,
                        .height = winH,
                    },
                    .label = labelFor(windows[i]),
                    .appClass = windows[i].className.empty() ? "Application" : windows[i].className,
                    .floating = windows[i].floating,
                    .fullscreen = windows[i].fullscreen,
                });
            }
        }

        frame.workspaces.push_back(std::move(card));
    }

    return frame;
}

WorkspaceWallFrame computeCarouselFrame(
    const RadiantState& state, const MonitorSnapshot& monitor, const RadiantSize& renderSize, const WorkspaceWallOptions& options,
    WorkspaceWallFrame frame, const std::map<std::int64_t, WorkspaceSnapshot>& workspaceById,
    const std::vector<std::int64_t>& workspaceIds, std::int64_t createTargetId) {
    // Keep Quattro's original centered carousel grammar, but use complete 16:9 side previews rather
    // than narrow blades. Adaptive left/right columns keep every slot visible without turning the
    // focused workspace into a separate lower-rail layout.
    frame = computeGridFrame(state, monitor, renderSize, options, std::move(frame), workspaceById, workspaceIds, createTargetId);
    frame.carousel = true;

    const auto selectedId = options.previewWorkspaceId > 0 ? options.previewWorkspaceId :
        monitor.activeWorkspaceId > 0 ? monitor.activeWorkspaceId : 1;
    auto selected = std::ranges::find_if(frame.workspaces, [selectedId](const WorkspaceCard& workspace) {
        return workspace.workspaceId == selectedId;
    });
    if (selected == frame.workspaces.end())
        selected = frame.workspaces.begin();
    if (selected == frame.workspaces.end())
        return frame;

    frame.previewWorkspaceId = selected->workspaceId;
    const auto selectedIndex = static_cast<std::size_t>(std::distance(frame.workspaces.begin(), selected));
    const auto aspect = monitor.geometry.size.height > 0.0 ?
        std::max(0.2, monitor.geometry.size.width / monitor.geometry.size.height) :
        std::max(0.2, renderSize.width / std::max(1.0, renderSize.height));
    const auto centerHeight = std::min(renderSize.height * 0.60, (renderSize.width * 0.58) / aspect);
    const auto centerWidth  = centerHeight * aspect;
    const LayoutRect center{
        .x = centered(renderSize.width, centerWidth),
        .y = centered(renderSize.height, centerHeight),
        .width = centerWidth,
        .height = centerHeight,
    };

    const auto leftCount  = selectedIndex;
    const auto rightCount = frame.workspaces.size() - selectedIndex - 1;
    const auto maxSideCount = std::max(leftCount, rightCount);
    const auto edgePadding = std::clamp(renderSize.width * 0.035, 28.0, 68.0);
    const auto columnGap   = std::clamp(renderSize.width * 0.010, 12.0, 20.0);
    const auto rowGap      = std::clamp(renderSize.height * 0.012, 8.0, 14.0);
    const auto sideWidth   = std::max(1.0, center.x - edgePadding - columnGap);
    const auto preferredThumbnailWidth = std::min(sideWidth, std::clamp(renderSize.width * 0.15, 190.0, 290.0));
    const auto preferredThumbnailHeight = preferredThumbnailWidth / aspect;
    const auto fittedThumbnailHeight = maxSideCount == 0 ? preferredThumbnailHeight :
        std::max(1.0, (center.height - rowGap * static_cast<double>(maxSideCount - 1)) / static_cast<double>(maxSideCount));
    const auto thumbnailHeight = std::min(preferredThumbnailHeight, fittedThumbnailHeight);
    const auto thumbnailWidth  = thumbnailHeight * aspect;
    const auto packedHeight = [](std::size_t count, double height, double gap) {
        return count == 0 ? 0.0 : height * static_cast<double>(count) + gap * static_cast<double>(count - 1);
    };
    const auto leftY  = center.y + centered(center.height, packedHeight(leftCount, thumbnailHeight, rowGap));
    const auto rightY = center.y + centered(center.height, packedHeight(rightCount, thumbnailHeight, rowGap));
    const auto leftX  = center.x - columnGap - thumbnailWidth;
    const auto rightX = center.x + center.width + columnGap;
    frame.rail = {
        .bounds = {
            .x = std::max(0.0, leftX - 10.0),
            .y = std::max(0.0, center.y - 10.0),
            .width = std::min(renderSize.width, rightX + thumbnailWidth + 10.0) - std::max(0.0, leftX - 10.0),
            .height = std::min(renderSize.height, center.y + center.height + 10.0) - std::max(0.0, center.y - 10.0),
        },
    };

    const auto remap = [](const LayoutRect& child, const LayoutRect& source, const LayoutRect& target) {
        if (source.width <= 0.0 || source.height <= 0.0)
            return child;
        return LayoutRect{
            .x = target.x + (child.x - source.x) / source.width * target.width,
            .y = target.y + (child.y - source.y) / source.height * target.height,
            .width = child.width / source.width * target.width,
            .height = child.height / source.height * target.height,
        };
    };

    std::size_t leftIndex  = 0;
    std::size_t rightIndex = 0;
    for (std::size_t index = 0; index < frame.workspaces.size(); ++index) {
        auto& workspace = frame.workspaces[index];
        const auto oldRect = workspace.rect;
        if (workspace.workspaceId == selected->workspaceId) {
            workspace.rect = center;
        } else if (index < selectedIndex) {
            workspace.rect = {
                .x = leftX,
                .y = leftY + static_cast<double>(leftIndex) * (thumbnailHeight + rowGap),
                .width = thumbnailWidth,
                .height = thumbnailHeight,
            };
            ++leftIndex;
        } else {
            workspace.rect = {
                .x = rightX,
                .y = rightY + static_cast<double>(rightIndex) * (thumbnailHeight + rowGap),
                .width = thumbnailWidth,
                .height = thumbnailHeight,
            };
            ++rightIndex;
        }

        for (auto& window : workspace.windows)
            window.rect = remap(window.rect, oldRect, workspace.rect);
    }

    return frame;
}

WorkspaceWallFrame computeRibbonFrame(
    const RadiantState& state, const MonitorSnapshot& monitor, const RadiantSize& renderSize, const WorkspaceWallOptions& options,
    WorkspaceWallFrame frame, const std::map<std::int64_t, WorkspaceSnapshot>& workspaceById,
    const std::vector<std::int64_t>& workspaceIds, std::int64_t createTargetId) {
    // Omarchy's theme picker uses one full preview surrounded by narrow, overlapping slices. Keep
    // that hierarchy here, but fill every surface with live workspace content instead of images.
    frame = computeGridFrame(state, monitor, renderSize, options, std::move(frame), workspaceById, workspaceIds, createTargetId);
    frame.carousel = true;
    frame.ribbon   = true;

    const auto selectedId = options.previewWorkspaceId > 0 ? options.previewWorkspaceId :
        monitor.activeWorkspaceId > 0 ? monitor.activeWorkspaceId : 1;
    auto selected = std::ranges::find_if(frame.workspaces, [selectedId](const WorkspaceCard& workspace) {
        return workspace.workspaceId == selectedId;
    });
    if (selected == frame.workspaces.end())
        selected = frame.workspaces.begin();
    if (selected == frame.workspaces.end())
        return frame;

    frame.previewWorkspaceId = selected->workspaceId;
    const auto selectedIndex = static_cast<std::size_t>(std::distance(frame.workspaces.begin(), selected));
    const auto referenceScale = std::max(0.42, std::min(renderSize.width / 1920.0, renderSize.height / 1080.0));
    const auto monitorAspect = monitor.geometry.size.height > 0.0 ?
        std::max(0.2, monitor.geometry.size.width / monitor.geometry.size.height) :
        std::max(0.2, renderSize.width / std::max(1.0, renderSize.height));
    const auto heroWidth  = std::min(768.0 * referenceScale, renderSize.width * 0.58);
    const auto heroHeight = std::min(heroWidth / monitorAspect, 475.0 * referenceScale);
    const LayoutRect hero{
        .x      = centered(renderSize.width, heroWidth),
        .y      = centered(renderSize.height, heroHeight),
        .width  = heroWidth,
        .height = heroHeight,
    };

    const auto bladeWidth  = std::max(54.0, 108.0 * referenceScale);
    const auto bladeHeight = std::min(heroHeight * (432.0 / 475.0), 432.0 * referenceScale);
    const auto bladeStep   = std::max(38.0, 78.0 * referenceScale);
    const auto heroGap     = std::max(5.0, 8.0 * referenceScale);
    const auto bladeY      = hero.y + centered(hero.height, bladeHeight);

    const auto remap = [](const LayoutRect& child, const LayoutRect& source, const LayoutRect& target) {
        if (source.width <= 0.0 || source.height <= 0.0)
            return child;
        return LayoutRect{
            .x      = target.x + (child.x - source.x) / source.width * target.width,
            .y      = target.y + (child.y - source.y) / source.height * target.height,
            .width  = child.width / source.width * target.width,
            .height = child.height / source.height * target.height,
        };
    };

    auto railLeft   = hero.x;
    auto railRight  = hero.x + hero.width;
    for (std::size_t index = 0; index < frame.workspaces.size(); ++index) {
        auto& workspace = frame.workspaces[index];
        const auto oldRect = workspace.rect;
        if (index == selectedIndex) {
            workspace.rect = hero;
        } else if (index < selectedIndex) {
            const auto distance = static_cast<double>(selectedIndex - index - 1);
            workspace.rect = {
                .x      = hero.x - heroGap - bladeWidth - distance * bladeStep,
                .y      = bladeY,
                .width  = bladeWidth,
                .height = bladeHeight,
            };
        } else {
            const auto distance = static_cast<double>(index - selectedIndex - 1);
            workspace.rect = {
                .x      = hero.x + hero.width + heroGap + distance * bladeStep,
                .y      = bladeY,
                .width  = bladeWidth,
                .height = bladeHeight,
            };
        }

        railLeft  = std::min(railLeft, workspace.rect.x);
        railRight = std::max(railRight, workspace.rect.x + workspace.rect.width);
        for (auto& window : workspace.windows)
            window.rect = remap(window.rect, oldRect, workspace.rect);
    }

    frame.rail.bounds = {
        .x      = std::max(0.0, railLeft - 12.0),
        .y      = std::max(0.0, bladeY - 12.0),
        .width  = std::min(renderSize.width, railRight + 12.0) - std::max(0.0, railLeft - 12.0),
        .height = std::min(renderSize.height, bladeY + bladeHeight + 12.0) - std::max(0.0, bladeY - 12.0),
    };
    frame.rail.overflowLeft  = railLeft < 0.0;
    frame.rail.overflowRight = railRight > renderSize.width;
    return frame;
}

WorkspaceWallFrame computeFocusedFrame(
    const RadiantState& state, const MonitorSnapshot& monitor, const RadiantSize& renderSize, const WorkspaceWallOptions& options,
    WorkspaceWallFrame frame, const std::map<std::int64_t, WorkspaceSnapshot>& workspaceById) {
    const auto activeId = monitor.activeWorkspaceId > 0 ? monitor.activeWorkspaceId : 1;

    std::set<std::int64_t> ids;
    for (const auto& workspace : state.workspaces) {
        if (containsPositiveWorkspaceId(workspace) && (workspace.monitorId == monitor.id || workspace.monitorId == -1))
            ids.insert(workspace.id);
    }
    if (!ids.contains(activeId))
        ids.insert(activeId);
    // A hole in the numbering is still a workspace the user can switch to, so give it an empty
    // slot rather than closing the gap. Collapsing 1/2/4 into three adjacent cards both hid
    // that 3 was reachable and shifted every card sideways as workspaces emptied out.
    // Skip any slot another monitor already owns: that workspace is reachable on its own rail,
    // and offering it here would drag it off the screen it currently lives on.
    std::set<std::int64_t> ownedElsewhere;
    for (const auto& workspace : state.workspaces) {
        if (containsPositiveWorkspaceId(workspace) && workspace.monitorId != monitor.id && workspace.monitorId != -1)
            ownedElsewhere.insert(workspace.id);
    }
    const auto highestSlot = std::min<std::int64_t>(*ids.rbegin(), maxFilledSlots);
    for (std::int64_t id = 1; id <= highestSlot; ++id) {
        if (!ownedElsewhere.contains(id))
            ids.insert(id);
    }
    std::int64_t globalMaxId = 0;
    for (const auto& workspace : state.workspaces) {
        if (containsPositiveWorkspaceId(workspace))
            globalMaxId = std::max(globalMaxId, workspace.id);
    }
    auto nextId = globalMaxId + 1;
    if (!ids.contains(nextId))
        ids.insert(nextId);

    std::vector<std::int64_t> orderedIds(ids.begin(), ids.end());
    // A monitor with an Omarchy block offers only its own ten slots. The global rules above would
    // fill the shelf with the slots of every lower block and create new workspaces past the
    // highest ID on any monitor, which lands in some other monitor's block.
    if (monitor.workspaceBlock >= 0) {
        auto slots = blockWorkspaceSlots(state, monitor, true, true);
        orderedIds = std::move(slots.ids);
        nextId = slots.createTargetId;
    }
    const auto previewId = std::ranges::find(orderedIds, options.previewWorkspaceId) != orderedIds.end() ? options.previewWorkspaceId : activeId;
    const auto previewIt = std::ranges::find(orderedIds, previewId);
    const auto previewIndex = previewIt == orderedIds.end() ? std::size_t{0} : static_cast<std::size_t>(std::distance(orderedIds.begin(), previewIt));

    const auto edgePad      = std::clamp(renderSize.width * 0.0125, 16.0, 32.0);
    const auto topPad       = std::clamp(renderSize.height * 0.022, 16.0, 32.0);
    const auto cardGap      = std::clamp(renderSize.width * 0.00625, 8.0, 14.0);
    const auto cardHeight   = std::clamp(renderSize.height * 0.145, 96.0, 168.0);
    const auto monitorWidth = std::max(1.0, monitor.geometry.size.width);
    const auto monitorHeight = std::max(1.0, monitor.geometry.size.height);
    const auto cardWidth    = cardHeight * monitorWidth / monitorHeight;
    const auto railInset    = 12.0;
    const auto railHeader   = std::max(0.0, options.railHeaderHeight);
    const auto railFooter   = std::max(0.0, options.railFooterHeight);
    const auto railHeight   = cardHeight + railInset * 2.0 + railHeader + railFooter;
    const auto totalWidth   = static_cast<double>(orderedIds.size()) * cardWidth +
        static_cast<double>(orderedIds.empty() ? 0 : orderedIds.size() - 1) * cardGap;
    const auto railWidth    = std::min(std::max(1.0, renderSize.width - edgePad * 2.0), totalWidth + railInset * 2.0);
    const auto railX        = centered(renderSize.width, railWidth);
    const auto contentLeft  = railX + railInset;
    const auto contentRight = railX + railWidth - railInset;
    const auto unclampedX   = renderSize.width / 2.0 - cardWidth / 2.0 - static_cast<double>(previewIndex) * (cardWidth + cardGap);
    const auto minimumX     = contentRight - totalWidth;
    const auto maximumX     = contentLeft;
    const auto cardsX       = totalWidth <= railWidth - railInset * 2.0 ? contentLeft + centered(railWidth - railInset * 2.0, totalWidth) :
        std::clamp(unclampedX, minimumX, maximumX);

    frame.rail = {
        .bounds        = {.x = railX, .y = topPad, .width = railWidth, .height = railHeight},
        .overflowLeft  = cardsX < contentLeft - 0.5,
        .overflowRight = cardsX + totalWidth > contentRight + 0.5,
    };

    const auto stageSidePad = std::clamp(renderSize.width * 0.033, 24.0, 72.0);
    const auto stageTop     = topPad + railHeight + std::clamp(renderSize.height * 0.042, 28.0, 48.0);
    const auto stageBottom  = std::clamp(renderSize.height * 0.065, 48.0, 72.0);
    const LayoutRect stageBounds{
        .x      = stageSidePad,
        .y      = std::min(stageTop, renderSize.height),
        .width  = std::max(0.0, renderSize.width - stageSidePad * 2.0),
        .height = std::max(0.0, renderSize.height - stageTop - stageBottom),
    };

    const auto windowsForWorkspace = [&](std::int64_t id) {
        std::vector<WindowSnapshot> windows;
        for (const auto& window : state.windows) {
            if (!window.mapped || window.workspaceId != id)
                continue;
            if (window.monitorId != monitor.id && window.monitorId != -1)
                continue;
            windows.push_back(window);
        }
        std::sort(windows.begin(), windows.end(), [](const auto& lhs, const auto& rhs) {
            if (lhs.geometry.position.y != rhs.geometry.position.y)
                return lhs.geometry.position.y < rhs.geometry.position.y;
            if (lhs.geometry.position.x != rhs.geometry.position.x)
                return lhs.geometry.position.x < rhs.geometry.position.x;
            return lhs.stableId < rhs.stableId;
        });
        return windows;
    };

    const auto mapWindow = [&](const WindowSnapshot& window, const LayoutRect& target) {
        const auto scale = std::min(target.width / monitorWidth, target.height / monitorHeight);
        const auto desktopWidth = monitorWidth * scale;
        const auto desktopHeight = monitorHeight * scale;
        const auto originX = target.x + centered(target.width, desktopWidth);
        const auto originY = target.y + centered(target.height, desktopHeight);
        const auto localX = window.geometry.position.x - monitor.geometry.position.x;
        const auto localY = window.geometry.position.y - monitor.geometry.position.y;
        return LayoutRect{
            .x      = originX + localX * scale,
            .y      = originY + localY * scale,
            .width  = std::max(1.0, window.geometry.size.width * scale),
            .height = std::max(1.0, window.geometry.size.height * scale),
        };
    };

    const auto cardForWindow = [&](const WindowSnapshot& window, const LayoutRect& target, bool groupStart = false) {
        return WindowCard{
            .stableId     = window.stableId,
            .workspaceId  = window.workspaceId,
            .rect         = target,
            .label        = labelFor(window),
            .appClass     = window.className.empty() ? "Application" : window.className,
            .floating     = window.floating,
            .fullscreen   = window.fullscreen,
            .appGroupStart = groupStart,
        };
    };

    for (std::size_t index = 0; index < orderedIds.size(); ++index) {
        const auto id = orderedIds[index];
        const LayoutRect rect{
            .x      = cardsX + static_cast<double>(index) * (cardWidth + cardGap),
            .y      = topPad + railInset + railHeader,
            .width  = cardWidth,
            .height = cardHeight,
        };
        const auto found = workspaceById.find(id);
        const auto name  = found != workspaceById.end() && !found->second.name.empty() ? found->second.name : std::to_string(id);
        WorkspaceCard card{
            .workspaceId = id,
            .number      = workspaceNumber(id, monitor.workspaceBlock),
            .name        = name,
            .rect        = rect,
            .windows     = {},
            .active      = monitor.activeWorkspaceId == id,
            .empty       = true,
            .createTarget = id == nextId,
        };

        const auto windows = windowsForWorkspace(id);
        if (!windows.empty()) {
            card.empty = false;
            const auto inner = inset(rect, 4.0);
            for (const auto& window : windows) {
                card.windows.push_back(cardForWindow(window, mapWindow(window, inner)));
            }
        }

        frame.workspaces.push_back(std::move(card));
    }

    const auto stageFound = workspaceById.find(previewId);
    frame.stage = {
        .workspaceId = previewId,
        .number      = workspaceNumber(previewId, monitor.workspaceBlock),
        .name        = stageFound != workspaceById.end() && !stageFound->second.name.empty() ? stageFound->second.name : std::to_string(previewId),
        .bounds = stageBounds,
        .windows     = {},
        .empty       = true,
    };
    auto stageWindows = windowsForWorkspace(previewId);
    if (options.mode == OverviewMode::AppExpose) {
        stageWindows.clear();
        for (const auto& window : state.windows) {
            if (!window.mapped || (window.monitorId != monitor.id && window.monitorId != -1))
                continue;
            if (!options.applicationFilter.empty() && window.className != options.applicationFilter)
                continue;
            stageWindows.push_back(window);
        }
    }

    if (options.mode == OverviewMode::Grouped || options.mode == OverviewMode::AppExpose) {
        std::sort(stageWindows.begin(), stageWindows.end(), [](const WindowSnapshot& lhs, const WindowSnapshot& rhs) {
            if (lhs.className != rhs.className)
                return lhs.className < rhs.className;
            if (lhs.workspaceId != rhs.workspaceId)
                return lhs.workspaceId < rhs.workspaceId;
            return lhs.stableId < rhs.stableId;
        });
    }

    if (options.mode == OverviewMode::AppExpose) {
        frame.stage.workspaceId = stageWindows.empty() ? previewId : stageWindows.front().workspaceId;
        frame.stage.name = options.applicationFilter.empty() ? "Application" : options.applicationFilter;
    }

    const auto gridRect = [&](const WindowSnapshot& window, std::size_t index, std::size_t count) {
        const auto [columns, rows] = gridDims(count);
        const auto gap = std::clamp(renderSize.width * 0.012, 14.0, 24.0);
        const auto header = options.mode == OverviewMode::Grouped ? 22.0 : 0.0;
        const auto cellWidth = std::max(1.0, (stageBounds.width - gap * (columns - 1)) / columns);
        const auto cellHeight = std::max(1.0, (stageBounds.height - gap * (rows - 1) - header * rows) / rows);
        const auto row = static_cast<int>(index) / columns;
        const auto col = static_cast<int>(index) % columns;
        const LayoutRect cell{
            .x = stageBounds.x + col * (cellWidth + gap),
            .y = stageBounds.y + row * (cellHeight + gap + header) + header,
            .width = cellWidth,
            .height = cellHeight,
        };
        const auto sourceWidth = std::max(1.0, window.geometry.size.width);
        const auto sourceHeight = std::max(1.0, window.geometry.size.height);
        const auto sourceAspect = sourceWidth / sourceHeight;
        // Grouped and Exposé grids get a tighter fit than the spatial stage: these cells are
        // uniform, so the extra breathing room only read as wasted space.
        const auto availableWidth = std::max(1.0, cell.width * 0.985);
        const auto availableHeight = std::max(1.0, cell.height * 0.96);
        const auto [width, height] = aspectFit(sourceAspect, availableWidth, availableHeight);
        return LayoutRect{
            .x = cell.x + centered(cell.width, width),
            .y = cell.y + centered(cell.height, height),
            .width = width,
            .height = height,
        };
    };

    // Fits a window into a slot without cropping, centred, preserving its aspect ratio.
    const auto fittedRect = [](const WindowSnapshot& window, const LayoutRect& slot, double fill) {
        const auto sourceAspect = std::max(1.0, window.geometry.size.width) / std::max(1.0, window.geometry.size.height);
        const auto availableWidth = std::max(1.0, slot.width * fill);
        const auto availableHeight = std::max(1.0, slot.height * fill);
        const auto [width, height] = aspectFit(sourceAspect, availableWidth, availableHeight);
        return LayoutRect{
            .x = slot.x + centered(slot.width, width),
            .y = slot.y + centered(slot.height, height),
            .width = width,
            .height = height,
        };
    };

    const auto spatialRect = [&](const WindowSnapshot& window, std::size_t index, std::size_t count) {
        const auto [columns, rows] = gridDims(count);
        const auto outerInset = std::clamp(std::min(stageBounds.width, stageBounds.height) * 0.035, 18.0, 40.0);
        const auto content = inset(stageBounds, outerInset);
        const auto gap = std::clamp(renderSize.width * 0.014, 18.0, 28.0);
        const auto labelReserve = renderSize.height >= 400.0 ? 34.0 : 0.0;
        const auto cellWidth = std::max(1.0, (content.width - gap * static_cast<double>(columns - 1)) / columns);
        const auto cellHeight = std::max(1.0, (content.height - gap * static_cast<double>(rows - 1)) / rows);
        const auto row = static_cast<int>(index) / columns;
        const auto column = static_cast<int>(index) % columns;
        const auto rowStart = static_cast<std::size_t>(row) * static_cast<std::size_t>(columns);
        const auto itemsInRow = std::min(static_cast<std::size_t>(columns), count - rowStart);
        const auto rowWidth = static_cast<double>(itemsInRow) * cellWidth + static_cast<double>(itemsInRow - 1) * gap;
        const auto rowX = content.x + centered(content.width, rowWidth);
        const LayoutRect cell{
            .x = rowX + static_cast<double>(column) * (cellWidth + gap),
            .y = content.y + static_cast<double>(row) * (cellHeight + gap),
            .width = cellWidth,
            .height = cellHeight,
        };

        // Keep each window in a non-overlapping cell, but salt its scale and
        // position by stable ID. This produces the relaxed, spatial rhythm of
        // Expose without making targets jump between overview sessions.
        const auto scaleNoise = stableNoise(window.stableId, 0x51a7U);
        const auto xNoise = stableNoise(window.stableId, 0x8d31U);
        const auto yNoise = stableNoise(window.stableId, 0xc247U);
        const auto density = count == 1 ? 0.80 : 0.80 + scaleNoise * 0.14;
        const auto availableWidth = std::max(1.0, cell.width * density);
        const auto availableHeight = std::max(1.0, (cell.height - labelReserve) * density);
        const auto sourceWidth = std::max(1.0, window.geometry.size.width);
        const auto sourceHeight = std::max(1.0, window.geometry.size.height);
        const auto sourceAspect = sourceWidth / sourceHeight;
        const auto [width, height] = aspectFit(sourceAspect, availableWidth, availableHeight);

        const auto usableHeight = std::max(1.0, cell.height - labelReserve);
        const auto freeX = std::max(0.0, cell.width - width);
        const auto freeY = std::max(0.0, usableHeight - height);
        const auto wave = (static_cast<int>(index + static_cast<std::size_t>(window.stableId)) % 2 == 0 ? -1.0 : 1.0) *
            std::min(12.0, freeY * 0.24);
        const auto x = std::clamp(cell.x + centered(cell.width, width) + (xNoise - 0.5) * freeX * 0.72,
            cell.x, std::max(cell.x, cell.x + cell.width - width));
        const auto y = std::clamp(cell.y + centered(usableHeight, height) + (yNoise - 0.5) * freeY * 0.62 + wave,
            cell.y, std::max(cell.y, cell.y + usableHeight - height));

        return LayoutRect{
            .x = x,
            .y = y,
            .width = width,
            .height = height,
        };
    };

    const auto deckRect = [&](const WindowSnapshot& window, std::size_t index, std::size_t count) {
        const auto content = inset(stageBounds, std::clamp(std::min(stageBounds.width, stageBounds.height) * 0.025, 14.0, 28.0));
        if (count <= 1)
            return fittedRect(window, content, 0.88);

        const auto gap       = std::clamp(renderSize.width * 0.010, 14.0, 22.0);
        const auto heroWidth = std::max(1.0, content.width * 0.60);
        if (index == 0) {
            const LayoutRect hero{.x = content.x, .y = content.y, .width = heroWidth, .height = content.height};
            return fittedRect(window, hero, 0.96);
        }

        const auto sideCount = count - 1;
        const auto [columns, rows] = gridDims(sideCount);
        const auto sideX      = content.x + heroWidth + gap;
        const auto sideWidth  = std::max(1.0, content.width - heroWidth - gap);
        const auto slotWidth  = std::max(1.0, (sideWidth - gap * (columns - 1)) / columns);
        const auto slotHeight = std::max(1.0, (content.height - gap * (rows - 1)) / rows);
        const auto sideIndex  = index - 1;
        const auto row        = static_cast<int>(sideIndex) / columns;
        const auto column     = static_cast<int>(sideIndex) % columns;
        const LayoutRect slot{
            .x = sideX + column * (slotWidth + gap),
            .y = content.y + row * (slotHeight + gap),
            .width = slotWidth,
            .height = slotHeight,
        };
        return fittedRect(window, slot, 0.94);
    };

    // Grouped mode gives each application its own shelf: a titled container holding that app's
    // windows. That container is the thing Spatial never draws, so the two modes read apart at
    // a glance instead of differing only by how the same cards are scattered.
    if (options.mode == OverviewMode::Grouped && !stageWindows.empty()) {
        std::vector<std::pair<std::string, std::vector<const WindowSnapshot*>>> groups;
        for (const auto& window : stageWindows) {
            if (groups.empty() || groups.back().first != window.className)
                groups.emplace_back(window.className, std::vector<const WindowSnapshot*>{});
            groups.back().second.push_back(&window);
        }

        const auto groupCount = groups.size();
        const auto [columns, rows] = gridDims(groupCount);

        // Grouping is carried entirely by proximity: the gap between applications is several
        // times the gap between one application's windows, so the clusters read on their own
        // without a container, tint, or header.
        const auto gap        = std::clamp(renderSize.width * 0.030, 52.0, 104.0);
        const auto innerGap   = std::clamp(renderSize.width * 0.0035, 6.0, 12.0);
        const auto cellWidth  = std::max(1.0, (stageBounds.width - gap * (columns - 1)) / columns);
        const auto cellHeight = std::max(1.0, (stageBounds.height - gap * (rows - 1)) / rows);

        for (std::size_t groupIndex = 0; groupIndex < groupCount; ++groupIndex) {
            const auto row = static_cast<int>(groupIndex) / columns;
            const auto col = static_cast<int>(groupIndex) % columns;
            const LayoutRect container{
                .x      = stageBounds.x + col * (cellWidth + gap),
                .y      = stageBounds.y + row * (cellHeight + gap),
                .width  = cellWidth,
                .height = cellHeight,
            };

            const auto& inner = container;

            const auto count        = groups[groupIndex].second.size();
            const auto [innerColumns, innerRows] = gridDims(count);
            const auto slotWidth    = std::max(1.0, (inner.width - innerGap * (innerColumns - 1)) / innerColumns);
            const auto slotHeight   = std::max(1.0, (inner.height - innerGap * (innerRows - 1)) / innerRows);

            for (std::size_t i = 0; i < count; ++i) {
                // Row/column are deliberately truncating integer division; keep them in int
                // variables so the intent is explicit rather than buried in a float expression.
                const auto index       = static_cast<int>(i);
                const auto innerColumn = index % innerColumns;
                const auto innerRow    = index / innerColumns;
                const LayoutRect slot{
                    .x      = inner.x + innerColumn * (slotWidth + innerGap),
                    .y      = inner.y + innerRow * (slotHeight + innerGap),
                    .width  = slotWidth,
                    .height = slotHeight,
                };
                frame.stage.empty = false;
                frame.stage.windows.push_back(cardForWindow(*groups[groupIndex].second[i], fittedRect(*groups[groupIndex].second[i], slot, 0.96), i == 0));
            }
        }

        return frame;
    }

    for (std::size_t index = 0; index < stageWindows.size(); ++index) {
        const auto& window = stageWindows[index];
        frame.stage.empty = false;
        const auto rect = options.mode == OverviewMode::Spatial ? spatialRect(window, index, stageWindows.size()) :
            options.mode == OverviewMode::Deck ? deckRect(window, index, stageWindows.size()) :
                                                gridRect(window, index, stageWindows.size());
        frame.stage.windows.push_back(cardForWindow(window, rect, false));
    }

    return frame;
}

} // namespace

WorkspaceWallFrame WorkspaceWallLayout::compute(
    const RadiantState& state,
    const MonitorSnapshot& monitor,
    const RadiantSize& renderSize,
    const WorkspaceWallOptions& options) const {
    WorkspaceWallFrame frame{
        .monitorId   = monitor.id,
        .bounds      = {.x = 0.0, .y = 0.0, .width = renderSize.width, .height = renderSize.height},
        .workspaces  = {},
        .rail               = {},
        .stage              = {},
        .focusedStage       = options.focusedStage,
        .carousel           = options.carousel,
        .ribbon             = options.ribbon,
        .previewWorkspaceId = options.previewWorkspaceId,
    };

    std::int64_t maxWorkspaceId = std::max(1, options.minimumWorkspaceSlots);
    std::map<std::int64_t, WorkspaceSnapshot> workspaceById;

    for (const auto& workspace : state.workspaces) {
        if (!containsPositiveWorkspaceId(workspace))
            continue;

        if (workspace.monitorId != monitor.id && workspace.monitorId != -1)
            continue;

        workspaceById[workspace.id] = workspace;
        // Clamped rather than narrowed: a huge live ID must not become the slot count, and
        // static_cast<int> of one past INT_MAX is implementation defined.
        maxWorkspaceId = std::max(maxWorkspaceId, std::min<std::int64_t>(workspace.id, maxFilledSlots));
    }

    if (options.focusedStage)
        return computeFocusedFrame(state, monitor, renderSize, options, std::move(frame), workspaceById);

    if (options.carousel || options.ribbon) {
        std::set<std::int64_t> ids;
        for (const auto& workspaceEntry : workspaceById)
            ids.insert(workspaceEntry.first);
        if (monitor.activeWorkspaceId > 0)
            ids.insert(monitor.activeWorkspaceId);

        std::int64_t globalMaxId = 0;
        for (const auto& workspace : state.workspaces) {
            if (!containsPositiveWorkspaceId(workspace))
                continue;
            globalMaxId = std::max(globalMaxId, workspace.id);
        }

        if (ids.empty())
            ids.insert(1);
        const auto highestVisibleId = *ids.rbegin();
        const auto createTargetId = std::max(globalMaxId, highestVisibleId) + 1;
        ids.insert(createTargetId);

        std::vector<std::int64_t> workspaceIds(ids.begin(), ids.end());
        auto                      createId = createTargetId;
        if (monitor.workspaceBlock >= 0) {
            auto slots   = blockWorkspaceSlots(state, monitor, false, true);
            workspaceIds = std::move(slots.ids);
            createId = slots.createTargetId;
        }
        if (options.ribbon)
            return computeRibbonFrame(
                state, monitor, renderSize, options, std::move(frame), workspaceById, workspaceIds, createId);
        return computeCarouselFrame(
            state, monitor, renderSize, options, std::move(frame), workspaceById, workspaceIds, createId);
    }

    std::vector<std::int64_t> workspaceIds;
    workspaceIds.reserve(static_cast<std::size_t>(maxWorkspaceId));
    for (std::int64_t id = 1; id <= maxWorkspaceId; ++id)
        workspaceIds.push_back(id);
    if (monitor.workspaceBlock >= 0)
        workspaceIds = blockWorkspaceSlots(state, monitor, true, false, options.minimumWorkspaceSlots).ids;

    return computeGridFrame(state, monitor, renderSize, options, std::move(frame), workspaceById, workspaceIds);
}

} // namespace hypr_radiant
