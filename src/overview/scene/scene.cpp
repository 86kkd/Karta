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

#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowMetadata.hpp>

#include "overview/scene/geometry_utils.h"
#include "overview/scene/layout.h"

namespace Overview {
namespace {

using KartaCore::Box;

// Scene DTOs live in monitor-local compositor space. Hyprland already applies
// the monitor transform when it renders that pass, so pre-rotating here makes
// portrait previews and movefocus disagree about where targets appear.
Box localize_box(const PHLMONITOR& monitor, const Box& box) {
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

std::string window_target_label(const PHLWINDOW& window) {
    if (!window)
        return "window";

    if (!window->metadata().title().empty())
        return window->metadata().title();

    return "window";
}

SceneTarget build_window_scene_target(const PHLMONITOR& monitor, const Target& target, const Target* selection) {
    return {
        .kartaId = target.kartaId,
        .type = TargetType::Window,
        .box = localize_box(monitor, target.box),
        .window = target.window,
        .synthetic = target.synthetic,
        .selected = target_matches_selection(target, selection),
        .label = window_target_label(target.window),
    };
}

} // namespace

std::optional<SceneMonitor> buildSceneForMonitor(const PHLMONITOR& monitor, const Model& model) {
    if (!monitor)
        return std::nullopt;

    const auto* region = model.regionForMonitor(monitor->m_id);
    if (!region)
        return std::nullopt;

    const auto* selection = model.selection();
    SceneMonitor scene;
    scene.monitorId = monitor->m_id;
    scene.kartaId = model.viewportKartaId();
    scene.box = {0.0, 0.0, monitor->m_size.x, monitor->m_size.y};

    // Convert only live window targets from the active viewport karta. Empty or
    // synthetic Hyprland workspaces remain logical navigation anchors in
    // `Model` and are never rendered as workspace cards on screen.
    const auto viewportKartaId = model.viewportKartaId();
    for (const auto& workspace : region->workspaces) {
        if (!isViewportKarta(workspace.kartaId, viewportKartaId))
            continue;

        SceneWorkspace sceneWorkspace;
        sceneWorkspace.targets.reserve(workspace.targets.size());
        for (const auto& target : workspace.targets) {
            if (target.type != TargetType::Window || target.workspaceId != workspace.workspaceId)
                continue;
            sceneWorkspace.targets.push_back(build_window_scene_target(monitor, target, selection));
        }

        // Track one selection outline box per monitor so render code can draw a
        // single highlighted border without re-walking the logical model.
        for (const auto& target : sceneWorkspace.targets) {
            if (!target.selected)
                continue;
            scene.selectionBox = scene.selectionBox ? unionBox(*scene.selectionBox, target.box) : target.box;
        }

        scene.workspaces.push_back(std::move(sceneWorkspace));
    }

    return scene;
}

} // namespace Overview
