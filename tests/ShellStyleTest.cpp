#include <hypr-radiant/config/ShellTokens.hpp>
#include <hypr-radiant/render/ShellStyle.hpp>

#include <cassert>
#include <cmath>
#include <iostream>

using namespace hypr_radiant;

namespace {

bool near(float lhs, float rhs) {
    return std::abs(lhs - rhs) < 0.002F;
}

OmarchyPalette jadeHorse() {
    return parseOmarchyPalette("background = \"#142620\"\nforeground = \"#dfede5\"\naccent = \"#8bcbb1\"\n");
}

void defaultsAreTheShellsOwnFallbacks() {
    const auto palette = jadeHorse();
    const auto tokens  = defaultShellTokens(palette);
    assert(!tokens.loaded);
    assert(near(tokens.normalFill, 0.04F) && near(tokens.normalBorder, 0.40F));
    assert(near(tokens.hoverFill, 0.08F) && near(tokens.hoverBorder, 0.25F));
    assert(near(tokens.selectedFill, 0.18F) && near(tokens.pressedFill, 0.22F));
    assert(tokens.popupBorderWidth == 2);
    assert(near(tokens.popupBorder.green, palette.accent.green));
    assert(near(tokens.menuBorder.red, palette.foreground.red));
    assert(near(tokens.tooltipBackground.alpha, 0.97F));
    assert(near(tokens.unselectedPreviewBorder.alpha, 0.28F));
    assert(tokens.fontBaseSize == 12);
}

void sectionsReferencesAndAlphasAreResolved() {
    const auto tokens = parseShellTokens(R"(
# a theme that restyles its panels
[hyprland]
active-border            = "#ff0000 #00ff00 45deg"
active-border-foreground = "#0000ff"

[controls]
normal-fill-alpha   = 0.10   # trailing comment
hover-cursor-border-alpha = 0.5
normal-border-width = 2

[popups]
background       = "#102030"
border           = "hyprland.active-border"
border-alpha     = 0.5
border-width     = 3

[menu]
border                    = "hyprland.active-border-foreground"
selected-text             = "#ffffff"
selected-background-alpha = 0.2

[font]
base-size = 14

[spacing]
scale = 1.5
)",
        jadeHorse());

    assert(tokens.loaded);
    assert(near(tokens.normalFill, 0.10F));
    assert(near(tokens.hoverBorder, 0.5F));
    assert(tokens.normalBorderWidth == 2);
    // Untouched keys keep their defaults.
    assert(near(tokens.selectedFill, 0.18F));
    // A gradient gives its first stop, reached through a reference, with the alpha key applied.
    assert(near(tokens.popupBorder.red, 1.0F) && near(tokens.popupBorder.green, 0.0F));
    assert(near(tokens.popupBorder.alpha, 0.5F));
    assert(tokens.popupBorderWidth == 3);
    assert(near(tokens.popupBackground.blue, 0x30 / 255.0F));
    assert(near(tokens.menuBorder.blue, 1.0F) && near(tokens.menuBorder.red, 0.0F));
    assert(near(tokens.menuSelectedText.red, 1.0F));
    assert(near(tokens.menuSelectedFill, 0.2F));
    assert(tokens.fontBaseSize == 14);
    assert(near(tokens.spacingScale, 1.5F));
}

void malformedInputKeepsDefaults() {
    const auto palette = jadeHorse();
    for (const auto* contents : {"", "not toml at all", "[controls]\nnormal-fill-alpha = lots\n", "normal-fill-alpha = 0.9\n",
            "[popups]\nborder = \"popups.border\"\n", "[popups]\nborder = \"nowhere.at-all\"\n"}) {
        const auto tokens = parseShellTokens(contents, palette);
        assert(near(tokens.normalFill, 0.04F));
        assert(near(tokens.popupBorder.green, palette.accent.green));
    }
    // Out-of-range numbers are clamped rather than trusted.
    const auto clamped = parseShellTokens("[controls]\nselected-fill-alpha = 7\n[font]\nbase-size = 400\n[popups]\nborder-width = 90\n", palette);
    assert(near(clamped.selectedFill, 1.0F));
    assert(clamped.fontBaseSize == 24);
    assert(clamped.popupBorderWidth == 8);
}

void rowFillsStepTowardTheForeground() {
    const auto palette = jadeHorse();
    const auto mixed   = shellMix(palette.background, palette.foreground, 0.10F);
    // The World Clock's daytime row on this theme is #283a34.
    assert(near(mixed.red, 0x28 / 255.0F) && near(mixed.green, 0x3a / 255.0F) && near(mixed.blue, 0x34 / 255.0F));
    assert(near(mixed.alpha, 1.0F));

    const auto empty    = shellTileFill(palette.background, palette.foreground, ShellTileState::Empty);
    const auto idle     = shellTileFill(palette.background, palette.foreground, ShellTileState::Idle);
    const auto hover    = shellTileFill(palette.background, palette.foreground, ShellTileState::Hover);
    const auto selected = shellTileFill(palette.background, palette.foreground, ShellTileState::Selected);
    assert(empty.green < idle.green && idle.green < hover.green && hover.green < selected.green);
}

void secondaryTextIsQuieterOnBothKindsOfTheme() {
    const auto dark = jadeHorse();
    const auto dim  = shellDarker(dark.foreground, dark.background, SHELL_DIM_FACTOR);
    // #dfede5 / 1.55 = #909994, the World Clock's meta colour on this theme.
    assert(near(dim.red, 0x90 / 255.0F) && near(dim.green, 0x99 / 255.0F) && near(dim.blue, 0x94 / 255.0F));
    const auto fainter = shellDarker(dark.foreground, dark.background, SHELL_FAINTER_FACTOR);
    assert(fainter.green < dim.green);

    // Dividing dark text on a light theme would make it louder, so it moves toward the paper.
    const RadiantRgba paper{.red = 0.98F, .green = 0.97F, .blue = 0.95F, .alpha = 1.0F};
    const RadiantRgba ink{.red = 0.10F, .green = 0.10F, .blue = 0.12F, .alpha = 1.0F};
    const auto        quiet = shellDarker(ink, paper, SHELL_DIM_FACTOR);
    assert(quiet.red > ink.red && quiet.red < paper.red);
}

void typeScaleFollowsTheBaseSize() {
    const auto stock = shellTypeScale(12);
    assert(stock.caption == 8 && stock.body == 9 && stock.subtitle == 10 && stock.title == 11 && stock.heading == 12 && stock.display == 18);
    const auto large = shellTypeScale(16);
    assert(large.body == 12 && large.heading > stock.heading);
    assert(shellTypeScale(-4).body == shellTypeScale(8).body);
}

} // namespace

int main() {
    defaultsAreTheShellsOwnFallbacks();
    sectionsReferencesAndAlphasAreResolved();
    malformedInputKeepsDefaults();
    rowFillsStepTowardTheForeground();
    secondaryTextIsQuieterOnBothKindsOfTheme();
    typeScaleFollowsTheBaseSize();
    std::cout << "shell style tests passed\n";
    return 0;
}
