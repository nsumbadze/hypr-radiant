#include <hypr-radiant/config/ShellTokens.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>

namespace hypr_radiant {
namespace {

std::string_view trim(std::string_view value) {
    constexpr std::string_view whitespace = " \t\r\n";
    const auto                 first      = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos)
        return {};
    const auto last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1);
}

// The value of a `key = value` line: the quoted string, or the bare token before any comment.
std::string_view tomlValue(std::string_view value) {
    value = trim(value);
    if (value.empty())
        return {};
    if (value.front() == '"' || value.front() == '\'') {
        const auto end = value.find(value.front(), 1);
        return end == std::string_view::npos ? std::string_view{} : value.substr(1, end - 1);
    }
    return trim(value.substr(0, value.find('#')));
}

using RawValues = std::map<std::string, std::string, std::less<>>;

RawValues readValues(std::string_view contents) {
    RawValues values;
    std::string section;
    while (!contents.empty()) {
        const auto lineEnd = contents.find('\n');
        const auto line    = trim(contents.substr(0, lineEnd));
        contents           = lineEnd == std::string_view::npos ? std::string_view{} : contents.substr(lineEnd + 1);

        if (line.empty() || line.front() == '#')
            continue;
        if (line.front() == '[') {
            const auto close = line.find(']');
            section          = close == std::string_view::npos ? std::string{} : std::string{trim(line.substr(1, close - 1))};
            continue;
        }
        const auto separator = line.find('=');
        if (separator == std::string_view::npos || section.empty())
            continue;
        const auto key   = trim(line.substr(0, separator));
        const auto value = tomlValue(line.substr(separator + 1));
        if (key.empty() || value.empty())
            continue;
        values.insert_or_assign(section + "." + std::string{key}, std::string{value});
    }
    return values;
}

// A colour, following references to other keys. A gradient ("#a #b 45deg") gives its first stop.
std::optional<RadiantRgba> colorAt(const RawValues& values, std::string_view key, int depth = 0) {
    const auto found = values.find(key);
    if (found == values.end() || depth > 4)
        return std::nullopt;

    const auto value     = trim(found->second);
    const auto firstStop = value.substr(0, value.find_first_of(" \t,"));
    if (const auto parsed = parseAccentColor(firstStop))
        return parsed;
    return colorAt(values, value, depth + 1);
}

std::optional<float> numberAt(const RawValues& values, std::string_view key) {
    const auto found = values.find(key);
    if (found == values.end())
        return std::nullopt;
    float number = 0.0F;
    const auto text   = trim(found->second);
    const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
        return std::nullopt;
    return number;
}

std::optional<std::string> readFile(const std::filesystem::path& path) {
    std::ifstream file{path};
    if (!file)
        return std::nullopt;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

} // namespace

ShellTokens defaultShellTokens(const OmarchyPalette& palette) {
    ShellTokens tokens;
    tokens.popupBackground               = palette.background;
    tokens.popupBorder                   = palette.accent;
    tokens.tooltipBackground             = palette.background;
    tokens.tooltipBackground.alpha       = 0.97F;
    tokens.tooltipBorder                 = palette.foreground;
    tokens.menuBackground                = palette.background;
    tokens.menuBorder                    = palette.foreground;
    tokens.menuSelectedText              = palette.accent;
    tokens.selectedPreviewBorder         = palette.accent;
    tokens.unselectedPreviewBorder       = palette.foreground;
    tokens.unselectedPreviewBorder.alpha = 0.28F;
    return tokens;
}

ShellTokens parseShellTokens(std::string_view contents, const OmarchyPalette& palette) {
    auto       tokens = defaultShellTokens(palette);
    const auto values = readValues(contents);
    if (values.empty())
        return tokens;

    const auto alpha = [&](std::string_view key, float& target) {
        if (const auto number = numberAt(values, key)) {
            target        = std::clamp(*number, 0.0F, 1.0F);
            tokens.loaded = true;
        }
    };
    const auto width = [&](std::string_view key, int& target) {
        if (const auto number = numberAt(values, key)) {
            target        = std::clamp(static_cast<int>(*number + 0.5F), 0, 8);
            tokens.loaded = true;
        }
    };
    // A colour key and the `-alpha` key beside it, which replaces the colour's own alpha.
    const auto color = [&](std::string_view key, RadiantRgba& target, std::string_view alphaKey = {}) {
        if (const auto parsed = colorAt(values, key)) {
            const auto previousAlpha = target.alpha;
            target        = *parsed;
            target.alpha             = alphaKey.empty() ? parsed->alpha : previousAlpha;
            tokens.loaded = true;
        }
        if (!alphaKey.empty())
            alpha(alphaKey, target.alpha);
    };

    alpha("controls.normal-fill-alpha", tokens.normalFill);
    alpha("controls.normal-border-alpha", tokens.normalBorder);
    width("controls.normal-border-width", tokens.normalBorderWidth);
    alpha("controls.hover-cursor-fill-alpha", tokens.hoverFill);
    alpha("controls.hover-cursor-border-alpha", tokens.hoverBorder);
    width("controls.hover-cursor-border-width", tokens.hoverBorderWidth);
    alpha("controls.selected-fill-alpha", tokens.selectedFill);
    alpha("controls.pressed-fill-alpha", tokens.pressedFill);

    color("popups.background", tokens.popupBackground, "popups.background-alpha");
    color("popups.border", tokens.popupBorder, "popups.border-alpha");
    width("popups.border-width", tokens.popupBorderWidth);

    color("tooltip.background", tokens.tooltipBackground, "tooltip.background-alpha");
    color("tooltip.border", tokens.tooltipBorder, "tooltip.border-alpha");

    color("menu.background", tokens.menuBackground, "menu.background-alpha");
    color("menu.border", tokens.menuBorder, "menu.border-alpha");
    color("menu.selected-text", tokens.menuSelectedText);
    alpha("menu.selected-background-alpha", tokens.menuSelectedFill);
    alpha("menu.scrim-alpha", tokens.scrimAlpha);

    color("image-picker.selected-border", tokens.selectedPreviewBorder, "image-picker.selected-border-alpha");
    color("image-picker.unselected-border", tokens.unselectedPreviewBorder, "image-picker.unselected-border-alpha");

    if (const auto base = numberAt(values, "font.base-size")) {
        tokens.fontBaseSize = std::clamp(static_cast<int>(*base + 0.5F), 8, 24);
        tokens.loaded = true;
    }
    if (const auto scale = numberAt(values, "spacing.scale")) {
        tokens.spacingScale = std::clamp(*scale, 0.5F, 2.0F);
        tokens.loaded = true;
    }
    return tokens;
}

ShellTokens loadShellTokens(std::string_view themeSlug, const OmarchyPalette& palette) {
    if (!themeSlug.empty()) {
        const auto themes = installedOmarchyThemes();
        const auto theme  = std::ranges::find(themes, themeSlug, &OmarchyTheme::slug);
        if (theme != themes.end()) {
            for (const auto& path : std::array{theme->userPath, theme->stockPath}) {
                if (path.empty())
                    continue;
                if (const auto contents = readFile(path / "shell.toml"))
                    return parseShellTokens(*contents, palette);
            }
        }
        return defaultShellTokens(palette);
    }

    const auto colors = omarchyPalettePath();
    if (colors.empty())
        return defaultShellTokens(palette);
    if (const auto contents = readFile(std::filesystem::path{colors}.replace_filename("shell.toml")))
        return parseShellTokens(*contents, palette);
    return defaultShellTokens(palette);
}

} // namespace hypr_radiant
