/**
 * @file commands.cpp
 * @brief Dispatcher-facing command wrappers for karta operations.
 *
 * These methods are intentionally thin. Their job is to normalize workspace
 * focus state, resolve the active lane, and then delegate the actual layout
 * work to `Lane` or shared karta helpers.
 */
#include <memory>
#include <string>
#include <utility>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <spdlog/spdlog.h>

#include "core/direction.h"
#include "core/layout_profile.h"
#include "core/monitor_geometry_runtime.h"
#include "core/window_key.h"
#include "layout/lane/lane.h"
#include "layout.h"
#include "internal.h"
#include "route.h"

bool KartaLayout::handoffMoveWindowAcrossMonitor(int workspace, Direction direction, Lane *sourceLane,
                                                  PHLWINDOW currentWindow, PHLMONITOR sourceMonitor,
                                                  PHLMONITOR targetMonitor, bool silent) {
    if (!sourceLane || !currentWindow || !sourceMonitor || !targetMonitor)
        return false;
    if (!getLaneNode(sourceLane))
        return false;

    const auto workspaceId = KartaLayoutInternal::preferred_workspace_id(targetMonitor, workspace);
    const auto targetWorkspace = KartaCore::HyprlandRuntime::workspaceById(workspaceId);
    if (!targetWorkspace || !Desktop::globalWindowController())
        return false;

    auto *targetLayout = KartaLayoutInternal::get_karta_for_workspace(workspaceId);
    if (!targetLayout || targetLayout == this)
        return false;

    // Phase 1: resolve the destination anchor before we detach ownership from
    // the source lane, so the insertion point still reflects the target
    // karta's current focus/geometry state.
    auto *targetLane = static_cast<Lane *>(nullptr);
    const auto targetAnchorWindow = resolveCrossMonitorFocusTarget(
        targetLayout,
        targetMonitor,
        workspaceId,
        direction,
        currentWindow,
        &targetLane,
        nullptr);

    const auto restorePlan = sourceLane->capture_active_window_restore_plan(direction);
    auto payload = sourceLane->extract_active_window_payload();
    if (!payload)
        return true;

    const auto insertDirection = KartaCore::opposite_direction(direction);
    // Phase 2: tell target callbacks that the backend workspace move is part of
    // an explicit karta handoff. That keeps target hooks from auto-claiming
    // the window before we finish reinserting the transferred payload.
    const auto currentWindowKey = KartaCore::window_key(currentWindow);
    targetLayout->handoffState.rememberManualCrossMonitorInsertion(currentWindowKey);

    Desktop::globalWindowController()->moveWindowToWorkspace(currentWindow, targetWorkspace);

    auto *liveTargetLayout = KartaLayoutInternal::get_karta_for_workspace(workspaceId);
    if (liveTargetLayout == targetLayout)
        targetLayout->handoffState.forgetManualCrossMonitorInsertion(currentWindowKey);

    if (KartaCore::HyprlandRuntime::windowWorkspaceId(currentWindow) != workspaceId || !liveTargetLayout) {
        spdlog::warn("move_window_cross_monitor: transfer failed workspace={} target_workspace={} actual_workspace={} direction={} window={}",
                     workspace,
                     workspaceId,
                     KartaCore::HyprlandRuntime::windowWorkspaceId(currentWindow),
                     KartaCore::direction_name(direction),
                     static_cast<const void*>(currentWindow.get()));
        if (getLaneNode(sourceLane)) {
            sourceLane->restore_active_window_payload(std::move(payload), restorePlan);
        } else if (KartaCore::HyprlandRuntime::windowWorkspaceId(currentWindow) ==
                   KartaCore::HyprlandRuntime::workspaceId(getLayoutWorkspace())) {
            auto *fallbackLane = ensureActiveLane(sourceMonitor, KartaCore::default_mode_for_monitor(sourceMonitor));
            fallbackLane->set_ephemeral(false);
            fallbackLane->insert_window_payload(std::move(payload), direction);
        }
        return false;
    }

    // Phase 3: re-resolve the destination lane after Hyprland has moved the
    // backend window, then consume the payload into the target lane.
    targetLane = targetAnchorWindow ? liveTargetLayout->getLaneForWindow(targetAnchorWindow) : nullptr;
    if (!targetLane)
        targetLane = liveTargetLayout->getActiveLane();
    if (!targetLane) {
        const auto targetMode = KartaCore::default_mode_for_monitor(targetMonitor);
        targetLane = liveTargetLayout->ensureActiveLane(targetMonitor, targetMode);
    }

    if (targetAnchorWindow && targetLane->has_window(targetAnchorWindow) && !targetLane->is_active(targetAnchorWindow))
        targetLane->focus_window(targetAnchorWindow);
    targetLane->set_ephemeral(false);
    targetLane->insert_window_payload(std::move(payload), insertDirection);
    liveTargetLayout->setActiveLane(targetLane);

    // Phase 4: re-validate the source lane node in case compositor callbacks
    // already deleted it during the move, prune if empty, relayout both kartas,
    // and optionally focus the transferred compositor window.
    if (auto *liveSourceLaneNode = getLaneNode(sourceLane)) {
        if (!dropEmptyLane(liveSourceLaneNode, nullptr, sourceMonitor))
            relayoutVisibleKarta(sourceMonitor);
    } else {
        relayoutVisibleKarta(sourceMonitor);
    }

    if (const auto sourceWorkspace = getLayoutWorkspace()) {
        if (sourceWorkspace->getLastFocusedWindow() == currentWindow) {
            const auto remaining = getNextCandidate(nullptr);
            sourceWorkspace->rememberFocusedWindow(remaining ? remaining->window() : nullptr);
        }
    }

    liveTargetLayout->relayoutVisibleKarta(targetMonitor);
    persistSnapshot();
    liveTargetLayout->persistCurrentSnapshot();
    if (!silent)
        liveTargetLayout->focusManagedWindow(currentWindow, true, "move_window_cross_monitor", true);
    return true;
}

void KartaLayout::transferMoveWindowToAdjacentLane(Lane *sourceLane, PHLWINDOW currentWindow,
                                                    LaneNode *targetLaneNode, Direction direction,
                                                    PHLMONITOR sourceMonitor, bool silent) {
    if (!sourceLane || !currentWindow || !targetLaneNode)
        return;
    auto *sourceLaneNode = getLaneNode(sourceLane);
    if (!sourceLaneNode)
        return;

    auto payload = sourceLane->extract_active_window_payload();
    if (!payload)
        return;

    targetLaneNode->data()->set_ephemeral(false);
    targetLaneNode->data()->insert_window_payload(std::move(payload), direction);
    if (!silent) {
        activeLane = targetLaneNode;
        finishLaneTransfer(sourceLaneNode, sourceMonitor, false, true, true);
        return;
    }

    auto *preferredLane = activeLane == sourceLaneNode ? targetLaneNode->data().get() : nullptr;
    if (!dropEmptyLane(sourceLaneNode, preferredLane, sourceMonitor, false))
        relayoutVisibleKarta(sourceMonitor);
    persistSnapshot();
}

void KartaLayout::transferMoveWindowToNewLane(Lane *sourceLane, PHLWINDOW currentWindow,
                                               PHLMONITOR sourceMonitor, Mode mode, Direction direction,
                                               LaneNode *anchor, bool silent) {
    if (!sourceLane || !currentWindow)
        return;
    auto sourceLaneNode = getLaneNode(sourceLane);
    if (!sourceLaneNode)
        return;

    auto payload = sourceLane->extract_active_window_payload();
    if (!payload)
        return;

    auto newLane = std::make_unique<Lane>(sourceMonitor, mode);
    auto *newLanePtr = newLane.get();
    auto newLaneNode = insertLaneNode(std::move(newLane), direction, anchor ? anchor : sourceLaneNode);

    newLanePtr->insert_window_payload(std::move(payload), direction);
    if (!silent) {
        activeLane = newLaneNode;
        finishLaneTransfer(sourceLaneNode, sourceMonitor, false, true, true);
        return;
    }

    auto *preferredLane = activeLane == sourceLaneNode ? newLanePtr : nullptr;
    if (!dropEmptyLane(sourceLaneNode, preferredLane, sourceMonitor, false))
        relayoutVisibleKarta(sourceMonitor);
    persistSnapshot();
}

void KartaLayout::applyLocalWindowMove(Lane *lane, KartaLayoutInternal::LocalMove move, Direction direction, bool silent) {
    if (!lane)
        return;

    const char *context = nullptr;
    switch (move) {
    case KartaLayoutInternal::LocalMove::ReorderWindow:
        lane->move_active_stack(direction);
        context = "move_window_within_stack";
        break;
    case KartaLayoutInternal::LocalMove::ReorderStack:
        lane->move_active_stack(direction);
        context = "move_window_stack";
        break;
    case KartaLayoutInternal::LocalMove::JoinStack:
        lane->move_active_window_to_adjacent_stack(direction);
        context = "move_window_adjacent_stack";
        break;
    case KartaLayoutInternal::LocalMove::SplitStack:
        lane->move_active_window_to_new_stack(direction);
        context = "move_window_split_stack";
        break;
    case KartaLayoutInternal::LocalMove::Focus:
        return;
    }
    const auto activeWindow = lane->get_active_window();
    spdlog::info("move_window_local: action={} direction={} window={} stacks={} stack_windows={}",
                 context ? context : "unknown",
                 KartaCore::direction_name(direction),
                 static_cast<const void*>(activeWindow ? activeWindow.get() : nullptr),
                 lane->stack_count(),
                 lane->active_stack_window_count());
    if (!silent)
        focusManagedWindow(activeWindow, false, context);
}

// Make `visibleStacks` the session-wide stack count: every stack on every
// karta spans `workarea / visibleStacks`, and new stacks follow it too.
void KartaLayout::setWindowSize(int workspace, int visibleStacks)
{
    (void)workspace;
    const auto width = KartaModel::StackWidth::visible(visibleStacks);
    KartaModel::visible_stacks_override() = width.visible_stacks();

    syncActiveStateFromWorkspaceFocus();
    for (const auto &workspaceRef : KartaCore::HyprlandRuntime::workspaces()) {
        const auto member = workspaceRef.lock();
        auto *layout = member ? KartaLayoutInternal::get_karta_for_workspace(KartaCore::HyprlandRuntime::workspaceId(member)) : nullptr;
        if (layout)
            layout->applyStackWidth(width);
    }
}

void KartaLayout::applyStackWidth(KartaModel::StackWidth width)
{
    for (auto lane = lanes.first(); lane != nullptr; lane = lane->next())
        lane->data()->apply_stack_width(width);
    relayoutVisibleKarta();
    persistSnapshot();
}

void KartaLayout::moveWindowImpl(int workspace, Lane *lane, PHLWINDOW currentWindow, Direction direction, bool silent) {
    if (!lane)
        return;

    const auto mode = lane->get_mode();
    const auto sourceMonitor = currentWindow ? KartaCore::HyprlandRuntime::monitorById(currentWindow->monitorID()) : getVisibleKartaMonitor();
    if (!currentWindow || !sourceMonitor) {
        if (!silent && KartaLayoutInternal::direction_moves_between_lanes(mode, direction))
            KartaLayoutInternal::dispatch_directional_builtin("movewindow", direction);
        return;
    }

    const auto previousActiveLane = activeLane ? activeLane->data().get() : nullptr;
    const auto previousLaneActiveWindow = lane->get_active_window();
    if (!lane->is_active(currentWindow))
        lane->focus_window(currentWindow);
    if (!silent)
        setActiveLane(lane);

    const auto restoreSilentFocus = [&]() {
        if (!silent)
            return;
        if (getLaneNode(lane) && previousLaneActiveWindow &&
            previousLaneActiveWindow != currentWindow &&
            lane->has_window(previousLaneActiveWindow)) {
            lane->focus_window(previousLaneActiveWindow);
        }
        if (previousActiveLane && getLaneNode(previousActiveLane))
            setActiveLane(previousActiveLane);
    };

    const auto targetMonitor = KartaLayoutInternal::resolve_monitor_in_direction(sourceMonitor, direction);
    const auto next = KartaLayoutInternal::neighbor(topologyIndex(lane), {
        .intent = KartaLayoutInternal::NeighborIntent::MoveWindow,
        .direction = direction,
        .monitorInDirection = targetMonitor != nullptr,
    });

    switch (next.kind) {
    case KartaLayoutInternal::NeighborKind::NoOp:
        restoreSilentFocus();
        return;
    case KartaLayoutInternal::NeighborKind::LocalTarget:
        applyLocalWindowMove(lane, next.localMove, direction, silent);
        restoreSilentFocus();
        persistSnapshot();
        return;
    case KartaLayoutInternal::NeighborKind::AdjacentLane:
        transferMoveWindowToAdjacentLane(lane, currentWindow, laneNodeAt(next.laneIndex), direction, sourceMonitor, silent);
        restoreSilentFocus();
        if (silent)
            persistSnapshot();
        return;
    case KartaLayoutInternal::NeighborKind::CreateEphemeral:
        transferMoveWindowToNewLane(lane, currentWindow, sourceMonitor, mode, direction, laneNodeAt(next.laneIndex), silent);
        restoreSilentFocus();
        if (silent)
            persistSnapshot();
        return;
    case KartaLayoutInternal::NeighborKind::CrossMonitor:
        if (!handoffMoveWindowAcrossMonitor(workspace, direction, lane, currentWindow, sourceMonitor, targetMonitor, silent)) {
            restoreSilentFocus();
            if (!silent)
                KartaLayoutInternal::dispatch_directional_builtin("movewindow", direction);
            return;
        }
        restoreSilentFocus();
        if (silent)
            persistSnapshot();
        return;
    }
}

// Move the focused window or stack according to lane/mode routing rules.
// Reading guide:
// `dispatch_movewindow` resolves the active `KartaLayout` and lands here.
// The destination comes from the same topology neighbor query `moveFocus`
// uses; this function then runs the payload transfer for that answer.
void KartaLayout::moveWindow(int workspace, Direction direction) {
    withActiveLane(ActiveLaneSyncPolicy::WorkspaceFocus, [&](Lane *lane) {
        moveWindowImpl(workspace, lane, lane->get_active_window(), direction, false);
    });
}

// Bypass local topology so a monitor shortcut always transfers directly to the
// neighboring screen. Reuse the handoff transaction to preserve stack ownership
// and focus; a missing destination must leave the current layout untouched.
void KartaLayout::moveWindowToMonitor(int workspace, Direction direction) {
    withActiveLane(ActiveLaneSyncPolicy::WorkspaceFocus, [&](Lane *lane) {
        const auto window = lane->get_active_window();
        if (!window)
            return;
        const auto sourceMonitor = KartaCore::HyprlandRuntime::monitorById(window->monitorID());
        const auto targetMonitor = KartaLayoutInternal::resolve_monitor_in_direction(sourceMonitor, direction);
        if (!targetMonitor || targetMonitor == sourceMonitor)
            return;
        handoffMoveWindowAcrossMonitor(workspace, direction, lane, window, sourceMonitor, targetMonitor);
    });
}

void KartaLayout::swapWindow(int workspace, Direction direction) {
    (void)workspace;
    bool swapped = false;
    withActiveLane(ActiveLaneSyncPolicy::WorkspaceFocus, [&](Lane *lane) {
        const auto next = KartaLayoutInternal::swap_window_neighbor(topologyIndex(lane), direction);
        if (next.kind != KartaLayoutInternal::NeighborKind::LocalTarget)
            return;
        const auto window = lane->get_active_window();
        if (!lane->swap_active_window_with_stack(next.stackIndex))
            return;
        swapped = true;
        spdlog::info("swap_window: workspace={} direction={} window={} target_stack={}",
                     workspace,
                     KartaCore::direction_name(direction),
                     static_cast<const void*>(window ? window.get() : nullptr),
                     next.stackIndex);
        focusManagedWindow(window, true, "swap_window", true);
    });
    if (swapped)
        persistSnapshot();
}

// Change the traversal mode across all lanes so multi-lane paging and
// directional navigation stay symmetric.
void KartaLayout::setMode(int workspace, Mode mode) {
    (void)workspace;
    syncActiveStateFromWorkspaceFocus();
    if (lanes.empty())
        return;

    for (auto lane = lanes.first(); lane != nullptr; lane = lane->next()) {
        if (lane->data())
            lane->data()->set_mode(mode);
    }
    relayoutVisibleKarta();
    persistSnapshot();
}

// Toggle karta-managed fullscreen/expanded behavior.
void KartaLayout::toggleFullscreen(int workspace) {
    (void)workspace;
    withActiveLane(handoffState.activeLaneSyncPolicy(), [](Lane *lane) {
        lane->toggle_fullscreen_active_window();
    });
    persistSnapshot();
}
