/**
 * @file overview.cpp
 * @brief Read-only overview snapshot helpers for `KartaLayout`.
 */
#include <cstdint>
#include <unordered_map>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/output/Monitor.hpp>

#include "core/hyprland_runtime.h"
#include "core/window_key.h"
#include "layout/lane/lane.h"
#include "layout.h"

void KartaLayout::prepareForOverviewSnapshot() {
    // Overview captures whatever geometry the live layout currently exposes, so
    // the workspace runtime and lane geometry must be fresh before snapshotting.
    prepareForActionContext();

    const auto workspace = getLayoutWorkspace();
    if (!workspace)
        return;

    auto monitor = getVisibleKartaMonitor(KartaCore::HyprlandRuntime::monitorById(workspace->monitorID()));
    if (!monitor)
        return;

    // Snapshot preparation is read-only at the overview layer, but it still
    // asks the karta to relayout first so window boxes reflect the latest
    // monitor state, gaps, and fullscreen rules.
    relayoutKarta(monitor, !KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace));
}

KartaOverviewSnapshot KartaLayout::buildOverviewSnapshot() const {
    KartaOverviewSnapshot snapshot;

    const auto workspace = getLayoutWorkspace();
    if (!workspace)
        return snapshot;

    snapshot.workspaceId = KartaCore::HyprlandRuntime::workspaceId(workspace);

    const auto monitor = getVisibleKartaMonitor(KartaCore::HyprlandRuntime::monitorById(workspace->monitorID()));
    snapshot.monitorId = monitor ? monitor->m_id : workspace->monitorID();

    // The snapshot is intentionally lightweight: it carries only monitor/workspace
    // ids plus already-laid-out window boxes so overview model code stays pure.
    for (auto laneNode = lanes.first(); laneNode != nullptr; laneNode = laneNode->next()) {
        auto* lane = laneNode->data().get();
        if (!lane)
            continue;

        const auto windowBoxes = lane->capture_window_boxes();
        std::unordered_map<uintptr_t, PHLWINDOW> activeByWindowKey;
        activeByWindowKey.reserve(windowBoxes.size());
        lane->for_each_stack([&](auto* stack) {
            if (!stack)
                return;
            const auto stackActive = stack->get_active_window();
            stack->for_each_window([&](const PHLWINDOW& window) {
                if (window)
                    activeByWindowKey.emplace(KartaCore::window_key(window), stackActive);
            });
        });

        for (const auto& entry : windowBoxes) {
            if (!entry.window ||
                KartaCore::HyprlandRuntime::windowWorkspaceId(entry.window) != snapshot.workspaceId)
                continue;
            const auto it = activeByWindowKey.find(KartaCore::window_key(entry.window));
            if (it == activeByWindowKey.end())
                continue;
            snapshot.windows.push_back({
                .window = entry.window,
                .box = entry.box,
                .stackActiveWindow = it->second,
            });
        }
    }

    return snapshot;
}
