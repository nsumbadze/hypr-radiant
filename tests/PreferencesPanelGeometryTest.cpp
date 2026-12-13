#include <hypr-radiant/overview/PreferencesPanelGeometry.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>

using namespace hypr_radiant;

namespace {

void centersPreferredPanelOnLargeMonitor() {
    const auto frame = computePreferencesPanel({.width = 1920.0, .height = 1080.0});
    assert(frame.panel.width == 720.0);
    assert(frame.panel.height == 542.0);
    assert(frame.panel.x == 600.0);
    assert(frame.panel.y == 269.0);
}

void wallAndCarouselOmitWindowArrangement() {
    const auto frame = computePreferencesPanel({.width = 1920.0, .height = 1080.0}, false);
    assert(frame.panel.height == 422.0);
    assert(frame.rows.size() == 5);
    assert(frame.options.size() == 26);
    assert(std::ranges::none_of(frame.rows, [](const PreferenceRow& row) {
        return row.control == PreferenceControl::WindowView;
    }));
    assert(std::ranges::none_of(frame.options, [](const PreferenceOption& option) {
        return option.control == PreferenceControl::WindowView;
    }));
}

void staysInsideSmallMonitor() {
    const auto frame = computePreferencesPanel({.x = 100.0, .y = 50.0, .width = 500.0, .height = 360.0});
    assert(frame.panel.x >= 100.0);
    assert(frame.panel.y >= 50.0);
    assert(frame.panel.x + frame.panel.width <= 600.0);
    assert(frame.panel.y + frame.panel.height <= 410.0);
}

void identifiesEveryControl() {
    const auto frame = computePreferencesPanel({.width = 1280.0, .height = 720.0});
    assert(containsPreferencesPanel(frame, frame.panel.x, frame.panel.y));
    assert(containsPreferencesPanel(frame, frame.panel.x + frame.panel.width - 1.0,
        frame.panel.y + frame.panel.height - 1.0));
    assert(!containsPreferencesPanel(frame, frame.panel.x - 1.0, frame.panel.y));
    assert(!containsPreferencesPanel(frame, frame.panel.x, frame.panel.y + frame.panel.height));
    for (const auto& row : frame.rows) {
        assert(hitTestPreferencesPanel(frame, row.rect.x + 4.0, row.rect.y + 4.0).control == row.control);
    }
    for (const auto& option : frame.options) {
        const PreferenceHit expected{.control = option.control, .value = option.value};
        assert(hitTestPreferencesPanel(frame, option.rect.x + 2.0, option.rect.y + 2.0) == expected);
    }
    assert(hitTestPreferencesPanel(frame, frame.closeButton.x + 2.0, frame.closeButton.y + 2.0).control == PreferenceControl::Close);
    assert(hitTestPreferencesPanel(frame, frame.appExposeButton.x + 2.0, frame.appExposeButton.y + 2.0).control == PreferenceControl::AppExpose);
    assert(hitTestPreferencesPanel(frame, 0.0, 0.0).control == PreferenceControl::None);
}

void presentsInstalledThemesAsACompactSelector() {
    constexpr auto themeCount = 28;
    const auto frame = computePreferencesPanel({.width = 1920.0, .height = 1080.0}, true, themeCount);
    assert(frame.panel.width == 820.0);
    assert(frame.panel.height == 602.0);
    assert(frame.panel.x == 550.0);
    assert(frame.panel.y == 239.0);
    assert(frame.nativeThemesPane.width == 0.0);
    assert(frame.rows.size() == 8);
    assert(frame.rows.back().control == PreferenceControl::NativeTheme);
    assert(frame.appExposeButton.y > frame.rows.back().rect.y + frame.rows.back().rect.height);

    const auto nativeThemeCount = std::ranges::count_if(frame.options, [](const PreferenceOption& option) {
        return option.control == PreferenceControl::NativeTheme;
    });
    assert(nativeThemeCount == 3);
    const auto previousTheme = std::ranges::find_if(frame.options, [](const PreferenceOption& option) {
        return option.control == PreferenceControl::NativeTheme && option.value == 0;
    });
    const auto selectedTheme = std::ranges::find_if(frame.options, [](const PreferenceOption& option) {
        return option.control == PreferenceControl::NativeTheme && option.value == 1;
    });
    const auto nextTheme = std::ranges::find_if(frame.options, [](const PreferenceOption& option) {
        return option.control == PreferenceControl::NativeTheme && option.value == 2;
    });
    assert(previousTheme != frame.options.end());
    assert(selectedTheme != frame.options.end());
    assert(nextTheme != frame.options.end());
    assert(selectedTheme->rect.width > previousTheme->rect.width);
    assert(selectedTheme->rect.width > nextTheme->rect.width);
    assert(hitTestPreferencesPanel(frame, nextTheme->rect.x + 2.0, nextTheme->rect.y + 2.0) ==
           (PreferenceHit{.control = PreferenceControl::NativeTheme, .value = 2}));
}

void fontControlsStayClickable() {
    for (const auto size : {LayoutRect{0, 0, 500, 360}, LayoutRect{0, 0, 1600, 900}, LayoutRect{0, 0, 2560, 1440}}) {
        for (double scale : {0.75, 1.0, 1.25, 2.0}) {
            const auto frame = computePreferencesPanel(size, true, 10, scale);
            assert(frame.panel.width <= size.width && frame.panel.height <= size.height);
            assert(frame.appExposeButton.height >= 15.0);
            assert(frame.appExposeButton.y >= frame.rows.back().rect.y + frame.rows.back().rect.height);
            int buttons = 0;
            for (const auto& option : frame.options) {
                const auto& box = option.rect;
                assert(box.width > 0 && box.height > 0 && box.y + box.height <= frame.appExposeButton.y);
                const auto hit = hitTestPreferencesPanel(frame, box.x + box.width / 2, box.y + box.height / 2);
                assert(hit.control == option.control && hit.value == option.value);
                if (option.control == PreferenceControl::FontSize)
                    ++buttons;
            }
            assert(buttons == 7);
        }
    }
}

void keepsStageRowsOrderedAndFitsSmallMonitors() {
    const auto frame = computePreferencesPanel({.width = 500.0, .height = 360.0}, true, 28);
    const std::array expected{
        PreferenceControl::WorkspaceView,
        PreferenceControl::WindowView,
        PreferenceControl::Shelf,
        PreferenceControl::WindowNavigation,
        PreferenceControl::Motion,
        PreferenceControl::FontSize,
        PreferenceControl::Chrome,
        PreferenceControl::NativeTheme,
    };
    assert(frame.rows.size() == expected.size());
    assert(frame.rows.front().rect.y >= frame.closeButton.y + frame.closeButton.height);
    for (std::size_t index = 0; index < expected.size(); ++index)
        assert(frame.rows[index].control == expected[index]);
    assert(frame.appExposeButton.y >= frame.rows.back().rect.y + frame.rows.back().rect.height);
    assert(frame.appExposeButton.y + frame.appExposeButton.height <= frame.panel.y + frame.panel.height);
}

} // namespace

int main() {
    fontControlsStayClickable();
    centersPreferredPanelOnLargeMonitor();
    staysInsideSmallMonitor();
    wallAndCarouselOmitWindowArrangement();
    identifiesEveryControl();
    presentsInstalledThemesAsACompactSelector();
    keepsStageRowsOrderedAndFitsSmallMonitors();
    std::cout << "PreferencesPanelGeometryTest passed\n";
    return 0;
}
