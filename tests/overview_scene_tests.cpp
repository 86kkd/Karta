#include <vector>
#include <map>
#include "overview/render/animation.h"
#include "overview/scene/geometry_utils.h"
#include "overview/scene/layout.h"

#include "test_suite.h"
#include "test_support.h"

namespace {

void test_localize_global_box_keeps_monitor_local_axes() {
    const auto localized = Overview::localizeGlobalBox({410.0, 260.0, 120.0, 90.0}, 400.0, 200.0);

    expect_near(localized.x, 10.0, 1e-9, "scene localization subtracts the monitor x origin");
    expect_near(localized.y, 60.0, 1e-9, "scene localization subtracts the monitor y origin");
    expect_near(localized.w, 120.0, 1e-9, "scene localization preserves width");
    expect_near(localized.h, 90.0, 1e-9, "scene localization preserves height");
}

void test_project_boxes_to_content_preserves_order_and_fits_bounds() {
    const std::vector<KartaCore::Box> source = {
        {0.0, 0.0, 100.0, 80.0},
        {120.0, 0.0, 90.0, 80.0},
    };
    const auto projected = Overview::projectBoxesToContent(source, {10.0, 20.0, 300.0, 180.0});

    expect_eq(projected.size(), static_cast<size_t>(2), "projection returns one box per source box");
    expect_true(projected[0].x < projected[1].x, "projection preserves left-to-right ordering");
    expect_true(projected[0].x >= 10.0 && projected[0].y >= 20.0, "projection stays inside content origin");
    expect_true(projected[1].x + projected[1].w <= 310.0, "projection stays inside content max x");
    expect_true(projected[0].y + projected[0].h <= 200.0, "projection stays inside content max y");
}

void test_project_global_boxes_to_content_tracks_workspace_card_position() {
    const std::vector<KartaCore::Box> source = {
        {0.0, 0.0, 100.0, 80.0},
        {120.0, 0.0, 90.0, 80.0},
    };

    const auto leftContent = Overview::buildWorkspaceContentBox({0.0, 0.0, 220.0, 180.0});
    const auto rightContent = Overview::buildWorkspaceContentBox({260.0, 0.0, 220.0, 180.0});
    const auto leftProjected = Overview::projectGlobalBoxesToContent(source, leftContent, 0.0, 0.0);
    const auto rightProjected = Overview::projectGlobalBoxesToContent(source, rightContent, 0.0, 0.0);

    expect_true(leftProjected[0].x < rightProjected[0].x,
                "global projection respects the workspace card's global x position");
    expect_true(rightProjected[1].x + rightProjected[1].w <= rightContent.x + rightContent.w,
                "global projection stays inside the destination content box");
    expect_near(leftProjected[0].w, rightProjected[0].w, 1e-9,
                "off-screen workspace card projection preserves window width");
    expect_near(leftProjected[0].h, rightProjected[0].h, 1e-9,
                "off-screen workspace card projection preserves window height");

    const auto farLeftContent = Overview::buildWorkspaceContentBox({-2042.0, 0.0, 220.0, 180.0});
    const auto farLeftProjected = Overview::projectGlobalBoxesToContent(source, farLeftContent, 0.0, 0.0);
    expect_near(farLeftProjected[0].w, leftProjected[0].w, 1e-9,
                "negative off-screen workspace card projection preserves window width");
    expect_near(farLeftProjected[0].h, leftProjected[0].h, 1e-9,
                "negative off-screen workspace card projection preserves window height");
    expect_near(farLeftProjected[0].x - farLeftContent.x, leftProjected[0].x - leftContent.x, 1e-9,
                "negative off-screen workspace card projection preserves relative x offset");
}

void test_empty_workspace_preview_box_is_inset() {
    const auto preview = Overview::buildEmptyWorkspacePreviewBox({0.0, 0.0, 240.0, 160.0});
    expect_true(preview.x > 0.0 && preview.y > 0.0, "empty workspace preview is inset from content box");
    expect_true(preview.w < 240.0 && preview.h < 160.0, "empty workspace preview shrinks relative to content box");
}

void test_workspace_content_box_reserves_header_band() {
    const auto content = Overview::buildWorkspaceContentBox({10.0, 20.0, 240.0, 160.0});
    expect_true(content.x > 10.0 && content.y > 20.0, "workspace content box insets from the outer workspace frame");
    expect_true(content.h < 160.0, "workspace content box reserves header height");
}

void test_selection_box_includes_empty_workspace_and_synthetic_targets() {
    const auto emptyCard = Overview::buildEmptyWorkspacePreviewBox({0.0, 0.0, 1920.0, 1080.0});
    const std::vector<Overview::SelectionCandidateBox> emptySelected = {
        {.box = emptyCard, .selected = true},
    };
    const auto emptySelection = Overview::computeSelectionBox(emptySelected);
    expect_true(emptySelection.has_value(), "selected empty workspace target produces a selection box");
    expect_near(emptySelection->x, emptyCard.x, 1e-9, "empty workspace selection box preserves inset x");
    expect_near(emptySelection->w, emptyCard.w, 1e-9, "empty workspace selection box preserves inset width");

    const KartaCore::Box syntheticBox{300.0, 180.0, 1320.0, 720.0};
    const std::vector<Overview::SelectionCandidateBox> unselectedTargets = {
        {.box = {10.0, 10.0, 200.0, 200.0}, .selected = false},
    };
    const auto syntheticSelection = Overview::computeSelectionBox(
        unselectedTargets,
        Overview::SelectionCandidateBox{.box = syntheticBox, .selected = true});
    expect_true(syntheticSelection.has_value(), "selected synthetic target produces a selection box");
    expect_near(syntheticSelection->x, syntheticBox.x, 1e-9, "synthetic selection box matches synthetic target x");
    expect_near(syntheticSelection->h, syntheticBox.h, 1e-9, "synthetic selection box matches synthetic target height");

    const auto unselectedSynthetic = Overview::computeSelectionBox(
        unselectedTargets,
        Overview::SelectionCandidateBox{.box = syntheticBox, .selected = false});
    expect_true(!unselectedSynthetic.has_value(), "unselected targets and synthetic card yield no selection box");
}

void test_clip_texture_quad_crops_uvs_proportionally() {
    const KartaCore::Box bounds{0.0, 0.0, 200.0, 200.0};
    // Fully inside bounds: no custom UV needed when base UV is absent.
    const auto inside = Overview::clipTextureQuad({20.0, 30.0, 100.0, 80.0}, bounds);
    expect_true(inside.has_value() && !inside->useCustomUV, "unclipped texture quad keeps default full UVs");
    expect_near(inside->box.w, 100.0, 1e-9, "unclipped texture quad keeps width");

    // Partially exceeding right edge: right half clipped -> U goes 0.0..0.5, V stays 0.0..1.0.
    const auto clippedRight = Overview::clipTextureQuad({100.0, 50.0, 200.0, 100.0}, bounds);
    expect_true(clippedRight.has_value() && clippedRight->useCustomUV, "partially clipped texture quad enables proportional UV crop");
    expect_near(clippedRight->box.w, 100.0, 1e-9, "partially clipped texture quad clips destination width");
    expect_near(clippedRight->uvTopLeftX, 0.0, 1e-9, "clipped right edge keeps left UV at 0");
    expect_near(clippedRight->uvBottomRightX, 0.5, 1e-9, "clipped right edge crops right UV to 0.5");
    expect_near(clippedRight->uvTopLeftY, 0.0, 1e-9, "unclipped vertical axis keeps top UV at 0");
    expect_near(clippedRight->uvBottomRightY, 1.0, 1e-9, "unclipped vertical axis keeps bottom UV at 1");

    // Combined with existing wp_viewport UV subrange [0.2..0.8, 0.1..0.9]:
    const auto clippedViewport = Overview::clipTextureQuad({-50.0, 0.0, 100.0, 100.0}, bounds, 0.2, 0.1, 0.8, 0.9);
    expect_true(clippedViewport.has_value() && clippedViewport->useCustomUV, "clipped viewport texture preserves custom UV");
    expect_near(clippedViewport->box.x, 0.0, 1e-9, "clipped left edge starts at bounds x");
    expect_near(clippedViewport->box.w, 50.0, 1e-9, "clipped left edge keeps visible right half");
    expect_near(clippedViewport->uvTopLeftX, 0.5, 1e-9, "clipped left half interpolates midpoint of viewport U range");
    expect_near(clippedViewport->uvBottomRightX, 0.8, 1e-9, "clipped left half preserves viewport right U edge");
    expect_near(clippedViewport->uvTopLeftY, 0.1, 1e-9, "unclipped vertical viewport top V preserved");
    expect_near(clippedViewport->uvBottomRightY, 0.9, 1e-9, "unclipped vertical viewport bottom V preserved");

    // Completely outside bounds returns empty.
    expect_true(!Overview::clipTextureQuad({250.0, 0.0, 50.0, 50.0}, bounds).has_value(),
                "off-bounds texture quad returns nullopt");
}

} // namespace

void run_overview_scene_tests() {
    // Legacy native workspace switching can produce kartas (1, 2) and
    // (3, 2). The same secondary window must retain two independent positions.
    std::map<Overview::PreviewKey, double> previews;
    previews[Overview::previewKey(0, 1, 42)] = 100.0;
    previews[Overview::previewKey(1, 1, 42)] = 2100.0;
    previews[Overview::previewKey(0, 2, 42)] = 300.0;
    expect_eq(previews.size(), size_t{3}, "preview identity includes karta and monitor");
    expect_near(previews.at(Overview::previewKey(0, 1, 42)), 100.0, 1e-9,
                "offscreen duplicate must not overwrite visible preview coordinates");
    expect_true(Overview::isViewportKarta(2, 2), "active viewport karta is rendered and animated");
    expect_true(!Overview::isViewportKarta(0, 2), "off-screen karta is excluded from viewport render and animation");
    expect_true(!Overview::isViewportKarta(0, -1), "unset viewport karta id does not render arbitrary kartas");

    const auto start = Overview::steady_tp{};
    const Overview::BoxTransition slide{
        .from = {100.0, 40.0, 200.0, 300.0},
        .to = {400.0, 40.0, 260.0, 300.0},
        .startedAt = start,
    };
    const auto atStart = Overview::evaluateBoxTransition(slide, start, Overview::kSelectionDuration);
    const auto mid = Overview::evaluateBoxTransition(slide, start + Overview::kSelectionDuration / 2, Overview::kSelectionDuration);
    const auto atEnd = Overview::evaluateBoxTransition(slide, start + Overview::kSelectionDuration, Overview::kSelectionDuration);
    expect_near(atStart.x, 100.0, 1e-9, "selection slide begins at previous box");
    expect_true(mid.x > 100.0 && mid.x < 400.0 && mid.w > 200.0 && mid.w < 260.0,
                "selection slide interpolates position and size smoothly mid-flight");
    expect_near(atEnd.x, 400.0, 1e-9, "selection slide lands on target x");
    expect_near(atEnd.w, 260.0, 1e-9, "selection slide lands on target width");
    expect_true(Overview::boxTransitionActive(slide, start + Overview::kSelectionDuration / 2, Overview::kSelectionDuration),
                "selection slide reports active while in progress");
    expect_true(!Overview::boxTransitionActive(slide, start + Overview::kSelectionDuration, Overview::kSelectionDuration),
                "selection slide completes at duration boundary");

    test_localize_global_box_keeps_monitor_local_axes();
    test_project_boxes_to_content_preserves_order_and_fits_bounds();
    test_project_global_boxes_to_content_tracks_workspace_card_position();
    test_empty_workspace_preview_box_is_inset();
    test_workspace_content_box_reserves_header_band();
    test_selection_box_includes_empty_workspace_and_synthetic_targets();
    test_clip_texture_quad_crops_uvs_proportionally();
}
