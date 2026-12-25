/**
 * @file workspace.cpp
 * @brief Workspace and monitor resolution helpers for `KartaLayout`.
 *
 * This file owns the monitor/workspace side of the controller layer: choosing
 * the visible monitor for a workspace, selecting the correct workspace during
 * monitor handoff, and choosing cross-monitor focus targets.
 */
#include <cmath>
#include <limits>
#include <optional>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/layout/algorithm/Algorithm.hpp>
#include <hyprland/src/layout/space/Space.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <spdlog/spdlog.h>

#include "core/monitor_geometry_runtime.h"
#include "core/hyprland_runtime.h"
#include "internal.h"

namespace {
// Special workspaces can be rendered on a different monitor than the fallback
// monitor passed into relayout. Use the active window to recover the real one.
PHLMONITOR effective_workspace_monitor(Lane* lane, const PHLMONITOR& monitor, const PHLWORKSPACE& workspace) {
    if (!lane || !monitor || !workspace || !KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace))
        return monitor;

    const auto active_window = lane->get_active_window();
    if (!active_window)
        return monitor;

    auto active_monitor = KartaCore::HyprlandRuntime::monitorById(active_window->monitorID());
    if (!active_monitor || active_monitor == monitor)
        return monitor;

    spdlog::debug("recalculate_workspace_lane: overriding special workspace monitor workspace={} from_monitor={} to_monitor={} active_window={}",
                  KartaCore::HyprlandRuntime::workspaceId(workspace),
                  monitor->m_id,
                  active_monitor->m_id,
                  static_cast<const void*>(active_window.get()));
    return active_monitor;
}

// Primary score: how close a candidate window is to the crossing edge.
double primary_cross_monitor_score(const PHLWINDOW& window, const PHLMONITOR& monitor, Direction direction) {
    const auto window_position = KartaCore::HyprlandRuntime::windowPosition(window);
    const auto window_size = KartaCore::HyprlandRuntime::windowSize(window);
    const auto window_left = window_position.x;
    const auto window_right = window_position.x + window_size.x;
    const auto window_top = window_position.y;
    const auto window_bottom = window_position.y + window_size.y;
    const auto monitor_box = KartaCore::logical_monitor_box(monitor);
    const auto monitor_left = monitor_box.x;
    const auto monitor_right = monitor_box.x + monitor_box.w;
    const auto monitor_top = monitor_box.y;
    const auto monitor_bottom = monitor_box.y + monitor_box.h;

    switch (direction) {
        case Direction::Left:
            return std::abs(window_right - monitor_right);
        case Direction::Right:
            return std::abs(window_left - monitor_left);
        case Direction::Up:
            return std::abs(window_bottom - monitor_bottom);
        case Direction::Down:
            return std::abs(window_top - monitor_top);
        default:
            return std::numeric_limits<double>::infinity();
    }
}

// Secondary score: prefer candidates aligned with the source window on the
// perpendicular axis.
double secondary_cross_monitor_score(const PHLWINDOW& window, const PHLWINDOW& source_window, Direction direction) {
    if (!source_window)
        return 0.0;

    const auto window_middle = window->middle();
    const auto source_middle = source_window->middle();
    switch (direction) {
        case Direction::Left:
        case Direction::Right:
            return std::abs(window_middle.y - source_middle.y);
        case Direction::Up:
        case Direction::Down:
            return std::abs(window_middle.x - source_middle.x);
        default:
            return 0.0;
    }
}
} // namespace

namespace KartaLayoutInternal {
// Recalculate a single lane against a workspace/monitor pairing.
void recalculate_workspace_lane(Lane* lane, const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, bool honor_fullscreen) {
    if (!lane || !monitor || !workspace)
        return;

    const auto effectiveMonitor = effective_workspace_monitor(lane, monitor, workspace);
    lane->update_sizes(effectiveMonitor);
    if (honor_fullscreen && KartaCore::HyprlandRuntime::workspaceHasFullscreen(workspace) &&
        KartaCore::HyprlandRuntime::workspaceFullscreenMode(workspace) == Fullscreen::FSMODE_FULLSCREEN) {
        lane->set_fullscreen_active_window();
        return;
    }

    lane->recalculate_lane_geometry();
}

// Pick the workspace a cross-monitor action should land on for a monitor.
WORKSPACEID preferred_workspace_id(const PHLMONITOR& monitor, WORKSPACEID) {
    if (!monitor)
        return WORKSPACE_INVALID;

    // Special workspaces have priority because, visually, they are what the
    // user is actually seeing on that monitor when they are open.
    const auto special_workspace_id = KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor);
    if (KartaCore::HyprlandRuntime::workspaceById(special_workspace_id))
        return special_workspace_id;

    return KartaCore::HyprlandRuntime::activeWorkspaceId(monitor);
}

// Resolve the monitor currently showing a workspace, including special workspaces.
PHLMONITOR visible_monitor_for_workspace(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return nullptr;

    if (!KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace))
        return KartaCore::HyprlandRuntime::monitorById(workspace->monitorID());

    for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
        if (monitor && KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor) == KartaCore::HyprlandRuntime::workspaceId(workspace))
            return monitor;
    }

    return nullptr;
}

// Lookup the `KartaLayout` instance bound to a workspace.
KartaLayout* get_karta_for_workspace(const WORKSPACEID workspace_id) {
    const auto workspace = KartaCore::HyprlandRuntime::workspaceById(workspace_id);
    if (!workspace || !workspace->space())
        return nullptr;

    const auto algorithm = workspace->space()->algorithm();
    if (!algorithm)
        return nullptr;

    const auto& tiled = algorithm->tiledAlgo();
    if (!tiled)
        return nullptr;

    return dynamic_cast<KartaLayout*>(tiled.get());
}

// Translate plugin directions to Hyprland monitor directions.
std::optional<Math::eDirection> direction_to_math(Direction direction) {
    switch (direction) {
        case Direction::Left:
            return Math::DIRECTION_LEFT;
        case Direction::Right:
            return Math::DIRECTION_RIGHT;
        case Direction::Up:
            return Math::DIRECTION_UP;
        case Direction::Down:
            return Math::DIRECTION_DOWN;
        default:
            return std::nullopt;
    }
}

bool should_sync_workspace_focus_before_move(const Lane* activeLane) {
    if (!activeLane)
        return true;

    return !(activeLane->is_ephemeral() && activeLane->empty());
}

PHLMONITOR resolve_monitor_in_direction(const PHLMONITOR& sourceMonitor, Direction direction) {
    const auto monitorDirection = direction_to_math(direction);
    if (!g_pCompositor || !sourceMonitor || !monitorDirection)
        return nullptr;

    return KartaCore::HyprlandRuntime::monitorInDirection(sourceMonitor, *monitorDirection);
}

void sync_hidden_special_workspace_kartas() {
    // Hidden special workspaces still keep a backing karta. If that karta only
    // contains an empty ephemeral lane, refresh its visibility bookkeeping so it
    // does not retain stale "visible" state from the last monitor it was on.
    for (const auto& workspaceRef : KartaCore::HyprlandRuntime::workspaces()) {
        const auto workspace = workspaceRef.lock();
        if (!workspace || !KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace))
            continue;
        if (visible_monitor_for_workspace(workspace))
            continue;

        auto* layout = get_karta_for_workspace(KartaCore::HyprlandRuntime::workspaceId(workspace));
        if (!layout || !layout->activeLane || !layout->activeLane->data())
            continue;

        auto* lane = layout->activeLane->data().get();
        if (!lane->is_ephemeral() || !lane->empty())
            continue;

        (void)layout->syncSpecialWorkspaceVisibilityState(nullptr);
    }
}

// Choose the best visible target window on another monitor for cross-monitor focus.
PHLWINDOW pick_cross_monitor_target_window(const PHLMONITOR& monitor, WORKSPACEID workspace_id, Direction direction, const PHLWINDOW& source_window) {
    PHLWINDOW best = nullptr;
    auto best_primary = std::numeric_limits<double>::infinity();
    auto best_secondary = std::numeric_limits<double>::infinity();

    // We only consider mapped tiled windows on the destination workspace. The
    // score prefers windows nearest the crossing edge, then windows aligned with
    // the source window on the perpendicular axis.
    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (!window || KartaCore::HyprlandRuntime::windowWorkspaceId(window) != workspace_id || window->isFloating() || !window->mapped() || window->isHidden())
            continue;

        const auto primary = primary_cross_monitor_score(window, monitor, direction);
        const auto secondary = secondary_cross_monitor_score(window, source_window, direction);
        if (!best || primary < best_primary || (primary == best_primary && secondary < best_secondary)) {
            best = window;
            best_primary = primary;
            best_secondary = secondary;
        }
    }

    return best;
}

// Return the current action workspace id from the active monitor context.
int get_workspace_id() {
    const auto monitor = KartaCore::monitorForKeyboardAction();
    if (!monitor)
        return -1;

    const auto workspace_id = preferred_workspace_id(monitor, KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor));
    if (workspace_id == WORKSPACE_INVALID)
        return -1;
    if (KartaCore::HyprlandRuntime::workspaceById(workspace_id) == nullptr)
        return -1;

    return workspace_id;
}
} // namespace KartaLayoutInternal

// Recalculate this karta only when the requested monitor is the visible one.
void KartaLayout::recalculateMonitor(const int &monitor_id)
{
    const auto workspace = getLayoutWorkspace();
    if (!workspace)
        return;

    // Monitor-scoped relayout is only meaningful for the monitor currently
    // displaying this workspace. Everything else should be ignored.
    KartaLayoutInternal::sync_hidden_special_workspace_kartas();
    const auto monitor = KartaLayoutInternal::visible_monitor_for_workspace(workspace);
    (void)syncSpecialWorkspaceVisibilityState(monitor);
    if (!monitor)
        return;
    if (monitor->m_id != monitor_id)
        return;

    g_pHyprRenderer->damageMonitor(monitor);
    relayoutKarta(monitor, !KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace));
}
