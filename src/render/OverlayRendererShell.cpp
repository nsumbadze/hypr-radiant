// The Omarchy appearance.
//
// Every function here paints a frame the other appearances also paint, from the same layout
// rectangles, so hit-testing, keyboard handling, dragging and gestures are shared and behave
// identically. Only the drawing differs: it follows the Omarchy shell's own components
// (/usr/share/omarchy/shell) rather than Radiant's glass.
//
//   panel card      Ui/KeyboardPanel.qml, Ui/PopupCard.qml    opaque fill, 2px theme border
//   row tile        plugins/panels/elsewhen/CityRow.qml       background stepped toward foreground
//   heading         plugins/panels/elsewhen/HeroTitle.qml     dim caption over a semi-bold title
//   track and dot   plugins/panels/elsewhen/DaylightStrip.qml 3px line, 10px dot
//   outlined button Ui/Button.qml (bordered)                  1px foreground at 40%
//   preview states  plugins/image-picker/ImagePicker.qml      accent border, others dimmed
//   list            plugins/menu/Menu.qml                     selected row fill, accent text
//   key hints       Ui/PanelToolTip.qml                       1px foreground border

#include <hypr-radiant/overview/AppIdentity.hpp>
#include <hypr-radiant/overview/HitTester.hpp>
#include <hypr-radiant/overview/OverlayGeometry.hpp>
#include <hypr-radiant/overview/SearchPanelGeometry.hpp>
#include <hypr-radiant/overview/StageTransform.hpp>
#include <hypr-radiant/render/OverlayRenderer.hpp>
#include <hypr-radiant/render/ShellStyle.hpp>

#include "DrawPrimitives.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace hypr_radiant {
namespace {

// Wide enough that no label is wrapped by the text layout while it is being measured.
constexpr auto MEASURE_WIDTH = 4000.0;

CHyprColor colorOf(const RadiantRgba& color) {
    return {color.red, color.green, color.blue, color.alpha};
}

RadiantRgba rgbaOf(const CHyprColor& color) {
    return {
        .red   = static_cast<float>(color.r),
        .green = static_cast<float>(color.g),
        .blue  = static_cast<float>(color.b),
        .alpha = static_cast<float>(color.a),
    };
}

// Everything a paint function needs, resolved once per frame from the theme.
struct ShellPaint {
    ShellTokens tokens;
    ShellType   type;
    RadiantRgba backgroundRgba;
    RadiantRgba foregroundRgba;
    CHyprColor  background;
    CHyprColor  foreground;
    CHyprColor  accent;
    CHyprColor  muted;
    CHyprColor  dim;
    CHyprColor  fainter;
    int         radius = 0;

    [[nodiscard]] CHyprColor tile(ShellTileState state) const {
        return colorOf(shellTileFill(backgroundRgba, foregroundRgba, state));
    }
    // A state layer: the foreground at one of the control alphas.
    [[nodiscard]] CHyprColor layer(float alpha) const {
        auto color = foreground;
        color.a = alpha;
        return color;
    }
    [[nodiscard]] CHyprColor mix(float amount) const {
        return colorOf(shellMix(backgroundRgba, foregroundRgba, amount));
    }
    [[nodiscard]] double space(double pixels) const {
        return std::max(1.0, std::round(pixels * tokens.spacingScale));
    }
};

ShellPaint shellPaint(const RadiantConfig& config, const ChromeStyle& chrome) {
    ShellPaint paint;
    paint.tokens = config.shellTokens();
    // The shell's scale is tuned for popups under the bar. A full-screen view is read like the
    // launcher, which the shell also sets larger, so the whole scale moves up one step (12 -> 14).
    paint.type           = shellTypeScale(static_cast<int>(std::lround(paint.tokens.fontBaseSize * 7.0 / 6.0)));
    paint.background     = config.backgroundColor();
    paint.foreground     = config.foregroundColor();
    paint.backgroundRgba = rgbaOf(paint.background);
    paint.foregroundRgba = rgbaOf(paint.foreground);
    paint.accent         = colorOf(config.palette().accent);
    paint.muted          = colorOf(shellDarker(paint.foregroundRgba, paint.backgroundRgba, SHELL_MUTED_FACTOR));
    paint.dim            = colorOf(shellDarker(paint.foregroundRgba, paint.backgroundRgba, SHELL_DIM_FACTOR));
    paint.fainter        = colorOf(shellDarker(paint.foregroundRgba, paint.backgroundRgba, SHELL_FAINTER_FACTOR));
    paint.radius         = chrome.radius(0);
    return paint;
}

// A filled rectangle with its border kept inside its own bounds. Hyprland draws borders outward,
// which would let a panel spill past the rectangle the layout and the hit test agreed on.
void drawSurface(const CBox& box, CHyprColor fill, CHyprColor border, int borderWidth, int radius, double alpha, const CRegion& damage) {
    if (fill.a > 0.001)
        drawRect(box, withAlpha(fill, alpha), damage, radius);
    if (borderWidth > 0 && border.a > 0.001)
        drawBorder(insetBox(box, borderWidth), withAlpha(border, alpha), std::max(0, radius - borderWidth), borderWidth);
}

// "com.mitchellh.ghostty" -> "Ghostty": window classes are identifiers, not names.
std::string appName(std::string_view appClass) {
    const auto dot  = appClass.find_last_of('.');
    auto       name = std::string{dot == std::string_view::npos ? appClass : appClass.substr(dot + 1)};
    if (name.empty())
        name = std::string{appClass};
    if (!name.empty())
        name.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(name.front())));
    return name;
}

// The settings labels are stored in capitals for the other appearances. The shell writes its
// buttons in sentence case.
std::string sentenceCase(std::string text) {
    const auto hasLower = std::ranges::any_of(text, [](unsigned char c) { return std::islower(c) != 0; });
    if (hasLower || text.size() < 2)
        return text;
    for (std::size_t index = 1; index < text.size(); ++index)
        text[index] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[index])));
    return text;
}

const MonitorSnapshot* monitorSnapshot(const RadiantState& state, std::int64_t id) {
    const auto it = std::ranges::find(state.monitors, id, &MonitorSnapshot::id);
    return it == state.monitors.end() ? nullptr : &*it;
}

} // namespace

void OverlayRenderer::renderShellBackdrop(const CBox& box, double alpha, const CRegion& damage) {
    // The shell's surfaces are opaque theme colour with no blur, so the backdrop is too: the
    // desktop is covered by the theme background instead of being frosted.
    // It sits a step below the panel colour (toward black on a dark theme, toward the
    // foreground on a light one) so the shelf, the window cards and the lists read as surfaces.
    const auto base  = rgbaOf(m_config.backgroundColor());
    const auto light = relativeLuminance(base) > 0.5F;
    auto backdrop    = colorOf(light ? shellMix(base, rgbaOf(m_config.foregroundColor()), 0.10F) : shellMix(base, RadiantRgba{.red = 0.0F, .green = 0.0F, .blue = 0.0F, .alpha = 1.0F}, 0.42F));
    backdrop.a       = static_cast<float>(std::clamp(alpha, 0.0, 1.0));
    drawRect(box, backdrop, damage);
}

void OverlayRenderer::renderShellStageFrame(const WorkspaceWallFrame& frame, double alpha, const CRegion& damage) {
    const auto paint        = shellPaint(m_config, m_chrome);
    const auto contentAlpha = alpha * (m_searchActive ? 0.16 : 1.0);
    const auto transition   = m_stageTransitionMonitorId == -1 || m_stageTransitionMonitorId == frame.monitorId ?
        std::clamp(m_stageTransition.value(), 0.0, 1.0) : 1.0;
    const auto shelfProgress        = std::clamp(m_shelfTransition.value(), 0.0, 1.0);
    const auto displayedStageBounds = interpolatedRect(collapsedStageBounds(frame), frame.stage.bounds, shelfProgress);
    const auto railAlpha            = contentAlpha * std::clamp(shelfProgress * 1.8, 0.0, 1.0);
    // The same offset the hit test applies, so a card is never drawn where it cannot be clicked.
    const auto railOffset      = stageRailEntranceOffset(frame, shelfProgress);
    const auto previousFrameIt = std::ranges::find_if(
        m_previousFrames, [&frame](const WorkspaceWallFrame& candidate) { return candidate.monitorId == frame.monitorId; });
    const auto* previousFrame = previousFrameIt == m_previousFrames.end() ? nullptr : &*previousFrameIt;

    renderShellShelf(frame, previousFrame, railAlpha, railOffset, transition, damage);

    // An incoming workspace arrives the way a shell panel does: from 97% and transparent.
    const auto stageAlpha        = contentAlpha * transition;
    const auto pushedStageBounds = scaledAroundCenter(displayedStageBounds, std::lerp(0.97, 1.0, transition));

    if (previousFrame && previousFrame->stage.workspaceId != frame.stage.workspaceId && transition < 1.0) {
        const auto previousAlpha = contentAlpha * (1.0 - transition);
        const auto previousStage = interpolatedRect(collapsedStageBounds(*previousFrame), previousFrame->stage.bounds, shelfProgress);
        for (const auto& window : previousFrame->stage.windows) {
            const auto previousBox = boxFor(remapStageRect(window.rect, previousFrame->stage.bounds, previousStage));
            drawRect(previousBox, withAlpha(paint.tile(ShellTileState::Idle), previousAlpha), damage, paint.radius);
            renderWindowPreview(window, previousBox, previousAlpha, damage);
        }
    }

    if (frame.stage.empty) {
        const auto number   = frame.stage.number > 0 ? frame.stage.number : frame.stage.workspaceId;
        const auto headline = std::format("Nothing is open on workspace {}", number);
        const auto detail   = std::string{"Press Enter to go there, or drag a window onto it in the shelf."};
        const auto headSize = m_labels.measure(headline, MEASURE_WIDTH, paint.type.heading, paint.foreground, SHELL_WEIGHT_DEMIBOLD);
        const auto bodySize = m_labels.measure(detail, MEASURE_WIDTH, paint.type.small, paint.dim);
        const auto blockY   = pushedStageBounds.y + centered(pushedStageBounds.height, headSize.height + 6.0 + bodySize.height);
        m_labels.renderColored(headline, pushedStageBounds.x + centered(pushedStageBounds.width, headSize.width), blockY, MEASURE_WIDTH,
            paint.type.heading, paint.foreground, stageAlpha, damage, SHELL_WEIGHT_DEMIBOLD);
        m_labels.renderColored(detail, pushedStageBounds.x + centered(pushedStageBounds.width, bodySize.width),
            blockY + headSize.height + 6.0, MEASURE_WIDTH, paint.type.small, paint.dim, stageAlpha, damage);
    }

    const StageContext stageCtx{
        .contentAlpha         = contentAlpha,
        .stageAlpha           = stageAlpha,
        .entranceTransition   = transition,
        .selectionTransition  = std::clamp(m_selectionTransition.value(), 0.0, 1.0),
        .motion               = m_preferences.state().motion,
        .accent               = paint.accent,
        .stageSurface         = paint.tile(ShellTileState::Idle),
        .railSurface          = paint.tile(ShellTileState::Idle),
        .displayedStageBounds = displayedStageBounds,
        .pushedStageBounds    = pushedStageBounds,
    };
    renderShellStageWindows(frame, stageCtx, damage);

    if (m_searchActive) {
        auto scrim = paint.background;
        scrim.a = static_cast<float>(paint.tokens.scrimAlpha * alpha);
        drawRect(CBox{0.0, 0.0, frame.bounds.width, frame.bounds.height}, scrim, damage);
        renderSearchPanel(frame, alpha, damage);
    }
}

void OverlayRenderer::renderShellShelf(const WorkspaceWallFrame& frame, const WorkspaceWallFrame* previousFrame, double railAlpha,
    double railOffset, double transition, const CRegion& damage) {
    if (railAlpha <= 0.001)
        return;

    const auto paint   = shellPaint(m_config, m_chrome);
    const auto padding = paint.space(14.0);
    auto       railBox = boxFor(frame.rail.bounds);
    railBox.y += railOffset;
    auto visibleRail = frame.rail.bounds;
    visibleRail.y += railOffset;

    drawSurface(railBox, colorOf(paint.tokens.popupBackground), colorOf(paint.tokens.popupBorder), paint.tokens.popupBorderWidth,
        paint.radius, railAlpha, damage);

    const auto* monitor      = monitorSnapshot(m_state, frame.monitorId);
    const auto  blockMonitor = monitor && monitor->workspaceBlock >= 0;
    const auto  dropProgress = easedProgress(std::clamp(m_dropTargetTransition.value(), 0.0, 1.0));

    // Heading: a quiet line saying where you are, over the name of what the stage is showing.
    const auto windowCount = frame.stage.windows.size();
    const auto place       = monitor && !monitor->name.empty() ? std::format(" on {}", monitor->name) : std::string{};
    const auto subtitle    = windowCount == 0 ? std::format("Nothing open{}", place) :
        windowCount == 1                      ? std::format("1 window{}", place) :
                                                std::format("{} windows{}", windowCount, place);
    const auto headingWidth = std::max(1.0, railBox.w - padding * 2.0);
    const auto subtitleSize = m_labels.measure(subtitle, headingWidth, paint.type.caption, paint.dim);
    const auto headingX     = railBox.x + padding;
    const auto headingY     = railBox.y + 12.0;
    m_labels.renderColored(subtitle, headingX, headingY, headingWidth, paint.type.caption, paint.dim, railAlpha, damage);

    const auto stageNumber = frame.stage.number > 0 ? frame.stage.number : frame.stage.workspaceId;
    const auto word        = std::string{"Workspace"};
    const auto glyph       = std::string{"\xef\x80\x89"}; // nf-fa-th_large
    const auto numberText  = std::to_string(stageNumber);
    const auto titleY      = headingY + subtitleSize.height + 2.0;
    const auto wordSize    = m_labels.measure(word, headingWidth, paint.type.title, paint.foreground, SHELL_WEIGHT_DEMIBOLD);
    const auto glyphSize   = m_labels.measure(glyph, MEASURE_WIDTH, paint.type.title, paint.accent);
    constexpr auto titleGap = 9.0;
    m_labels.renderColored(word, headingX, titleY, headingWidth, paint.type.title, paint.foreground, railAlpha, damage,
        SHELL_WEIGHT_DEMIBOLD);
    m_labels.renderColored(glyph, headingX + wordSize.width + titleGap, titleY + centered(wordSize.height, glyphSize.height), MEASURE_WIDTH,
        paint.type.title, paint.accent, railAlpha, damage);
    m_labels.renderColored(numberText, headingX + wordSize.width + titleGap + glyphSize.width + titleGap, titleY, MEASURE_WIDTH,
        paint.type.title, paint.foreground, railAlpha, damage, SHELL_WEIGHT_DEMIBOLD);

    double cardsBottom = railBox.y + railBox.h - SHELL_SHELF_FOOTER_HEIGHT - 12.0;
    for (const auto& workspace : frame.workspaces) {
        auto displayRect = workspace.rect;
        displayRect.y += railOffset;
        if (previousFrame && transition < 1.0) {
            const auto previous = std::ranges::find_if(previousFrame->workspaces,
                [&workspace](const WorkspaceCard& candidate) { return candidate.workspaceId == workspace.workspaceId; });
            if (previous != previousFrame->workspaces.end())
                displayRect.x = std::lerp(previous->rect.x, workspace.rect.x, transition);
        }
        if (!intersects(displayRect, visibleRail))
            continue;

        cardsBottom = displayRect.y + displayRect.height;
        const auto shown = workspace.workspaceId == m_selectedTarget.workspaceId && frame.monitorId == m_selectedFrameMonitorId;
        const auto focused = shown &&
            (m_selectedTarget.type == OverviewTargetType::Workspace || m_selectedTarget.type == OverviewTargetType::NewWorkspace);
        const auto dropTarget = m_dragging && m_dragTarget.type != OverviewTargetType::None && m_dragTarget.monitorId == frame.monitorId &&
            m_dragTarget.workspaceId == workspace.workspaceId;
        const auto drop    = dropTarget ? dropProgress : 0.0;
        const auto cardBox = boxFor(displayRect);

        if (workspace.createTarget) {
            // An outlined button, like "+ Add a city": nothing behind it until it is the target.
            const auto hot = focused || dropTarget;
            drawSurface(cardBox, paint.layer(dropTarget ? paint.tokens.pressedFill : hot ? paint.tokens.hoverFill
                                                                                         : 0.0F),
                dropTarget ? paint.accent : paint.layer(hot ? paint.tokens.hoverBorder : paint.tokens.normalBorder),
                dropTarget ? 2 : paint.tokens.normalBorderWidth, paint.radius, railAlpha, damage);
            m_labels.renderCentered("+  New", cardBox, paint.type.small, paint.foreground, railAlpha * (hot ? 1.0 : 0.86), damage);
            continue;
        }

        const auto state = focused ? ShellTileState::Selected : shown ? ShellTileState::Hover :
            workspace.empty        ? ShellTileState::Empty : ShellTileState::Idle;
        drawRect(cardBox, withAlpha(paint.tile(state), railAlpha), damage, paint.radius);
        if (dropTarget)
            drawRect(cardBox, withAlpha(paint.layer(paint.tokens.pressedFill), railAlpha * drop), damage, paint.radius);

        for (const auto& window : workspace.windows)
            renderWindowPreview(window, boxFor(remapRect(window.rect, workspace.rect, displayRect)), railAlpha, damage);

        if (shown || dropTarget)
            drawBorder(insetBox(cardBox, 2.0), withAlpha(paint.accent, railAlpha * (dropTarget ? std::lerp(0.5, 1.0, drop) : 1.0)),
                std::max(0, paint.radius - 2), 2);

        if (workspace.number > 0) {
            const auto lit         = shown || workspace.active;
            const auto numberLabel = std::to_string(workspace.number);
            if (workspace.empty) {
                m_labels.renderCentered(numberLabel, cardBox, paint.type.heading, lit ? paint.foreground : paint.dim, railAlpha, damage,
                    SHELL_WEIGHT_DEMIBOLD);
            } else {
                // Sits on its own patch of panel colour so it reads over any preview.
                const auto tagBox = CBox{cardBox.x + 4.0, cardBox.y + 4.0, (numberLabel.size() > 1 ? 26.0 : 18.0) * m_labels.expansion(), 18.0 * m_labels.expansion()};
                drawRect(tagBox, withAlpha(colorOf(paint.tokens.popupBackground), railAlpha * 0.92), damage, std::min(paint.radius, 4));
                m_labels.renderCentered(numberLabel, tagBox, paint.type.caption, lit ? paint.accent : paint.foreground, railAlpha, damage,
                    SHELL_WEIGHT_DEMIBOLD);
            }
        }
    }

    if (frame.rail.overflowLeft)
        m_labels.renderColored("\xe2\x80\xb9", railBox.x + 4.0, railBox.y + railBox.h / 2.0 - 10.0, 20.0, paint.type.heading, paint.dim,
            railAlpha, damage);
    if (frame.rail.overflowRight)
        m_labels.renderColored("\xe2\x80\xba", railBox.x + railBox.w - 14.0, railBox.y + railBox.h / 2.0 - 10.0, 16.0, paint.type.heading,
            paint.dim, railAlpha, damage);

    // Slot track: where this monitor's workspaces sit among the slots it owns. Omarchy 4.5 gives
    // each monitor a block of ten, so the track is ten segments long there and the cards wide
    // elsewhere. Occupied slots are lit, the one on screen carries the dot.
    std::vector<const WorkspaceCard*> cards;
    for (const auto& workspace : frame.workspaces) {
        if (!workspace.createTarget)
            cards.push_back(&workspace);
    }
    const auto slotCount = blockMonitor ? std::size_t{10} : cards.size();
    if (slotCount == 0)
        return;

    constexpr auto trackHeight = 3.0;
    constexpr auto dotSize     = 10.0;
    constexpr auto slotGap     = 2.0;
    const auto     trackX      = railBox.x + padding;
    const auto     trackWidth  = std::max(1.0, railBox.w - padding * 2.0);
    const auto     trackY      = std::round(cardsBottom + (railBox.y + railBox.h - cardsBottom) / 2.0 - trackHeight / 2.0);
    const auto     slotWidth   = trackWidth / static_cast<double>(slotCount);
    drawRect(CBox{trackX, trackY, trackWidth, trackHeight}, withAlpha(paint.layer(0.10F), railAlpha), damage, 1);

    for (std::size_t index = 0; index < cards.size(); ++index) {
        const auto& card = *cards[index];
        const auto  slot = blockMonitor ? static_cast<std::size_t>(std::clamp<std::int64_t>(card.number - 1, 0, 9)) : index;
        const auto  slotX = trackX + static_cast<double>(slot) * slotWidth;
        const auto  shown = card.workspaceId == frame.stage.workspaceId;
        if (!card.empty || shown)
            drawRect(CBox{slotX + slotGap / 2.0, trackY, std::max(1.0, slotWidth - slotGap), trackHeight},
                withAlpha(shown ? withAlpha(paint.accent, 0.65) : paint.layer(0.28F), railAlpha), damage, 1);
        if (card.active)
            drawRect(CBox{std::round(slotX + slotWidth / 2.0 - dotSize / 2.0), std::round(trackY + trackHeight / 2.0 - dotSize / 2.0), dotSize,
                         dotSize},
                withAlpha(paint.accent, railAlpha), damage, static_cast<int>(dotSize / 2.0));
    }
}

void OverlayRenderer::renderShellStageWindows(const WorkspaceWallFrame& frame, const StageContext& ctx, const CRegion& damage) {
    const auto paint    = shellPaint(m_config, m_chrome);
    const auto dragLift = m_dragging ? easedProgress(m_dragLiftTransition.value()) : 0.0;
    const auto pressDip = m_pointerDown && !m_dragging && m_pointerDownTarget.type == OverviewTargetType::Window ?
        easedProgress(m_pressTransition.value()) : 0.0;
    // How strongly an unselected preview is covered by the theme background. The image picker
    // uses 0.42 on thumbnails it expects you to recognise by shape; windows have to stay
    // readable, so the overview takes a lighter step of the same idea.
    constexpr auto unselectedDim = 0.30;
    std::optional<LayoutRect> draggedSlot;

    for (const auto& window : frame.stage.windows) {
        if (!findLiveWindow(window.stableId))
            continue;
        const auto selected = frame.monitorId == m_selectedFrameMonitorId &&
            sameTarget(m_selectedTarget, {.type = OverviewTargetType::Window, .workspaceId = window.workspaceId, .windowId = window.stableId});
        const auto closeTransition = window.stableId == m_closingWindowId ? std::clamp(m_windowCloseTransition.value(), 0.0, 1.0) : 1.0;
        const auto cardAlpha       = ctx.stageAlpha * closeTransition;
        const auto held    = m_pointerDownTarget.type == OverviewTargetType::Window && window.stableId == m_pointerDownTarget.windowId;
        const auto dragged = held && m_dragging;
        auto       displayRect = remapStageRect(window.rect, frame.stage.bounds, ctx.pushedStageBounds);
        if (dragged)
            draggedSlot = displayRect;
        // Selection does not move the card: it is chosen dozens of times a session, and the shell
        // keeps motion for things that need explaining. A press and a drag still answer the hand.
        if (dragged)
            displayRect = scaledAroundCenter(displayRect, std::lerp(1.0, 0.93, dragLift));
        else if (held && pressDip > 0.0)
            displayRect = scaledAroundCenter(displayRect, std::lerp(1.0, 0.97, pressDip));
        if (closeTransition < 1.0)
            displayRect = windowDismissalRect(displayRect, closeTransition);
        const auto windowBox   = boxFor(displayRect);
        const auto windowAlpha = dragged ? cardAlpha * std::lerp(1.0, 0.18, dragLift) : cardAlpha;
        const auto chosen      = selected ? ctx.selectionTransition : 0.0;

        if (window.appGroupStart && m_mode != OverviewMode::Grouped)
            m_labels.renderColored(appName(window.appClass), displayRect.x, displayRect.y - 20.0 * m_labels.expansion(), std::max(1.0, displayRect.width),
                paint.type.caption, paint.muted, cardAlpha, damage, SHELL_WEIGHT_BOLD);

        // One card per window, like a city row: the preview with its caption bar attached, and a
        // single border round both. The rest of the stage recedes behind the chosen one.
        const auto captionHeight = 32.0 * m_labels.expansion();
        const auto     cardBox       = CBox{windowBox.x, windowBox.y, windowBox.w, windowBox.h + captionHeight};
        const auto     captionBox    = CBox{windowBox.x, windowBox.y + windowBox.h, windowBox.w, captionHeight};
        drawRect(cardBox, withAlpha(paint.tile(selected ? ShellTileState::Selected : ShellTileState::Idle), windowAlpha), damage, paint.radius);
        renderWindowPreview(window, windowBox, windowAlpha, damage);
        if (chosen < 0.999)
            drawRect(cardBox, withAlpha(paint.background, windowAlpha * unselectedDim * (1.0 - chosen)), damage, paint.radius);

        {
            constexpr auto nameGap    = 10.0;
            const auto     captionPad = paint.space(12.0);
            const auto     room       = std::max(1.0, captionBox.w - captionPad * 2.0);
            const auto     name       = appName(window.appClass);
            const auto     nameColor  = selected ? colorOf(paint.tokens.menuSelectedText) : paint.foreground;
            const auto     nameSize   = m_labels.measure(name, MEASURE_WIDTH, paint.type.subtitle, nameColor, SHELL_WEIGHT_DEMIBOLD);
            const auto     nameWidth  = std::min(nameSize.width, room);
            m_labels.renderColored(name, captionBox.x + captionPad, captionBox.y + centered(captionBox.h, nameSize.height), nameWidth,
                paint.type.subtitle, nameColor, windowAlpha, damage, SHELL_WEIGHT_DEMIBOLD);
            const auto titleRoom = room - nameWidth - nameGap;
            if (!window.label.empty() && window.label != name && titleRoom > 28.0) {
                const auto titleSize = m_labels.measure(window.label, MEASURE_WIDTH, paint.type.small, paint.dim);
                m_labels.renderColored(window.label, captionBox.x + captionPad + nameWidth + nameGap,
                    captionBox.y + centered(captionBox.h, titleSize.height), titleRoom, paint.type.small, paint.dim, windowAlpha, damage);
            }
        }

        if (selected)
            drawBorder(cardBox, withAlpha(colorOf(paint.tokens.selectedPreviewBorder), cardAlpha * std::lerp(0.6, 1.0, chosen)),
                paint.radius, 3);
        else
            drawBorder(cardBox, withAlpha(colorOf(paint.tokens.unselectedPreviewBorder), cardAlpha), paint.radius, 1);

        // A round control that appears with the pointer, like the remove button on a city row.
        const auto closeProgress = window.stableId == m_closeButtonWindowId ? std::clamp(m_closeButtonTransition.value(), 0.0, 1.0) : 0.0;
        if (closeProgress > 0.001) {
            const auto closeRect = closeButtonRect(window.rect);
            if (closeRect.width > 0.0) {
                constexpr auto closeGlyph = "\xe2\x9c\x95";
                const auto     hot        = std::clamp(m_closeButtonHotTransition.value(), 0.0, 1.0);
                const auto     closeBox   = boxFor(remapStageRect(closeRect, frame.stage.bounds, ctx.pushedStageBounds));
                const auto     round      = static_cast<int>(std::round(closeBox.w / 2.0));
                const auto     reveal     = cardAlpha * closeProgress;
                drawRect(closeBox, withAlpha(paint.mix(static_cast<float>(std::lerp(0.14, 0.24, hot))), reveal), damage, round);
                drawBorder(insetBox(closeBox, 1.0), withAlpha(paint.mix(static_cast<float>(std::lerp(0.35, 0.65, hot))), reveal),
                    std::max(0, round - 1), 1);
                const auto glyphColor = tintedSurface(paint.dim, paint.foreground, hot);
                const auto glyphSize  = m_labels.measure(closeGlyph, 64.0, paint.type.small, glyphColor);
                m_labels.renderColored(closeGlyph, closeBox.x + centered(closeBox.w, glyphSize.width),
                    closeBox.y + centered(closeBox.h, glyphSize.height), 64.0, paint.type.small, glyphColor, reveal, damage);
            }
        }
    }

    renderDragOverlay(frame, draggedSlot, ctx.contentAlpha, damage);
}

void OverlayRenderer::renderShellDragCard(const WindowCard& window, const LayoutRect& rect, double alpha, double lift, const CRegion& damage) {
    const auto paint = shellPaint(m_config, m_chrome);
    const auto box   = boxFor(rect);

    drawRect(box, withAlpha(paint.tile(ShellTileState::Selected), alpha), damage, paint.radius);
    renderWindowPreview(window, box, alpha, damage);
    drawBorder(box, withAlpha(colorOf(paint.tokens.selectedPreviewBorder), alpha * std::lerp(0.4, 1.0, lift)), paint.radius, 3);

    if (box.w < 140.0)
        return;

    // Named while it is in the air: a thumbnail alone is hard to tell apart at drag size.
    const auto name = appName(window.appClass);
    const auto pad  = paint.space(10.0);
    const auto size = m_labels.measure(name, MEASURE_WIDTH, paint.type.small, paint.foreground, SHELL_WEIGHT_DEMIBOLD);
    const auto chip = CBox{box.x + 8.0, box.y + box.h - 8.0 - 24.0 * m_labels.expansion(), std::min(box.w - 16.0, size.width + pad * 2.0), 24.0 * m_labels.expansion()};
    drawRect(chip, withAlpha(colorOf(paint.tokens.popupBackground), alpha * lift), damage, paint.radius);
    m_labels.renderColored(name, chip.x + pad, chip.y + centered(chip.h, size.height), std::max(1.0, chip.w - pad * 2.0), paint.type.small,
        paint.foreground, alpha * lift, damage, SHELL_WEIGHT_DEMIBOLD);
}

void OverlayRenderer::renderShellSearchPanel(const WorkspaceWallFrame& frame, double alpha, const CRegion& damage) {
    const auto paint       = shellPaint(m_config, m_chrome);
    const auto suggestions = matchingSearchSuggestions();
    std::vector<OverviewTarget> targets;
    targets.reserve(suggestions.size());
    for (const auto& suggestion : suggestions)
        targets.push_back(suggestion.target);

    const auto geometry     = computeSearchPanelGeometry(frame, targets.size(), m_labels.scale());
    const auto visibleStart = visibleSearchStart(targets, m_selectedTarget, geometry.capacity);
    const auto visibleEnd   = std::min(targets.size(), visibleStart + geometry.capacity);
    const auto panelBox     = CBox{geometry.panelX, geometry.panelY, geometry.panelW, geometry.panelH};
    const auto inputBox     = CBox{geometry.inputX, geometry.inputY, geometry.inputW, geometry.inputH};
    const auto selectedText = colorOf(paint.tokens.menuSelectedText);

    // The shell's menu: a bordered card, a bare line of typing, then rows.
    drawSurface(panelBox, colorOf(paint.tokens.menuBackground), colorOf(paint.tokens.menuBorder), 2, paint.radius, alpha, damage);

    const auto typing      = !m_searchQuery.empty();
    const auto queryText   = typing ? m_searchQuery : std::string{"Find a window, app or workspace\xe2\x80\xa6"};
    const auto countText   = targets.empty() ? std::string{"No matches"} :
        targets.size() == 1                  ? std::string{"1 match"} :
                                               std::format("{} matches", targets.size());
    const auto countSize   = m_labels.measure(countText, MEASURE_WIDTH, paint.type.caption, paint.dim);
    const auto queryRoom   = std::max(1.0, inputBox.w - 8.0 - countSize.width - 24.0);
    const auto querySize   = m_labels.measure(queryText, queryRoom, paint.type.heading, paint.foreground);
    const auto queryX      = inputBox.x + 8.0;
    const auto queryY      = inputBox.y + centered(inputBox.h, querySize.height);
    m_labels.renderColored(queryText, queryX, queryY, queryRoom, paint.type.heading, paint.foreground, alpha * (typing ? 1.0 : 0.58), damage);
    // A caret, because the overview owns the keyboard and nothing else shows that it is listening.
    drawRect(CBox{std::round(queryX + (typing ? querySize.width + 3.0 : -5.0)), std::round(inputBox.y + centered(inputBox.h, 18.0)), 2.0,
                 18.0},
        withAlpha(paint.accent, alpha), damage);
    m_labels.renderColored(countText, inputBox.x + inputBox.w - 8.0 - countSize.width, inputBox.y + centered(inputBox.h, countSize.height),
        MEASURE_WIDTH, paint.type.caption, paint.dim, alpha, damage);
    drawRect(CBox{inputBox.x + 4.0, std::round(inputBox.y + inputBox.h + (geometry.resultsY - inputBox.y - inputBox.h) / 2.0),
                 std::max(1.0, inputBox.w - 8.0), 1.0},
        withAlpha(paint.layer(0.2F), alpha), damage);

    for (std::size_t index = visibleStart; index < visibleEnd; ++index) {
        const auto& suggestion = suggestions[index];
        const auto  selected   = sameTarget(suggestion.target, m_selectedTarget);
        const auto  row        = CBox{inputBox.x, geometry.resultsY + static_cast<double>(index - visibleStart) * (geometry.rowHeight + geometry.rowGap),
            inputBox.w, geometry.rowHeight};
        if (selected)
            drawRect(row, withAlpha(paint.layer(paint.tokens.menuSelectedFill), alpha), damage, paint.radius);

        const auto workspace = suggestion.kind == SearchSuggestionKind::Workspace;
        const auto glyph     = workspace ? std::to_string(suggestion.number > 0 ? suggestion.number : suggestion.target.workspaceId) : appGlyph(suggestion.appClass);
        const auto kind      = workspace ? "Workspace" : suggestion.kind == SearchSuggestionKind::Application ? "App" : "Window";
        const auto ink       = selected ? selectedText : paint.foreground;
        const auto kindSize  = m_labels.measure(kind, MEASURE_WIDTH, paint.type.caption, paint.fainter);
        const auto textX     = row.x + 8.0 + 36.0 + 6.0;
        const auto textRoom  = std::max(1.0, row.x + row.w - 12.0 - kindSize.width - 12.0 - textX);
        const auto labelSize = m_labels.measure(suggestion.label, textRoom, paint.type.heading, ink, SHELL_WEIGHT_MEDIUM);
        const auto hasDetail = !suggestion.context.empty();
        const auto detailSize = hasDetail ? m_labels.measure(suggestion.context, textRoom, paint.type.small, paint.foreground) : RadiantSize{};
        const auto blockY     = row.y + centered(row.h, labelSize.height + (hasDetail ? 2.0 + detailSize.height : 0.0));

        m_labels.renderCentered(glyph, CBox{row.x + 8.0, row.y, 36.0, row.h}, workspace ? paint.type.heading : paint.type.display - 4, ink,
            alpha, damage, workspace ? SHELL_WEIGHT_DEMIBOLD : SHELL_WEIGHT_REGULAR);
        m_labels.renderColored(suggestion.label, textX, blockY, textRoom, paint.type.heading, ink, alpha, damage, SHELL_WEIGHT_MEDIUM);
        if (hasDetail)
            m_labels.renderColored(suggestion.context, textX, blockY + labelSize.height + 2.0, textRoom, paint.type.small, paint.foreground,
                alpha * 0.52, damage);
        m_labels.renderColored(kind, row.x + row.w - 12.0 - kindSize.width, row.y + centered(row.h, kindSize.height), MEASURE_WIDTH,
            paint.type.caption, paint.fainter, alpha, damage);
    }

    if (targets.empty()) {
        const auto headline = std::string{"Nothing matches"};
        const auto detail   = std::string{"Try an app name, part of a window title, or a workspace number."};
        const auto headSize = m_labels.measure(headline, inputBox.w - 16.0, paint.type.heading, paint.foreground, SHELL_WEIGHT_MEDIUM);
        m_labels.renderColored(headline, inputBox.x + 8.0, geometry.resultsY + 10.0, inputBox.w - 16.0, paint.type.heading, paint.foreground,
            alpha, damage, SHELL_WEIGHT_MEDIUM);
        m_labels.renderColored(detail, inputBox.x + 8.0, geometry.resultsY + 10.0 + headSize.height + 4.0, inputBox.w - 16.0, paint.type.small,
            paint.dim, alpha, damage);
    }

    m_labels.renderColored("\xe2\x86\x91\xe2\x86\x93 choose    Enter open    Esc clear", inputBox.x + 8.0, panelBox.y + panelBox.h - 26.0 * m_labels.expansion(),
        std::max(1.0, inputBox.w - 16.0), paint.type.caption, paint.fainter, alpha, damage);
}

void OverlayRenderer::renderShellHintDock(const WorkspaceWallFrame& frame, double contentAlpha, const CRegion& damage) {
    const auto dockProgress = std::clamp(m_dockTransition.value(), 0.0, 1.0);
    if (m_searchActive || dockProgress <= 0.001)
        return;

    const auto paint     = shellPaint(m_config, m_chrome);
    const auto dockAlpha = contentAlpha * dockProgress;

    struct Hint {
        const char* keys;
        const char* action;
    };
    const auto vimKeys   = m_config.vimKeys();
    const auto stageView = effectiveLayoutMode() == LayoutMode::Stage;
    std::vector<Hint> hints{
        {vimKeys ? "\xe2\x86\x90\xe2\x86\x92 hl" : "\xe2\x86\x90\xe2\x86\x92", "workspace"},
        {vimKeys ? "\xe2\x86\x91\xe2\x86\x93 kj" : "\xe2\x86\x91\xe2\x86\x93", "window"},
    };
    if (m_config.tabCyclesWindows()) {
        hints.push_back({"Tab", "next window"});
        if (stageView)
            hints.push_back({"Ctrl Tab", "arrangement"});
    } else if (stageView) {
        hints.push_back({"Tab", "arrangement"});
    }
    hints.push_back({"Enter", "open"});
    hints.push_back({"/", "find"});
    hints.push_back({"Ctrl ,", "settings"});

    // Drawn as one of the shell's tooltips: small text in a thin foreground border.
    const auto lineHeight = 28.0 * m_labels.expansion();
    constexpr auto keysGap    = 6.0;
    constexpr auto pairGap    = 18.0;
    const auto     padX       = paint.space(12.0);
    std::vector<RadiantSize> keySizes;
    std::vector<RadiantSize> actionSizes;
    std::vector<double> widths;
    for (std::size_t index = 0; index < hints.size(); ++index) {
        keySizes.push_back(m_labels.measure(hints[index].keys, MEASURE_WIDTH, paint.type.small, paint.foreground, SHELL_WEIGHT_DEMIBOLD));
        actionSizes.push_back(m_labels.measure(hints[index].action, MEASURE_WIDTH, paint.type.small, paint.dim));
        widths.push_back(keySizes.back().width + keysGap + actionSizes.back().width);
    }

    const auto layout = layoutHints(widths, frame.bounds.width - 64.0 - padX * 2, pairGap, lineHeight);
    const auto dockHeight = layout.height;
    const auto dockWidth = layout.width + padX * 2;
    const auto dock      = CBox{std::round(centered(frame.bounds.width, dockWidth)), std::round(frame.bounds.height - 34.0 - dockHeight),
        std::round(dockWidth), dockHeight};
    drawSurface(dock, colorOf(paint.tokens.tooltipBackground), colorOf(paint.tokens.tooltipBorder), 1, paint.radius, dockAlpha, damage);

    for (std::size_t index = 0; index < hints.size(); ++index) {
        auto cursorX = dock.x + padX + layout.positions[index].x;
        const auto lineY = dock.y + layout.positions[index].y;
        m_labels.renderColored(hints[index].keys, cursorX, lineY + centered(lineHeight, keySizes[index].height), MEASURE_WIDTH, paint.type.small,
            paint.foreground, dockAlpha, damage, SHELL_WEIGHT_DEMIBOLD);
        cursorX += keySizes[index].width + keysGap;
        m_labels.renderColored(hints[index].action, cursorX, lineY + centered(lineHeight, actionSizes[index].height), MEASURE_WIDTH,
            paint.type.small, paint.dim, dockAlpha, damage);
    }
}

void OverlayRenderer::renderShellPreferencesPanel(const WorkspaceWallFrame& frame, double alpha, const CRegion& damage) {
    if (!m_preferencesVisible || frame.monitorId != m_preferencesMonitorId)
        return;

    const auto paint      = shellPaint(m_config, m_chrome);
    const auto geometry   = computePreferencesPanel(frame.bounds, effectiveLayoutMode() == LayoutMode::Stage, nativeThemeOptionCount(), m_labels.scale());
    const auto panelBox   = boxFor(geometry.panel);
    const auto panelAlpha = std::clamp(alpha, 0.0, 1.0);
    const auto& tokens    = paint.tokens;

    auto scrim = paint.background;
    scrim.a = static_cast<float>(tokens.scrimAlpha * panelAlpha);
    drawRect(CBox{0.0, 0.0, frame.bounds.width, frame.bounds.height}, scrim, damage);
    drawSurface(panelBox, colorOf(tokens.popupBackground), colorOf(tokens.popupBorder), tokens.popupBorderWidth, paint.radius, panelAlpha,
        damage);

    // Heading, and beside it what the focused setting currently resolves to.
    const auto title     = std::string{"Settings"};
    const auto titleSize = m_labels.measure(title, MEASURE_WIDTH, paint.type.title, paint.foreground, SHELL_WEIGHT_DEMIBOLD);
    m_labels.renderColored(title, panelBox.x + 22.0, panelBox.y + centered(46.0, titleSize.height), MEASURE_WIDTH, paint.type.title,
        paint.foreground, panelAlpha, damage, SHELL_WEIGHT_DEMIBOLD);

    std::string       note;
    const auto&       preferences = m_preferences.state();
    if (m_selectedPreference == PreferenceControl::FontSize)
        note = std::string{preferenceSourceLabel(preferences.fontPercent == 0)};
    else if (m_selectedPreference == PreferenceControl::Chrome)
        note = std::format("{}. {}", preferenceSourceLabel(preferences.chrome == ChromePreference::FollowConfig, m_chrome.nativeUnavailable),
            chromeStyleDescription(m_chrome));
    else if (m_selectedPreference == PreferenceControl::Shelf)
        note = std::string{preferenceSourceLabel(preferences.shelf == ShelfPreference::FollowConfig)};
    else if (m_selectedPreference == PreferenceControl::WindowNavigation)
        note = std::string{preferenceSourceLabel(preferences.windowNavigation == WindowNavigationPreference::FollowConfig)};
    if (!note.empty()) {
        const auto noteX    = panelBox.x + 22.0 + titleSize.width + 16.0;
        const auto noteRoom = std::max(1.0, panelBox.x + panelBox.w - 50.0 - noteX);
        const auto noteSize = m_labels.measure(note, noteRoom, paint.type.caption, paint.dim);
        m_labels.renderColored(note, noteX, panelBox.y + centered(46.0, noteSize.height), noteRoom, paint.type.caption, paint.dim, panelAlpha,
            damage);
    }

    const auto closeBox      = boxFor(geometry.closeButton);
    const auto closeSelected = m_selectedPreference == PreferenceControl::Close;
    drawSurface(closeBox, paint.layer(closeSelected ? tokens.hoverFill : 0.0F), paint.layer(closeSelected ? tokens.hoverBorder : 0.0F),
        tokens.hoverBorderWidth, paint.radius, panelAlpha, damage);
    m_labels.renderCentered("\xe2\x9c\x95", CBox{closeBox.x - 20.0, closeBox.y, closeBox.w + 40.0, closeBox.h}, paint.type.small,
        closeSelected ? paint.foreground : paint.dim, panelAlpha, damage);

    // Fits a button label on one line, stepping the size down before it would spill.
    const auto buttonLabel = [&](const std::string& text, const CBox& box, CHyprColor color, int weight) {
        m_labels.renderCentered(text, CBox{box.x + 4.0, box.y, std::max(1.0, box.w - 8.0), box.h}, paint.type.small, color, panelAlpha, damage, weight);
    };

    for (std::size_t index = 0; index < geometry.rows.size(); ++index) {
        const auto& row      = geometry.rows[index];
        const auto  rowBox   = boxFor(row.rect);
        const auto  selected = row.control == m_selectedPreference;
        // The keyboard cursor, as on any shell list row.
        if (selected)
            drawSurface(rowBox, paint.layer(tokens.hoverFill), paint.layer(tokens.hoverBorder), tokens.hoverBorderWidth, paint.radius,
                panelAlpha, damage);
        else if (index > 0 && geometry.rows[index - 1].control != m_selectedPreference)
            drawRect(CBox{rowBox.x, std::round(rowBox.y - (rowBox.y - (geometry.rows[index - 1].rect.y + geometry.rows[index - 1].rect.height)) / 2.0),
                         rowBox.w, 1.0},
                withAlpha(paint.layer(0.12F), panelAlpha), damage);

        // Section header: small, bold and muted, like the shell's panel sections.
        auto label = preferenceRowLabel(row.control);
        std::ranges::transform(label, label.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        const auto labelRoom = std::max(1.0, std::min(154.0 * m_labels.expansion(), row.rect.width * 0.24) - 16.0);
        const auto color = selected ? paint.foreground : paint.muted;
        const auto labelSize = m_labels.measure(label, MEASURE_WIDTH, paint.type.caption, color, SHELL_WEIGHT_BOLD);
        if (labelSize.width > labelRoom || labelSize.height > rowBox.h)
            m_labels.renderCentered(label, CBox{rowBox.x + 12.0, rowBox.y, labelRoom, rowBox.h}, paint.type.caption, color, panelAlpha, damage, SHELL_WEIGHT_BOLD);
        else
            m_labels.renderColored(label, rowBox.x + 12.0, rowBox.y + centered(rowBox.h, labelSize.height), labelRoom, paint.type.caption,
                color, panelAlpha, damage, SHELL_WEIGHT_BOLD);
    }

    for (const auto& option : geometry.options) {
        const auto optionBox = boxFor(option.rect);
        const auto active    = option.value == activePreferenceOption(option.control);
        const auto text      = sentenceCase(preferenceOptionLabel(option.control, option.value));

        if (option.control == PreferenceControl::NativeTheme && option.value == 1) {
            // The pinned theme: its name, and the three colours the overview takes from it.
            drawSurface(optionBox, paint.layer(tokens.normalFill), paint.layer(tokens.normalBorder), tokens.normalBorderWidth, paint.radius,
                panelAlpha, damage);
            constexpr auto swatchSize = 10.0;
            constexpr auto swatchGap  = 4.0;
            const auto     swatches   = themePreviewColors(m_config.palette());
            const auto     swatchesW  = swatchSize * static_cast<double>(swatches.size()) + swatchGap * static_cast<double>(swatches.size() - 1);
            const auto     swatchesX  = optionBox.x + optionBox.w - swatchesW - 12.0;
            for (std::size_t index = 0; index < swatches.size(); ++index) {
                const auto swatchBox = CBox{swatchesX + static_cast<double>(index) * (swatchSize + swatchGap),
                    optionBox.y + centered(optionBox.h, swatchSize), swatchSize, swatchSize};
                drawRect(swatchBox, withAlpha(colorOf(swatches[index]), panelAlpha), damage, static_cast<int>(swatchSize / 2.0));
                drawBorder(insetBox(swatchBox, 1.0), withAlpha(paint.layer(0.28F), panelAlpha), static_cast<int>(swatchSize / 2.0) - 1, 1);
            }
            const auto nameRoom = std::max(1.0, swatchesX - optionBox.x - 24.0);
            const auto nameText = text == "Current" ? std::string{"Desktop theme"} : preferenceOptionLabel(option.control, option.value);
            const auto nameSize = m_labels.measure(nameText, nameRoom, paint.type.small, paint.foreground, SHELL_WEIGHT_DEMIBOLD);
            m_labels.renderColored(nameText, optionBox.x + 12.0, optionBox.y + centered(optionBox.h, nameSize.height), nameRoom,
                paint.type.small, paint.foreground, panelAlpha, damage, SHELL_WEIGHT_DEMIBOLD);
            continue;
        }

        if (option.control == PreferenceControl::NativeTheme) {
            drawSurface(optionBox, paint.layer(0.0F), paint.layer(tokens.normalBorder), tokens.normalBorderWidth, paint.radius, panelAlpha,
                damage);
            buttonLabel(option.value == 0 ? "\xe2\x80\xb9" : "\xe2\x80\xba", optionBox, paint.foreground, SHELL_WEIGHT_REGULAR);
            continue;
        }

        // A button group: the chosen one is filled and bold with no border, the rest outlined.
        if (active)
            drawSurface(optionBox, paint.layer(tokens.selectedFill), paint.layer(0.0F), 0, paint.radius, panelAlpha, damage);
        else
            drawSurface(optionBox, paint.layer(0.0F), paint.layer(tokens.normalBorder), tokens.normalBorderWidth, paint.radius, panelAlpha,
                damage);
        buttonLabel(text, optionBox, paint.foreground, active ? SHELL_WEIGHT_BOLD : SHELL_WEIGHT_REGULAR);
    }

    const auto appSelected = m_selectedPreference == PreferenceControl::AppExpose;
    const auto appBox      = boxFor(geometry.appExposeButton);
    drawSurface(appBox, paint.layer(appSelected ? tokens.hoverFill : 0.0F), paint.layer(appSelected ? tokens.hoverBorder : tokens.normalBorder),
        tokens.normalBorderWidth, paint.radius, panelAlpha, damage);
    buttonLabel("App windows", appBox, paint.foreground, SHELL_WEIGHT_REGULAR);
}

} // namespace hypr_radiant
