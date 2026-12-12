#pragma once

#include <hypr-radiant/RadiantState.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Omarchy 4.5 gives every monitor workspaces 1-10 of its own. Hyprland still numbers workspaces
// globally, so each monitor owns a block of ten IDs (block 0 is 1-10, block 1 is 11-20, ...) and
// the desktop shows the position inside the block, the slot, rather than the ID. Omarchy records
// which monitor owns which block in a state file; these helpers read it and translate between
// the two numberings so the overview offers and labels the same workspaces the bar does.
namespace hypr_radiant {

inline constexpr std::int64_t WORKSPACE_BLOCK_SLOTS = 10;

[[nodiscard]] constexpr std::int64_t blockOfWorkspace(std::int64_t id) noexcept {
    return id > 0 ? (id - 1) / WORKSPACE_BLOCK_SLOTS : -1;
}

[[nodiscard]] constexpr std::int64_t slotOfWorkspace(std::int64_t id) noexcept {
    return id > 0 ? (id - 1) % WORKSPACE_BLOCK_SLOTS + 1 : id;
}

[[nodiscard]] constexpr std::int64_t firstWorkspaceOfBlock(std::int64_t block) noexcept {
    return block * WORKSPACE_BLOCK_SLOTS + 1;
}

[[nodiscard]] constexpr std::int64_t lastWorkspaceOfBlock(std::int64_t block) noexcept {
    return (block + 1) * WORKSPACE_BLOCK_SLOTS;
}

/// The number the user knows a workspace by: its slot on a monitor with a block, its ID otherwise.
[[nodiscard]] constexpr std::int64_t workspaceNumber(std::int64_t id, std::int64_t block) noexcept {
    return block >= 0 ? slotOfWorkspace(id) : id;
}

/// The workspace a number key means on a monitor: that slot of its block, or the plain ID.
[[nodiscard]] constexpr std::int64_t workspaceForNumber(std::int64_t number, std::int64_t block) noexcept {
    return block >= 0 ? firstWorkspaceOfBlock(block) + number - 1 : number;
}

/// Parses Omarchy's `monitor-workspaces` state file into connector -> block. Each line is
/// `block<TAB>connector<TAB>identity`; the connector is empty for a monitor that is unplugged.
[[nodiscard]] inline std::map<std::string, std::int64_t> parseMonitorWorkspaceBlocks(std::string_view contents) {
    std::map<std::string, std::int64_t> blocks;

    while (!contents.empty()) {
        const auto lineEnd = contents.find('\n');
        const auto line    = contents.substr(0, lineEnd);
        contents           = lineEnd == std::string_view::npos ? std::string_view{} : contents.substr(lineEnd + 1);

        const auto firstTab = line.find('\t');
        if (firstTab == std::string_view::npos)
            continue;
        const auto secondTab = line.find('\t', firstTab + 1);
        if (secondTab == std::string_view::npos)
            continue;

        const auto   blockText = line.substr(0, firstTab);
        const auto   connector = line.substr(firstTab + 1, secondTab - firstTab - 1);
        std::int64_t block     = -1;
        const auto   parsed    = std::from_chars(blockText.data(), blockText.data() + blockText.size(), block);
        if (parsed.ec != std::errc{} || parsed.ptr != blockText.data() + blockText.size() || block < 0 || connector.empty())
            continue;

        blocks[std::string{connector}] = block;
    }

    return blocks;
}

[[nodiscard]] inline std::filesystem::path monitorWorkspaceBlocksPath() {
    if (const auto* stateHome = std::getenv("XDG_STATE_HOME"); stateHome && *stateHome)
        return std::filesystem::path{stateHome} / "omarchy" / "monitor-workspaces";
    if (const auto* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path{home} / ".local" / "state" / "omarchy" / "monitor-workspaces";
    return {};
}

/// Empty when the file is missing, which is every desktop other than Omarchy 4.5 and later.
[[nodiscard]] inline std::map<std::string, std::int64_t> loadMonitorWorkspaceBlocks() {
    const auto path = monitorWorkspaceBlocksPath();
    if (path.empty())
        return {};
    std::ifstream file{path};
    if (!file)
        return {};
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return parseMonitorWorkspaceBlocks(buffer.str());
}

struct WorkspaceSlots {
    /// The monitor's own workspaces in slot order, then guests, then the create target.
    std::vector<std::int64_t> ids;
    std::int64_t              createTargetId = -1;
};

/// The workspaces to offer on a monitor that owns a block.
///
/// Own workspaces come first. With `fillGaps`, every slot up to the highest in use (and at least
/// `minimumSlots`) is offered, so an empty slot between two used ones stays reachable. Guests,
/// workspaces from another block that currently live here because their monitor is unplugged,
/// follow in ID order, as the bar lists them. The create target is the first free slot after the
/// monitor's own workspaces; a full block has none.
[[nodiscard]] inline WorkspaceSlots blockWorkspaceSlots(
    const RadiantState& state, const MonitorSnapshot& monitor, bool fillGaps, bool offerCreate, std::int64_t minimumSlots = 0) {
    const auto block = monitor.workspaceBlock;
    const auto first = firstWorkspaceOfBlock(block);
    const auto last  = lastWorkspaceOfBlock(block);

    std::set<std::int64_t> own;
    std::set<std::int64_t> guests;
    std::set<std::int64_t> elsewhere;
    const auto             place = [&](std::int64_t id) { (blockOfWorkspace(id) == block ? own : guests).insert(id); };

    for (const auto& workspace : state.workspaces) {
        if (workspace.id <= 0 || workspace.special)
            continue;
        if (workspace.monitorId == monitor.id || workspace.monitorId == -1)
            place(workspace.id);
        else
            elsewhere.insert(workspace.id);
    }
    if (monitor.activeWorkspaceId > 0)
        place(monitor.activeWorkspaceId);

    const auto highestOwn = own.empty() ? first - 1 : *own.rbegin();
    if (fillGaps || minimumSlots > 0) {
        const auto fillTo = std::min(last, std::max(fillGaps ? highestOwn : first - 1, first + minimumSlots - 1));
        for (auto id = first; id <= fillTo; ++id) {
            if (!elsewhere.contains(id))
                own.insert(id);
        }
    }

    WorkspaceSlots slots;
    slots.ids.assign(own.begin(), own.end());
    slots.ids.insert(slots.ids.end(), guests.begin(), guests.end());

    if (offerCreate) {
        auto candidate = (own.empty() ? first - 1 : *own.rbegin()) + 1;
        while (candidate <= last && elsewhere.contains(candidate))
            ++candidate;
        if (candidate <= last) {
            slots.createTargetId = candidate;
            slots.ids.push_back(candidate);
        }
    }

    return slots;
}

} // namespace hypr_radiant
