#pragma once

#include <hypr-radiant/config/FontScale.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace hypr_radiant {

enum class WorkspaceViewPreference {
    FollowConfig,
    Stage,
    WorkspaceWall,
    Carousel,
    Ribbon,
};

enum class WindowViewPreference {
    Spatial,
    Grouped,
    Deck,
};

enum class MotionPreference {
    FollowConfig,
    Quattro,
    Cyberpunk,
    Tron,
    Elegant,
    Reduced,
    Off,
};

// The settings panel lists these in declaration order, so new values go at the end.
enum class ChromePreference { FollowConfig,
    Radiant,
    Native,
    Flat,
    Omarchy };
enum class ShelfPreference { FollowConfig,
    Auto,
    Always,
    Hidden };
enum class WindowNavigationPreference { FollowConfig,
    List,
    Spatial };

[[nodiscard]] constexpr bool usesSpatialNavigation(WindowNavigationPreference preference, bool configuredSpatial) {
    return preference == WindowNavigationPreference::FollowConfig ? configuredSpatial : preference == WindowNavigationPreference::Spatial;
}

[[nodiscard]] std::string_view preferenceSourceLabel(bool followsConfig, bool nativeUnavailable = false);

struct PreferencesState {
    WorkspaceViewPreference workspaceView = WorkspaceViewPreference::FollowConfig;
    WindowViewPreference    windowView    = WindowViewPreference::Spatial;
    MotionPreference motion = MotionPreference::FollowConfig;
    ChromePreference chrome = ChromePreference::FollowConfig;
    ShelfPreference  shelf  = ShelfPreference::FollowConfig;
    WindowNavigationPreference windowNavigation = WindowNavigationPreference::FollowConfig;
    /// Empty follows the desktop's active Omarchy theme. Otherwise this is an installed theme
    /// slug whose palette is applied to Radiant only.
    std::string nativeTheme;
    int fontPercent = 0;

    bool operator==(const PreferencesState&) const = default;
};

enum class PreferenceUpdate { None,
    Repaint,
    RebuildLayout };
[[nodiscard]] PreferenceUpdate preferenceUpdate(const PreferencesState& before, const PreferencesState& after);

[[nodiscard]] PreferencesState parsePreferences(std::string_view contents);
[[nodiscard]] std::string      serializePreferences(const PreferencesState& preferences);
[[nodiscard]] std::filesystem::path defaultPreferencesPath();

class PreferencesStore {
  public:
    explicit PreferencesStore(std::filesystem::path path = defaultPreferencesPath());

    void load();
    [[nodiscard]] bool save() const;

    [[nodiscard]] const PreferencesState& state() const noexcept;
    [[nodiscard]] PreferencesState&       state() noexcept;
    [[nodiscard]] const std::filesystem::path& path() const noexcept;

  private:
    std::filesystem::path m_path;
    PreferencesState      m_state;
};

[[nodiscard]] std::string_view label(WorkspaceViewPreference preference);
[[nodiscard]] std::string_view label(WindowViewPreference preference);
[[nodiscard]] std::string_view label(MotionPreference preference);
[[nodiscard]] std::string_view label(ChromePreference preference);
[[nodiscard]] std::string_view label(ShelfPreference preference);
[[nodiscard]] std::string_view label(WindowNavigationPreference preference);

} // namespace hypr_radiant
