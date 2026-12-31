/**
 * @file layout/karta/snapshot.cpp
 * @brief Karta snapshot capture, persistence, and restore flows.
 *
 * Keeps session-persistence concerns isolated from the live Hyprland callback
 * glue in `core.cpp`. All lane/stack/window reconstruction uses unique
 * ownership so partial restores can never leak model objects.
 */
#include <algorithm>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <spdlog/spdlog.h>

#include "core/hyprland_runtime.h"
#include "core/layout_snapshot.h"
#include "core/monitor_geometry_runtime.h"
#include "core/window_key.h"
#include "layout/karta/internal.h"
#include "layout/karta/layout.h"
#include "layout/karta/layout_repository.h"
#include "layout/lane/lane.h"

namespace {

Mode restored_mode_or_default(int value, Mode fallback) {
    switch (static_cast<Mode>(value)) {
    case Mode::Row:
    case Mode::Column:
        return static_cast<Mode>(value);
    default:
        return fallback;
    }
}

std::vector<PHLWINDOW> live_tiled_workspace_windows(const PHLWORKSPACE& workspace) {
    std::vector<PHLWINDOW> windows;
    if (!workspace)
        return windows;

    windows.reserve(KartaCore::HyprlandRuntime::windows().size());
    for (const auto &window : KartaCore::HyprlandRuntime::windows()) {
        if (!window ||
            KartaCore::HyprlandRuntime::windowWorkspaceId(window) != KartaCore::HyprlandRuntime::workspaceId(workspace) ||
            window->isFloating() || !window->mapped() || window->isHidden())
            continue;
        windows.push_back(window);
    }
    return windows;
}

} // namespace

std::optional<KartaLayoutSnapshot::KartaSnapshot> KartaLayout::captureSnapshot() const {
    const auto workspace = getLayoutWorkspace();
    if (!workspace)
        return std::nullopt;

    KartaLayoutSnapshot::KartaSnapshot snapshot;
    snapshot.workspaceId = KartaCore::HyprlandRuntime::workspaceId(workspace);

    size_t storedLaneIndex = 0;
    bool foundActiveLane = false;
    for (auto laneNode = lanes.first(); laneNode != nullptr; laneNode = laneNode->next()) {
        auto *lane = laneNode->data().get();
        if (!lane || lane->empty())
            continue;

        if (laneNode == activeLane) {
            snapshot.activeLaneIndex = storedLaneIndex;
            foundActiveLane = true;
        }

        snapshot.lanes.push_back(lane->capture_snapshot());
        ++storedLaneIndex;
    }

    if (snapshot.lanes.empty())
        return std::nullopt;

    if (!foundActiveLane)
        snapshot.activeLaneIndex = 0;
    return snapshot;
}

void KartaLayout::persistSnapshot() {
    if (restoringSnapshot || !KartaLayoutState::repositorySlot().hasInstance())
        return;

    const auto workspace = getLayoutWorkspace();
    if (!workspace)
        return;

    const auto liveWindows = live_tiled_workspace_windows(workspace);
    if (!liveWindows.empty()) {
        const auto fullyManaged = std::all_of(liveWindows.begin(), liveWindows.end(), [this](const auto &window) {
            return getLaneForWindow(window) != nullptr;
        });
        if (!fullyManaged) {
            spdlog::debug("persistSnapshot: preserving last complete snapshot during partial detach workspace={} live_windows={}",
                          KartaCore::HyprlandRuntime::workspaceId(workspace),
                          liveWindows.size());
            return;
        }
    }

    if (const auto snapshot = captureSnapshot()) {
        KartaLayoutState::repository().upsert(*snapshot);
        return;
    }

    clearPersistedSnapshot();
}

void KartaLayout::persistCurrentSnapshot() {
    persistSnapshot();
}

std::optional<KartaLayoutSnapshot::KartaSnapshot> KartaLayout::captureCurrentSnapshot() const {
    return captureSnapshot();
}

bool KartaLayout::restoreSessionSnapshot(const KartaLayoutSnapshot::KartaSnapshot &snapshot) {
    snapshotRestoreAttempted = true;
    return restoreSnapshot(snapshot, false, false);
}

void KartaLayout::clearPersistedSnapshot() {
    if (!KartaLayoutState::repositorySlot().hasInstance())
        return;

    const auto workspace = getLayoutWorkspace();
    if (!workspace)
        return;

    KartaLayoutState::repository().erase(KartaCore::HyprlandRuntime::workspaceId(workspace));
}

bool KartaLayout::restoreSnapshot(const KartaLayoutSnapshot::KartaSnapshot &snapshot,
                                  bool preserveRestoredGeometry,
                                  bool adoptLiveFocusedWindow) {
    const auto workspace = getLayoutWorkspace();
    if (!workspace || snapshot.workspaceId != KartaCore::HyprlandRuntime::workspaceId(workspace))
        return false;

    const auto liveWindows = live_tiled_workspace_windows(workspace);
    if (liveWindows.empty())
        return false;

    std::unordered_map<uintptr_t, PHLWINDOW> windowsByKey;
    windowsByKey.reserve(liveWindows.size());
    for (const auto &window : liveWindows)
        windowsByKey.emplace(KartaCore::snapshot_window_key(window, snapshot.stableWindowKeys), window);

    const auto visibleMonitor = getVisibleKartaMonitor();
    const auto fallbackMonitor = visibleMonitor ? visibleMonitor : KartaCore::HyprlandRuntime::monitorById(liveWindows.front()->monitorID());
    if (!fallbackMonitor)
        return false;

    restoredTargetsAwaitingCallback.clear();
    if (preserveRestoredGeometry) {
        for (const auto &window : liveWindows)
            restoredTargetsAwaitingCallback.insert(KartaCore::window_key(window));
    }
    restoredGeometryActive = preserveRestoredGeometry;

    const auto bounds = KartaCore::compute_karta_bounds(fallbackMonitor);
    restoringSnapshot = true;

    lanes.clear();
    activeLane = nullptr;

    std::unordered_set<uintptr_t> restoredWindowKeys;
    restoredWindowKeys.reserve(liveWindows.size());

    Lane *restoredActiveLane = nullptr;
    for (size_t laneIndex = 0; laneIndex < snapshot.lanes.size(); ++laneIndex) {
        const auto &laneSnapshot = snapshot.lanes[laneIndex];
        auto lane = std::make_unique<Lane>(
            fallbackMonitor,
            restored_mode_or_default(laneSnapshot.mode, KartaCore::default_mode_for_monitor(fallbackMonitor)));
        lane->set_ephemeral(laneSnapshot.ephemeral);

        for (size_t stackIndex = 0; stackIndex < laneSnapshot.stacks.size(); ++stackIndex) {
            const auto &stackSnapshot = laneSnapshot.stacks[stackIndex];
            auto stack = std::make_unique<KartaModel::Stack>(bounds.max.w, bounds.max.h, lane->get_mode());

            for (const auto &windowSnapshot : stackSnapshot.windows) {
                const auto it = windowsByKey.find(windowSnapshot.key);
                if (it == windowsByKey.end())
                    continue;

                const auto matchedWindow = it->second;
                auto window = std::make_unique<KartaModel::Window>(matchedWindow, windowSnapshot.geomH, lane->get_mode());
                window->restore_state(windowSnapshot.geomY,
                                      windowSnapshot.geomH,
                                      windowSnapshot.memY,
                                      windowSnapshot.memH);
                stack->append_restored_window(std::move(window));
                restoredWindowKeys.insert(KartaCore::window_key(matchedWindow));
                windowsByKey.erase(it);
            }

            if (stack->size() == 0)
                continue;

            const auto restoredWidth = KartaModel::StackWidth::from_snapshot(stackSnapshot.width);
            stack->restore_state(restoredWidth,
                                 stackSnapshot.geom,
                                 stackSnapshot.memGeom,
                                 stackSnapshot.fullscreened);
            if (!preserveRestoredGeometry) {
                if (!restoredWidth.is_free() || stackSnapshot.geom.w <= 0.0 || stackSnapshot.geom.h <= 0.0)
                    stack->update_width(restoredWidth, bounds.max.w, bounds.max.h);
                else if (lane->get_mode() == Mode::Column)
                    stack->set_geom_w(bounds.max.w);
                else
                    stack->set_geom_h(bounds.max.h);
                if (stackSnapshot.fullscreened)
                    stack->apply_width(restoredWidth, bounds.max.w, bounds.max.h);
                stack->set_geom_pos(bounds.max.x, bounds.max.y);
            }
            if (stackSnapshot.activeWindowKey != 0) {
                const auto activeWindowKey = stackSnapshot.activeWindowKey;
                stack->for_each_window([&](const PHLWINDOW& window) {
                    if (KartaCore::snapshot_window_key(window, snapshot.stableWindowKeys) == activeWindowKey)
                        stack->focus_window(window);
                });
            }
            lane->append_restored_stack(std::move(stack));
        }

        if (lane->empty())
            continue;

        lane->set_ephemeral(false);
        auto *lanePtr = lane.get();
        lanePtr->set_active_stack_by_index(laneSnapshot.activeStackIndex);
        auto *laneNode = insertLaneNode(std::move(lane), Direction::End);
        if (laneIndex == snapshot.activeLaneIndex)
            restoredActiveLane = lanePtr;
        if (!activeLane)
            activeLane = laneNode;
    }

    if (restoredActiveLane)
        setActiveLane(restoredActiveLane);
    else
        (void)getActiveLane();

    bool addedUnmatchedWindows = false;
    for (const auto &extraWindow : liveWindows) {
        if (restoredWindowKeys.contains(KartaCore::window_key(extraWindow)))
            continue;
        auto *lane = getActiveLane();
        if (!lane) {
            auto created = std::make_unique<Lane>(extraWindow);
            lane = created.get();
            activeLane = insertLaneNode(std::move(created), Direction::End);
        }
        lane->set_ephemeral(false);
        lane->add_active_window(extraWindow);
        addedUnmatchedWindows = true;
    }

    // Snapshot restoration runs for every workspace when the plugin loads or
    // when general:layout switches back to karta. Never actively call Hyprland
    // focus here: focusing a background workspace switches its monitor away
    // from the active karta, steals keyboard focus, and decouples multi-monitor
    // karta bindings. Keep workspace-local focus passive instead.
    bool adoptedDifferentFocus = false;
    PHLWINDOW rememberedWindow = activeLane && activeLane->data() ? activeLane->data()->get_active_window() : nullptr;
    if (adoptLiveFocusedWindow) {
        const auto liveFocused = Desktop::focusState() ? Desktop::focusState()->window() : nullptr;
        if (liveFocused &&
            KartaCore::HyprlandRuntime::windowWorkspaceId(liveFocused) == KartaCore::HyprlandRuntime::workspaceId(workspace)) {
            if (auto *liveLane = getLaneForWindow(liveFocused)) {
                const auto *previousLane = activeLane ? activeLane->data().get() : nullptr;
                if (liveLane != previousLane || !liveLane->is_active(liveFocused)) {
                    adoptedDifferentFocus = true;
                    setActiveLane(liveLane);
                    liveLane->focus_window(liveFocused, false);
                }
                rememberedWindow = liveFocused;
            }
        }
    }

    const bool effectivePreserveRestoredGeometry =
        preserveRestoredGeometry && !addedUnmatchedWindows && !adoptedDifferentFocus;
    if (!effectivePreserveRestoredGeometry)
        clearRestoredGeometryState();
    relayoutKarta(fallbackMonitor, !KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace), effectivePreserveRestoredGeometry);
    if (rememberedWindow)
        workspace->rememberFocusedWindow(rememberedWindow);

    restoringSnapshot = false;
    persistSnapshot();
    spdlog::info("restore_snapshot: workspace={} restored_lanes={} live_windows={}",
                 KartaCore::HyprlandRuntime::workspaceId(workspace),
                 snapshot.lanes.size(),
                 liveWindows.size());
    return true;
}

bool KartaLayout::maybeRestoreWorkspaceSnapshot() {
    if (snapshotRestoreAttempted)
        return false;

    snapshotRestoreAttempted = true;
    const auto workspace = getLayoutWorkspace();
    if (!workspace || !lanes.empty())
        return false;

    KartaLayoutState::repository().initialize();
    const auto snapshot = KartaLayoutState::repository().find(KartaCore::HyprlandRuntime::workspaceId(workspace));
    if (!snapshot)
        return false;

    return restoreSnapshot(*snapshot);
}
