/**
 * @file scene.cpp
 * @brief Mapping from logical overview model to render-ready monitor scenes.
 *
 * `Model` still speaks in workspace/monitor/global geometry terms. This file
 * converts that data into render-facing DTOs:
 * - boxes are localized into per-monitor render space
 * - window targets are projected into workspace preview boxes
 * - selection state is copied into simple booleans and one selection outline box
 *
 * No Hyprland focus or overview state is mutated here; this is a pure
 * translation layer from logical model to render scene.
 */
#include "overview/scene/scene.h"

#include <algorithm>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/view/window/WindowMetadata.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

#include "core/hyprland_runtime.h"
#include "overview/render/animation.h"
#include "overview/scene/geometry_utils.h"
#include "overview/scene/layout.h"

namespace Overview {
namespace {

using KartaCore::Box;

// Scene DTOs live in monitor-local compositor space. Hyprland already applies
// the monitor transform when it renders that pass, so pre-rotating here makes
// portrait previews and movefocus disagree about where targets appear.
Box localize_box(PHLMONITOR monitor, const Box& box) {
    if (!monitor)
        return box;

    return localizeGlobalBox(box, monitor->m_position.x, monitor->m_position.y);
}

// Highlight every member of the selected stack, while the session retains its
// active window as the concrete target to focus when overview is accepted.
bool target_matches_selection(const Target& target, const Target* selection) {
    if (!selection)
        return false;

    return target.type == selection->type
        && target.kartaId == selection->kartaId
        && target.workspaceId == selection->workspaceId
        && target.monitorId == selection->monitorId
        && (target.window == selection->window
            || (target.stackActiveWindow && target.stackActiveWindow == selection->stackActiveWindow))
        && target.synthetic == selection->synthetic;
}

// Scene labels are intentionally lightweight and user-facing. They are not part
// of the selection logic; they only exist so render code can draw readable tags.
std::string workspace_label(PHLWORKSPACE workspace, WORKSPACEID workspaceId) {
    if (!workspace)
        return std::to_string(workspaceId);

    if (!workspace->displayName().empty())
        return workspace->displayName();

    return std::to_string(KartaCore::HyprlandRuntime::workspaceId(workspace));
}

std::string empty_target_label(const Target& target) {
    return target.synthetic ? "new workspace " + std::to_string(target.workspaceId)
                            : "empty workspace";
}

std::string window_target_label(PHLWINDOW window) {
    if (!window)
        return "window";

    if (!window->metadata().title().empty())
        return window->metadata().title();

    return "window";
}

SceneTarget build_scene_target(PHLMONITOR monitor, const Target& target, const Target* selection) {
    const auto localized = localize_box(monitor, target.box);
    return {
        .kartaId = target.kartaId,
        .type = target.type,
        .box = target.type == TargetType::EmptyWorkspace
            ? buildEmptyWorkspacePreviewBox(localized)
            : localized,
        .window = target.window,
        .synthetic = target.synthetic,
        .selected = target_matches_selection(target, selection),
        .label = target.type == TargetType::Window ? window_target_label(target.window) : empty_target_label(target),
    };
}

} // namespace

std::optional<SceneMonitor> buildSceneForMonitor(PHLMONITOR monitor, const Model& model) {
    if (!monitor)
        return std::nullopt;

    const auto* region = model.regionForMonitor(monitor->m_id);
    if (!region)
        return std::nullopt;

    const auto* selection = model.selection();
    SceneMonitor scene;
    scene.monitorId = monitor->m_id;
    scene.kartaId = model.viewportKartaId();
    scene.monitorName = monitor->m_name;
    scene.box = {0.0, 0.0, monitor->m_size.x, monitor->m_size.y};

    // Phase 1: convert only the active viewport karta into a render workspace card.
    const auto viewportKartaId = model.viewportKartaId();
    for (const auto& workspace : region->workspaces) {
        if (!isViewportKarta(workspace.kartaId, viewportKartaId))
            continue;

        SceneWorkspace sceneWorkspace;
        sceneWorkspace.box = localize_box(monitor, workspace.box);
        sceneWorkspace.contentBox = sceneWorkspace.box;

        const auto workspaceRef = KartaCore::HyprlandRuntime::workspaceById(workspace.workspaceId);
        sceneWorkspace.special = workspaceRef ? KartaCore::HyprlandRuntime::isSpecialWorkspace(workspaceRef) : false;
        sceneWorkspace.label = workspace_label(workspaceRef, workspace.workspaceId);

        sceneWorkspace.targets.reserve(workspace.targets.size());
        for (const auto& target : workspace.targets) {
            if (target.type == TargetType::Window && target.workspaceId != workspace.workspaceId)
                continue;
            sceneWorkspace.targets.push_back(build_scene_target(monitor, target, selection));
        }

        // Track one selection outline box per monitor so render code can draw a
        // single highlighted border without re-walking the logical model.
        std::vector<SelectionCandidateBox> workspaceSelectionCandidates;
        workspaceSelectionCandidates.reserve(sceneWorkspace.targets.size());
        for (const auto& target : sceneWorkspace.targets) {
            if (target.selected)
                sceneWorkspace.selected = true;
            workspaceSelectionCandidates.push_back({.box = target.box, .selected = target.selected});
        }
        if (const auto wsSelection = computeSelectionBox(workspaceSelectionCandidates))
            scene.selectionBox = scene.selectionBox ? unionBox(*scene.selectionBox, *wsSelection) : *wsSelection;

        scene.workspaces.push_back(std::move(sceneWorkspace));
    }

    // Phase 2: synthetic targets bypass workspace cards and render directly on
    // the owning monitor, so append them after normal workspace processing.
    if (const auto& synthetic = model.syntheticSelection(); synthetic && synthetic->monitorId == monitor->m_id) {
        SceneTarget syntheticTarget;
        syntheticTarget.kartaId = synthetic->kartaId;
        syntheticTarget.type = synthetic->type;
        syntheticTarget.box = localize_box(monitor, synthetic->box);
        syntheticTarget.window = synthetic->window;
        syntheticTarget.synthetic = true;
        syntheticTarget.selected = target_matches_selection(*synthetic, selection);
        syntheticTarget.label = empty_target_label(*synthetic);
        if (syntheticTarget.selected)
            scene.selectionBox = scene.selectionBox ? unionBox(*scene.selectionBox, syntheticTarget.box) : syntheticTarget.box;
        scene.syntheticTarget = std::move(syntheticTarget);
    }

    return scene;
}

} // namespace Overview
