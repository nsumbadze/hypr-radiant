#pragma once

#include <hypr-radiant/OverviewTarget.hpp>
#include <hypr-radiant/RadiantState.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace hypr_radiant {

enum class SearchSuggestionKind {
    Application,
    Window,
    Workspace,
};

struct SearchSuggestion {
    SearchSuggestionKind kind = SearchSuggestionKind::Window;
    OverviewTarget       target;
    std::string          label;
    std::string          context;
    std::string          appClass;
    std::size_t          windowCount = 0;
    /// For a workspace: the number it is shown as, which is its slot on a monitor with a block.
    std::int64_t         number      = -1;
};

[[nodiscard]] std::vector<SearchSuggestion> buildSearchSuggestions(const RadiantState& state, std::string_view query);

} // namespace hypr_radiant
