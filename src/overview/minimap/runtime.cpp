/** @file runtime.cpp
 * @brief Adapt the karta repository and overview preview to one shared map.
 */
#include "runtime.h"
#include "core/core.h"
#include "core/hyprland_runtime.h"
#include "core/layout_math.h"
#include "core/monitor_geometry_runtime.h"
#include "core/service_slot.h"
#include "layout/karta/internal.h"
#include "layout/karta/karta_workspace_repository.h"
#include "overview/render/state.h"
#include "overview/scene/geometry_utils.h"
#include "overview/session/session.h"
#include "plugin/config.h"
#include <hyprland/src/desktop/view/window/WindowMetadata.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/managers/SessionLockManager.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <spdlog/spdlog.h>

namespace Overview::Minimap {
namespace {

struct OverviewSelectionAnim {
    bool                               hasState = false;
    int                                kartaId = INVALID_KARTA_ID;
    std::pair<int, int>                tile{0, 0};
    int                                fromKartaId = INVALID_KARTA_ID;
    std::optional<std::pair<int, int>> fromTile;
    KartaCore::Box                     panel;
    BoxTransition                      transition{};
};

struct CachedMonitorPanels {
    KartaCore::Box docked;
    KartaCore::Box focused;
    bool           valid = false;
};

struct OverviewAttentionState {
    double                   fromWeight = 0.0;
    double                   toWeight = 0.0;
    steady_tp                transitionStartedAt;
    bool                     hasTransition = false;
    double                   fromVisibility = 1.0;
    double                   toVisibility = 1.0;
    steady_tp                visibilityStartedAt;
    bool                     hasVisibilityTransition = false;
    bool                     pointerHovering = false;
    int                      hoverMonitorId = INVALID_MONITOR_ID;
    std::optional<steady_tp> holdUntil;
    SP<CEventLoopTimer>      timer;
};

struct MinimapState {
    std::optional<steady_tp>                     switchedAt;
    std::optional<steady_tp>                     desktopDismissedAt;
    double                                       desktopDismissFromOpacity = 1.0;
    int                                          hudMonitor = INVALID_MONITOR_ID;
    int                                          desktopFromKarta = INVALID_KARTA_ID;
    std::optional<std::pair<int, int>>           desktopFromTile;
    SP<CEventLoopTimer>                          hudTimer;
    std::unordered_map<int, OverviewSelectionAnim> overviewSelections;
    std::unordered_map<int, CachedMonitorPanels> cachedPanels;
    OverviewAttentionState                       attention;
};

KartaCore::ServiceSlot<MinimapState>& minimapStateSlot() {
    static KartaCore::ServiceSlot<MinimapState> slot;
    return slot;
}

bool is_overview_active() {
    return sessionSlot().hasInstance() && session().active();
}

void damage_monitor_safe(const PHLMONITOR& monitor) {
    if (monitor && g_pHyprRenderer)
        g_pHyprRenderer->damageMonitor(monitor);
}

void damage_all_enabled_monitors(bool scheduleFrames, int excludingMonitorId = INVALID_MONITOR_ID) {
    for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
        if (!monitor || !monitor->m_enabled)
            continue;
        if (excludingMonitorId != INVALID_MONITOR_ID && static_cast<int>(monitor->m_id) == excludingMonitorId)
            continue;
        damage_monitor_safe(monitor);
        if (scheduleFrames)
            monitor->scheduleFrame();
    }
}

void reset_internal(int excludingMonitorId) {
    if (minimapStateSlot().hasInstance()) {
        auto& state = minimapStateSlot().get();
        damage_all_enabled_monitors(true, excludingMonitorId);
        if (state.hudTimer) {
            if (g_pEventLoopManager)
                g_pEventLoopManager->removeTimer(state.hudTimer);
            state.hudTimer.reset();
        }
        if (state.attention.timer) {
            if (g_pEventLoopManager)
                g_pEventLoopManager->removeTimer(state.attention.timer);
            state.attention.timer.reset();
        }
        minimapStateSlot().reset();
    }
    if (!is_overview_active() && renderStateSlot().hasInstance())
        renderState().clearTextCache();
}

bool attention_transition_active(const OverviewAttentionState& attention, steady_tp now) {
    return attention.hasTransition && now >= attention.transitionStartedAt &&
           now - attention.transitionStartedAt < kMapAttentionDuration;
}

bool visibility_transition_active(const OverviewAttentionState& attention, steady_tp now) {
    return attention.hasVisibilityTransition && now >= attention.visibilityStartedAt &&
           now - attention.visibilityStartedAt < kMapVisibilityDuration;
}

double evaluate_attention_weight(const OverviewAttentionState& attention, steady_tp now) {
    if (!attention.hasTransition)
        return clamp01(attention.toWeight);
    if (kMapAttentionDuration.count() <= 0)
        return clamp01(attention.toWeight);
    const auto elapsed = std::chrono::duration<double>(now - attention.transitionStartedAt).count();
    const auto total = std::chrono::duration<double>(kMapAttentionDuration).count();
    const double t = easeOutCubic(elapsed / total);
    return clamp01(attention.fromWeight + (attention.toWeight - attention.fromWeight) * t);
}

double evaluate_visibility_weight(const OverviewAttentionState& attention, steady_tp now) {
    if (!attention.hasVisibilityTransition)
        return clamp01(attention.toVisibility);
    if (kMapVisibilityDuration.count() <= 0)
        return clamp01(attention.toVisibility);
    const auto elapsed = std::chrono::duration<double>(now - attention.visibilityStartedAt).count();
    const auto total = std::chrono::duration<double>(kMapVisibilityDuration).count();
    const double t = easeOutCubic(elapsed / total);
    return clamp01(attention.fromVisibility + (attention.toVisibility - attention.fromVisibility) * t);
}

void ensure_attention_timer(MinimapState& state) {
    if (state.attention.timer || !g_pEventLoopManager)
        return;

    state.attention.timer = makeShared<CEventLoopTimer>(std::nullopt, [](const SP<CEventLoopTimer>& timer, void*) {
        if (!minimapStateSlot().hasInstance() || !is_overview_active()) {
            timer->updateTimeout(std::nullopt);
            return;
        }
        auto& current = minimapStateSlot().get();
        auto& attention = current.attention;
        const auto now = std::chrono::steady_clock::now();

        if (attention.holdUntil && now >= *attention.holdUntil) {
            attention.holdUntil.reset();
            if (!attention.pointerHovering && attention.toVisibility > 0.5 && attention.toWeight > 0.0) {
                attention.fromWeight = evaluate_attention_weight(attention, now);
                attention.toWeight = 0.0;
                attention.transitionStartedAt = now;
                attention.hasTransition = true;
            }
        }

        const bool focusRunning = attention_transition_active(attention, now);
        const bool visRunning = visibility_transition_active(attention, now);
        if (focusRunning || visRunning) {
            timer->updateTimeout(std::chrono::milliseconds(16));
            damage_all_enabled_monitors(true);
            return;
        }

        bool settledDamage = false;
        if (attention.hasTransition) {
            attention.hasTransition = false;
            attention.fromWeight = attention.toWeight;
            settledDamage = true;
        }
        if (attention.hasVisibilityTransition) {
            attention.hasVisibilityTransition = false;
            attention.fromVisibility = attention.toVisibility;
            settledDamage = true;
        }
        if (settledDamage)
            damage_all_enabled_monitors(true);

        if (attention.holdUntil && !attention.pointerHovering && attention.toVisibility > 0.5 && now < *attention.holdUntil) {
            const auto sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(*attention.holdUntil - now);
            timer->updateTimeout(std::max(std::chrono::milliseconds(16), sleepMs));
        } else {
            timer->updateTimeout(std::nullopt);
        }
    }, nullptr);
    g_pEventLoopManager->addTimer(state.attention.timer);
}

void schedule_attention_timer(MinimapState& state, steady_tp now) {
    ensure_attention_timer(state);
    auto& attention = state.attention;
    if (!attention.timer)
        return;

    if (attention_transition_active(attention, now) || visibility_transition_active(attention, now)) {
        attention.timer->updateTimeout(std::chrono::milliseconds(16));
    } else if (attention.holdUntil && !attention.pointerHovering && attention.toVisibility > 0.5 && now < *attention.holdUntil) {
        const auto sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(*attention.holdUntil - now);
        attention.timer->updateTimeout(std::max(std::chrono::milliseconds(16), sleepMs));
    } else {
        attention.timer->updateTimeout(std::nullopt);
    }
}

void set_attention_target(MinimapState& state, double target, steady_tp now) {
    auto& attention = state.attention;
    const double clampedTarget = clamp01(target);
    const double currentWeight = evaluate_attention_weight(attention, now);
    const bool changed = std::abs(attention.toWeight - clampedTarget) > 1e-4 ||
                         (!attention.hasTransition && std::abs(currentWeight - clampedTarget) > 1e-4);
    if (changed) {
        attention.fromWeight = currentWeight;
        attention.toWeight = clampedTarget;
        attention.transitionStartedAt = now;
        attention.hasTransition = std::abs(currentWeight - clampedTarget) > 1e-4;
        damage_all_enabled_monitors(true);
    }
    schedule_attention_timer(state, now);
}

void set_visibility_target(MinimapState& state, double target, steady_tp now) {
    auto& attention = state.attention;
    const double clampedTarget = clamp01(target);
    const double currentVis = evaluate_visibility_weight(attention, now);
    const bool changed = std::abs(attention.toVisibility - clampedTarget) > 1e-4 ||
                         (!attention.hasVisibilityTransition && std::abs(currentVis - clampedTarget) > 1e-4);
    if (changed) {
        attention.fromVisibility = currentVis;
        attention.toVisibility = clampedTarget;
        attention.visibilityStartedAt = now;
        attention.hasVisibilityTransition = std::abs(currentVis - clampedTarget) > 1e-4;
        damage_all_enabled_monitors(true);
    }
    schedule_attention_timer(state, now);
}

PHLMONITOR monitor_at_global_point(double globalX, double globalY) {
    for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
        if (!monitor || !monitor->m_enabled)
            continue;
        if (globalX >= monitor->m_position.x && globalX < monitor->m_position.x + monitor->m_size.x &&
            globalY >= monitor->m_position.y && globalY < monitor->m_position.y + monitor->m_size.y)
            return monitor;
    }
    return KartaCore::HyprlandRuntime::monitorFromCursor();
}

struct CollectedWindow {
    PHLWINDOW      window;
    KartaCore::Box box;
    bool           floating = false;
    bool           active = false;
};

struct KartaWindowSet {
    std::vector<CollectedWindow> windows;
    std::string                  summary;
};

std::unordered_map<int, KartaWindowSet> collect_karta_windows_for_monitor(
    const std::vector<KartaLayoutState::KartaWorkspaceRecord>& records,
    int monitorId,
    size_t maxSummaryNames) {
    std::unordered_map<int, KartaWindowSet> resultByKarta;
    std::unordered_map<WORKSPACEID, std::vector<int>> workspaceToKartas;
    std::unordered_set<const void*> activeWindows;
    std::unordered_map<const void*, KartaCore::Box> logicalBoxes;
    std::unordered_set<WORKSPACEID> snapshottedWorkspaces;

    for (const auto& record : records) {
        resultByKarta.emplace(record.kartaId, KartaWindowSet{});
        if (monitorId < 0)
            continue;

        std::vector<WorkspaceBinding> bindings;
        bindings.reserve(record.members.size());
        for (const auto& member : record.members) {
            bindings.push_back({
                .monitorId = member.monitorId,
                .workspaceId = member.workspaceId,
                .special = member.special,
            });
        }

        for (const auto workspaceId : boundWorkspacesForMonitor(bindings, monitorId)) {
            const auto workspace = KartaCore::HyprlandRuntime::workspaceById(workspaceId);
            const int runtimeMonitorId = (workspace && workspace->monitorID() != MONITOR_INVALID)
                ? static_cast<int>(workspace->monitorID())
                : INVALID_MONITOR_ID;
            if (!workspaceRuntimeMatchesMonitor(runtimeMonitorId, monitorId))
                continue;

            workspaceToKartas[workspaceId].push_back(record.kartaId);
            if (!snapshottedWorkspaces.insert(workspaceId).second)
                continue;

            if (workspace) {
                if (const auto lastFocused = workspace->getLastFocusedWindow())
                    activeWindows.insert(lastFocused.get());
            }
            if (const auto* layout = KartaLayoutInternal::get_karta_for_workspace(workspaceId)) {
                const auto snapshot = layout->buildOverviewSnapshot();
                for (const auto& entry : snapshot.windows) {
                    if (entry.window && entry.box.w > 1.0 && entry.box.h > 1.0)
                        logicalBoxes.emplace(entry.window.get(), entry.box);
                }
            }
        }
    }

    if (workspaceToKartas.empty())
        return resultByKarta;

    struct AppIdBuckets {
        std::vector<std::string> active;
        std::vector<std::string> other;
    };
    std::unordered_map<int, AppIdBuckets> appIdsByKarta;

    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (!window || !window->mapped() || window->isHidden())
            continue;
        const auto workspaceId = KartaCore::HyprlandRuntime::windowWorkspaceId(window);
        const auto wsIt = workspaceToKartas.find(workspaceId);
        if (wsIt == workspaceToKartas.end())
            continue;

        KartaCore::Box box;
        if (const auto it = logicalBoxes.find(window.get()); !window->isFloating() && it != logicalBoxes.end()) {
            box = it->second;
        } else {
            const auto surfaceBox = window->getWindowMainSurfaceBox();
            box = {surfaceBox.x, surfaceBox.y, surfaceBox.w, surfaceBox.h};
        }
        if (box.w <= 1.0 || box.h <= 1.0)
            continue;

        const bool isActive = activeWindows.contains(window.get());
        auto label = window->metadata().appID();
        if (label.empty())
            label = window->metadata().title();

        for (const int kartaId : wsIt->second) {
            resultByKarta[kartaId].windows.push_back({
                .window = window,
                .box = box,
                .floating = window->isFloating(),
                .active = isActive,
            });
            auto& buckets = appIdsByKarta[kartaId];
            if (isActive)
                buckets.active.push_back(label);
            else
                buckets.other.push_back(label);
        }
    }

    for (auto& [kartaId, windowSet] : resultByKarta) {
        std::stable_sort(windowSet.windows.begin(), windowSet.windows.end(),
                         [](const CollectedWindow& lhs, const CollectedWindow& rhs) {
                             if (lhs.floating != rhs.floating)
                                 return !lhs.floating && rhs.floating;
                             return !lhs.active && rhs.active;
                         });
        if (const auto it = appIdsByKarta.find(kartaId); it != appIdsByKarta.end()) {
            auto& active = it->second.active;
            const auto& other = it->second.other;
            active.insert(active.end(), other.begin(), other.end());
            windowSet.summary = summarizeApps(active, maxSummaryNames);
        }
    }

    return resultByKarta;
}

std::vector<ThumbnailWindow> project_thumbnails(const std::vector<CollectedWindow>& windows, const KartaCore::Box& previewBox) {
    std::vector<ThumbnailWindow> projected;
    if (windows.empty() || previewBox.w <= 4.0 || previewBox.h <= 4.0)
        return projected;

    std::vector<KartaCore::OverviewRect> rects;
    rects.reserve(windows.size());
    for (const auto& entry : windows) {
        rects.push_back({
            .x0 = entry.box.x,
            .x1 = entry.box.x + entry.box.w,
            .y0 = entry.box.y,
            .y1 = entry.box.y + entry.box.h,
        });
    }

    const auto projection = KartaCore::compute_overview_projection(rects, previewBox);
    if (projection.width <= 0.0 || projection.height <= 0.0)
        return projected;

    projected.reserve(windows.size());
    for (const auto& entry : windows) {
        projected.push_back({
            .window = entry.window,
            .box = {
                previewBox.x + projection.offset.x + (entry.box.x - projection.min.x) * projection.scale,
                previewBox.y + projection.offset.y + (entry.box.y - projection.min.y) * projection.scale,
                std::max(4.0, entry.box.w * projection.scale),
                std::max(4.0, entry.box.h * projection.scale),
            },
        });
    }
    return projected;
}

// Pure read-only karta-list and layout builder (never mutates animation state).
struct PreparedMapInput {
    std::vector<Karta> kartas;
    int                activeKartaId = INVALID_KARTA_ID;
    int                selectedKartaId = INVALID_KARTA_ID;
    KartaCore::Box     area;
};

PreparedMapInput prepare_map_input(const PHLMONITOR& monitor,
                                   const std::vector<KartaLayoutState::KartaWorkspaceRecord>& records,
                                   int activeKartaId,
                                   bool inOverview,
                                   const std::unordered_map<int, KartaWindowSet>* windowsByKarta) {
    PreparedMapInput input;
    input.activeKartaId = activeKartaId;
    input.selectedKartaId = activeKartaId;
    if (!monitor)
        return input;

    input.kartas.reserve(records.size() + 4);
    for (const auto& record : records) {
        std::string summary;
        int windowCount = 0;
        if (windowsByKarta) {
            if (const auto it = windowsByKarta->find(record.kartaId); it != windowsByKarta->end()) {
                summary = it->second.summary;
                windowCount = static_cast<int>(it->second.windows.size());
            }
        }
        input.kartas.push_back({
            .id = record.kartaId,
            .x = record.tileX,
            .y = record.tileY,
            .temporary = record.ephemeral,
            .synthetic = false,
            .summary = std::move(summary),
            .windowCount = windowCount,
            .lastActiveOrder = record.lastActiveOrder,
        });
    }

    if (inOverview) {
        const auto& overview = session();
        input.selectedKartaId = overview.model().selectionKartaId().value_or(input.selectedKartaId);
        for (const auto& node : overview.model().kartaGraph()) {
            const auto previewOrder = overview.previewActiveOrder(node.kartaId);
            const auto existing = std::find_if(input.kartas.begin(), input.kartas.end(),
                                               [&](const auto& c) { return c.id == node.kartaId; });
            if (existing == input.kartas.end()) {
                input.kartas.push_back({
                    .id = node.kartaId,
                    .x = node.tileX,
                    .y = node.tileY,
                    .temporary = false,
                    .synthetic = node.synthetic,
                    .lastActiveOrder = previewOrder,
                });
            } else {
                existing->x = node.tileX;
                existing->y = node.tileY;
                existing->lastActiveOrder = std::max(existing->lastActiveOrder, previewOrder);
            }
        }
    }

    input.area = KartaCore::logical_workarea_box(monitor, 0);
    input.area.x -= monitor->m_position.x;
    input.area.y -= monitor->m_position.y;
    return input;
}

Map build_map_layout_readonly(const PHLMONITOR& monitor,
                              const std::vector<KartaLayoutState::KartaWorkspaceRecord>& records,
                              int activeKartaId,
                              bool inOverview,
                              double focusWeight,
                              const std::unordered_map<int, KartaWindowSet>* windowsByKarta,
                              CachedMonitorPanels* outPanelBounds = nullptr) {
    if (!monitor)
        return {};

    auto input = prepare_map_input(monitor, records, activeKartaId, inOverview, windowsByKarta);
    if (!inOverview)
        return layout(std::move(input.kartas), input.activeKartaId, input.selectedKartaId, input.area, MapMode::DesktopCenter);

    if (outPanelBounds) {
        const auto docked = layout(input.kartas, input.activeKartaId, input.selectedKartaId, input.area, MapMode::OverviewCompact);
        const auto focused = layout(input.kartas, input.activeKartaId, input.selectedKartaId, input.area, MapMode::OverviewFocused);
        outPanelBounds->docked = docked.panel;
        outPanelBounds->focused = focused.panel;
        outPanelBounds->valid = !docked.cells.empty();
    }
    return layoutOverview(std::move(input.kartas), input.activeKartaId, input.selectedKartaId, input.area, focusWeight);
}

CachedMonitorPanels resolve_monitor_panel_bounds(MinimapState& state, const PHLMONITOR& monitor) {
    const int monitorId = static_cast<int>(monitor->m_id);
    if (const auto it = state.cachedPanels.find(monitorId); it != state.cachedPanels.end() && it->second.valid)
        return it->second;

    CachedMonitorPanels bounds{};
    auto& repository = KartaLayoutState::kartaRepository();
    (void)build_map_layout_readonly(monitor, repository.kartas(), repository.activeKartaId(), true, 0.0, nullptr, &bounds);
    state.cachedPanels[monitorId] = bounds;
    return bounds;
}

std::optional<KartaCore::Box> update_and_evaluate_selection_outline(const Map& map,
                                                                    const Cell* selectedCell,
                                                                    const PHLMONITOR& monitor,
                                                                    bool inOverview,
                                                                    steady_tp now) {
    if (!selectedCell || !monitor)
        return std::nullopt;

    if (!inOverview) {
        if (!minimapStateSlot().hasInstance())
            return selectedCell->box;

        const auto& state = minimapStateSlot().get();
        if (!state.switchedAt)
            return selectedCell->box;

        const auto startBox = resolveSelectionStartBox(map, state.desktopFromKarta, state.desktopFromTile, *selectedCell);
        return evaluateBoxTransition({startBox, selectedCell->box, *state.switchedAt}, now, kMapSelectionDuration);
    }

    auto& overviewSelection = minimapStateSlot().get().overviewSelections[static_cast<int>(monitor->m_id)];
    const std::pair<int, int> currentTile{selectedCell->karta.x, selectedCell->karta.y};
    if (!overviewSelection.hasState) {
        overviewSelection = {
            .hasState = true,
            .kartaId = selectedCell->karta.id,
            .tile = currentTile,
            .fromKartaId = selectedCell->karta.id,
            .fromTile = currentTile,
            .panel = map.panel,
            .transition = {selectedCell->box, selectedCell->box, now - kMapSelectionDuration},
        };
    } else if (overviewSelection.kartaId != selectedCell->karta.id || overviewSelection.tile != currentTile) {
        const int previousKartaId = overviewSelection.kartaId;
        const auto previousTile = overviewSelection.tile;
        const auto previousCell = std::find_if(map.cells.begin(), map.cells.end(),
                                               [&](const auto& cell) {
                                                   return !cell.create && cell.karta.id == previousKartaId;
                                               });
        const bool previousStationary = previousCell != map.cells.end() &&
                                        Overview::boxesMatch(overviewSelection.panel, map.panel) &&
                                        Overview::boxesMatch(previousCell->box, overviewSelection.transition.to);
        const auto startBox = previousStationary
            ? evaluateBoxTransition(overviewSelection.transition, now, kMapSelectionDuration)
            : resolveSelectionStartBox(map, previousKartaId, previousTile, *selectedCell);
        overviewSelection = {
            .hasState = true,
            .kartaId = selectedCell->karta.id,
            .tile = currentTile,
            .fromKartaId = previousKartaId,
            .fromTile = previousTile,
            .panel = map.panel,
            .transition = {startBox, selectedCell->box, now},
        };
    } else if (!Overview::boxesMatch(overviewSelection.panel, map.panel) ||
               !Overview::boxesMatch(overviewSelection.transition.to, selectedCell->box)) {
        if (boxTransitionActive(overviewSelection.transition, now, kMapSelectionDuration)) {
            overviewSelection.transition.from = resolveSelectionStartBox(
                map, overviewSelection.fromKartaId, overviewSelection.fromTile, *selectedCell);
        } else {
            overviewSelection.transition.from = selectedCell->box;
        }
        overviewSelection.panel = map.panel;
        overviewSelection.transition.to = selectedCell->box;
    }

    return evaluateBoxTransition(overviewSelection.transition, now, kMapSelectionDuration);
}

} // namespace

int displayMonitorId() {
    const auto active = is_overview_active();
    const auto* selection = active ? session().model().selection() : nullptr;
    const int selectedMonitorId = selection ? selection->monitorId : INVALID_MONITOR_ID;
    const int originMonitorId = active ? session().model().origin().monitorId : INVALID_MONITOR_ID;
    const int hudMonitorId = minimapStateSlot().hasInstance() ? minimapStateSlot().get().hudMonitor : INVALID_MONITOR_ID;
    return resolveDisplayMonitorId(active, selectedMonitorId, originMonitorId, hudMonitorId);
}

double overviewAttentionWeight(steady_tp now) {
    if (!is_overview_active() || !minimapStateSlot().hasInstance())
        return 0.0;
    return evaluate_attention_weight(minimapStateSlot().get().attention, now);
}

double overviewVisibilityWeight(steady_tp now) {
    if (!is_overview_active())
        return 0.0;
    if (!minimapStateSlot().hasInstance())
        return 1.0;
    return evaluate_visibility_weight(minimapStateSlot().get().attention, now);
}

void notifyOverviewKartaActivity() {
    if (!is_overview_active())
        return;
    const auto now = std::chrono::steady_clock::now();
    auto& state = minimapStateSlot().get();
    state.cachedPanels.clear();
    const double currentVis = evaluate_visibility_weight(state.attention, now);
    state.attention.holdUntil = now + kMapAttentionHoldDuration;
    if (currentVis <= 0.01) {
        // When waking from hidden (after move_focus), bloom directly in screen center
        // instead of sliding in from an invisible top-right corner.
        state.attention.fromWeight = 1.0;
        state.attention.toWeight = 1.0;
        state.attention.hasTransition = false;
    } else {
        set_attention_target(state, 1.0, now);
    }
    set_visibility_target(state, 1.0, now);
    damage_all_enabled_monitors(true);
}

void notifyOverviewWindowActivity() {
    if (!is_overview_active())
        return;
    const auto now = std::chrono::steady_clock::now();
    auto& state = minimapStateSlot().get();
    state.cachedPanels.clear();
    state.attention.holdUntil.reset();
    state.attention.pointerHovering = false;
    state.attention.hoverMonitorId = INVALID_MONITOR_ID;
    const double currentWeight = evaluate_attention_weight(state.attention, now);
    state.attention.fromWeight = currentWeight;
    state.attention.toWeight = currentWeight;
    state.attention.hasTransition = false;
    set_visibility_target(state, 0.0, now);
    damage_all_enabled_monitors(true);
}

void updateOverviewPointerHover(double globalX, double globalY) {
    if (!is_overview_active() || !minimapStateSlot().hasInstance())
        return;
    static auto layoutName = CConfigValue<std::string>("general:layout");
    if (*layoutName != "karta" || !karta::plugin_config::kartaMap())
        return;

    const auto now = std::chrono::steady_clock::now();
    auto& state = minimapStateSlot().get();
    auto& attention = state.attention;

    // Only hold the centered map open while the user hovers inside it; hovering
    // the top-right docked minimap keeps it stationary so clicking never chases
    // a panel fleeing to the center of the monitor.
    if (attention.toVisibility <= 0.5 || attention.toWeight <= 0.5) {
        attention.pointerHovering = false;
        attention.hoverMonitorId = INVALID_MONITOR_ID;
        return;
    }

    const auto monitor = monitor_at_global_point(globalX, globalY);
    bool hovering = false;
    int hoveredMonitorId = INVALID_MONITOR_ID;
    if (monitor && monitor->m_enabled) {
        const auto bounds = resolve_monitor_panel_bounds(state, monitor);
        if (bounds.valid) {
            const double x = globalX - monitor->m_position.x;
            const double y = globalY - monitor->m_position.y;
            hovering = pointInBox(bounds.focused, x, y);
            if (hovering)
                hoveredMonitorId = static_cast<int>(monitor->m_id);
        }
    }

    if (hovering == attention.pointerHovering && hoveredMonitorId == attention.hoverMonitorId)
        return;

    attention.pointerHovering = hovering;
    attention.hoverMonitorId = hoveredMonitorId;
    if (hovering) {
        schedule_attention_timer(state, now);
    } else if (!attention.holdUntil || now >= *attention.holdUntil) {
        attention.holdUntil.reset();
        set_attention_target(state, 0.0, now);
    } else {
        schedule_attention_timer(state, now);
    }
}

void handleMonitorRemoved(int monitorId) {
    if (!minimapStateSlot().hasInstance())
        return;
    auto& state = minimapStateSlot().get();
    state.overviewSelections.erase(monitorId);
    state.cachedPanels.erase(monitorId);
    if (state.attention.hoverMonitorId == monitorId) {
        const auto now = std::chrono::steady_clock::now();
        state.attention.pointerHovering = false;
        state.attention.hoverMonitorId = INVALID_MONITOR_ID;
        if (!state.attention.holdUntil || now >= *state.attention.holdUntil) {
            state.attention.holdUntil.reset();
            set_attention_target(state, 0.0, now);
        }
    }
    if (!is_overview_active() && state.hudMonitor == monitorId) {
        if (!state.switchedAt) {
            state.hudMonitor = INVALID_MONITOR_ID;
            return;
        }
        int replacementMonitorId = INVALID_MONITOR_ID;
        for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
            if (!monitor || !monitor->m_enabled)
                continue;
            const int candidateId = static_cast<int>(monitor->m_id);
            if (candidateId != monitorId) {
                replacementMonitorId = candidateId;
                break;
            }
        }
        if (replacementMonitorId != INVALID_MONITOR_ID) {
            state.hudMonitor = replacementMonitorId;
            damage_all_enabled_monitors(true, monitorId);
        } else {
            reset_internal(monitorId);
        }
    }
}

void notifyDesktopWindowFocus() {
    if (is_overview_active() || !minimapStateSlot().hasInstance())
        return;
    auto& state = minimapStateSlot().get();
    if (!state.switchedAt || state.desktopDismissedAt)
        return;

    const auto now = std::chrono::steady_clock::now();
    const double currentAlpha = alpha(now);
    if (currentAlpha <= 0.0) {
        state.switchedAt.reset();
        state.desktopFromKarta = INVALID_KARTA_ID;
        state.desktopFromTile.reset();
        state.hudMonitor = INVALID_MONITOR_ID;
        if (state.hudTimer)
            state.hudTimer->updateTimeout(std::nullopt);
        damage_all_enabled_monitors(true);
        return;
    }

    state.desktopDismissedAt = now;
    state.desktopDismissFromOpacity = currentAlpha;
    if (state.hudTimer)
        state.hudTimer->updateTimeout(std::chrono::milliseconds(16));
    damage_all_enabled_monitors(true);
    spdlog::debug("karta_minimap: desktop HUD dismissed early monitor={}", state.hudMonitor);
}

void notifySwitch(int fromKarta, int toKarta, std::optional<std::pair<int, int>> fromTile) {
    if (fromKarta == toKarta || fromKarta < 0 || toKarta < 0)
        return;
    auto monitor = KartaCore::monitorForKeyboardAction();
    if (!monitor || !monitor->m_enabled) {
        monitor = nullptr;
        for (const auto& candidate : KartaCore::HyprlandRuntime::monitors()) {
            if (candidate && candidate->m_enabled) {
                monitor = candidate;
                break;
            }
        }
    }
    if (!monitor)
        return;

    auto& state = minimapStateSlot().get();
    state.hudMonitor = static_cast<int>(monitor->m_id);
    state.desktopFromKarta = fromKarta;
    state.desktopFromTile = std::move(fromTile);
    state.switchedAt = std::chrono::steady_clock::now();
    state.desktopDismissedAt.reset();
    state.desktopDismissFromOpacity = 1.0;

    // A quiet Wayland output may stop producing frames. A render.pre callback
    // cannot wake that output to animate or expire its own HUD; own the
    // deadline in the compositor event loop and tick during the slide and fade.
    if (!state.hudTimer && g_pEventLoopManager) {
        state.hudTimer = makeShared<CEventLoopTimer>(std::nullopt, [](const SP<CEventLoopTimer>& timer, void*) {
            if (!minimapStateSlot().hasInstance()) {
                timer->updateTimeout(std::nullopt);
                return;
            }
            auto& current = minimapStateSlot().get();
            if (!current.switchedAt) {
                timer->updateTimeout(std::nullopt);
                return;
            }
            const auto now = std::chrono::steady_clock::now();
            const auto elapsed = now - *current.switchedAt;
            const auto slideEnd = kMapSelectionDuration + std::chrono::milliseconds(16);
            const auto fadeStart = std::chrono::milliseconds(1300);
            const auto expireAt = std::chrono::milliseconds(1500);
            const bool dismissExpired = current.desktopDismissedAt &&
                                        (now - *current.desktopDismissedAt) >= kMapVisibilityDuration;
            const int monitorId = current.hudMonitor;
            if (elapsed >= expireAt || dismissExpired) {
                current.switchedAt.reset();
                current.desktopDismissedAt.reset();
                current.desktopDismissFromOpacity = 1.0;
                current.desktopFromKarta = INVALID_KARTA_ID;
                current.desktopFromTile.reset();
                current.hudMonitor = INVALID_MONITOR_ID;
                timer->updateTimeout(std::nullopt);
                if (!is_overview_active() && renderStateSlot().hasInstance())
                    renderState().clearTextCache();
                spdlog::debug("karta_minimap: expired monitor={}", monitorId);
            } else if (current.desktopDismissedAt || elapsed < slideEnd || elapsed >= fadeStart) {
                timer->updateTimeout(std::chrono::milliseconds(16));
            } else {
                const auto sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(fadeStart - elapsed);
                timer->updateTimeout(std::max(std::chrono::milliseconds(16), sleepMs));
            }
            damage_all_enabled_monitors(true);
        }, nullptr);
        g_pEventLoopManager->addTimer(state.hudTimer);
    }
    if (state.hudTimer)
        state.hudTimer->updateTimeout(std::chrono::milliseconds(16));
    damage_all_enabled_monitors(true);
    spdlog::debug("karta_minimap: switch from={} to={} monitor={}", fromKarta, toKarta, state.hudMonitor);
}

void reset() {
    reset_internal(INVALID_MONITOR_ID);
}

double alpha(steady_tp now) {
    if (is_overview_active())
        return overviewVisibilityWeight(now);
    if (!minimapStateSlot().hasInstance())
        return 0.0;
    const auto& state = minimapStateSlot().get();
    const double elapsedMs = state.switchedAt
        ? std::chrono::duration<double, std::milli>(now - *state.switchedAt).count()
        : -1.0;
    const double dismissMs = state.desktopDismissedAt
        ? std::chrono::duration<double, std::milli>(now - *state.desktopDismissedAt).count()
        : -1.0;
    return desktopHudOpacity(elapsedMs, dismissMs, state.desktopDismissFromOpacity);
}

bool visible(const PHLMONITOR& monitor, steady_tp now) {
    static auto layoutName = CConfigValue<std::string>("general:layout");
    if (!monitor || !monitor->m_enabled)
        return false;
    const bool overviewActive = is_overview_active();
    const bool desktopHudActive = minimapStateSlot().hasInstance() && minimapStateSlot().get().switchedAt.has_value();
    return *layoutName == "karta"
        && (!g_pSessionLockManager || !g_pSessionLockManager->isSessionLocked())
        && karta::plugin_config::kartaMap()
        && shouldDisplayOnMonitor(overviewActive, static_cast<int>(monitor->m_id), desktopHudActive)
        && alpha(now) > 0;
}

bool animating(const PHLMONITOR& monitor, steady_tp now) {
    if (!visible(monitor, now) || !minimapStateSlot().hasInstance())
        return false;
    const auto& state = minimapStateSlot().get();
    if (is_overview_active()) {
        if (attention_transition_active(state.attention, now) || visibility_transition_active(state.attention, now))
            return true;
        if (const auto it = state.overviewSelections.find(static_cast<int>(monitor->m_id));
            it != state.overviewSelections.end()) {
            return it->second.hasState && boxTransitionActive(it->second.transition, now, kMapSelectionDuration);
        }
        return false;
    }
    if (!state.switchedAt)
        return false;
    if (state.desktopDismissedAt && now >= *state.desktopDismissedAt &&
        now - *state.desktopDismissedAt < kMapVisibilityDuration)
        return true;
    const auto elapsed = now - *state.switchedAt;
    return elapsed < kMapSelectionDuration ||
           (elapsed >= std::chrono::milliseconds(1300) && elapsed < std::chrono::milliseconds(1500));
}

RenderMap renderMapForMonitor(const PHLMONITOR& monitor, steady_tp now) {
    RenderMap renderMap;
    if (!monitor)
        return renderMap;

    const bool inOverview = is_overview_active();
    const double focusWeight = inOverview ? overviewAttentionWeight(now) : 1.0;
    const auto workarea = KartaCore::logical_workarea_box(monitor, 0);
    const size_t maxSummaryNames = summaryNameLimit(workarea, inOverview, focusWeight);
    auto& repository = KartaLayoutState::kartaRepository();
    const auto records = repository.kartas();
    const auto windowsByKarta = collect_karta_windows_for_monitor(records, static_cast<int>(monitor->m_id), maxSummaryNames);

    CachedMonitorPanels panelBounds{};
    renderMap.map = build_map_layout_readonly(monitor,
                                              records,
                                              repository.activeKartaId(),
                                              inOverview,
                                              focusWeight,
                                              &windowsByKarta,
                                              inOverview ? &panelBounds : nullptr);
    if (inOverview) {
        minimapStateSlot().get().cachedPanels[static_cast<int>(monitor->m_id)] = panelBounds;
    }

    renderMap.monitorBox = {0.0, 0.0, monitor->m_size.x, monitor->m_size.y};
    renderMap.focusedMonitor = !inOverview || static_cast<int>(monitor->m_id) == displayMonitorId();
    renderMap.backdropDimAlpha = inOverview ? overviewBackdropDimAlpha(focusWeight) : 0.0;
    renderMap.prominence = inOverview ? overviewMonitorProminence(renderMap.focusedMonitor, focusWeight) : 1.0;

    const Cell* selectedCell = nullptr;
    renderMap.cells.reserve(renderMap.map.cells.size());
    for (const auto& cell : renderMap.map.cells) {
        if (cell.selected)
            selectedCell = &cell;
        RenderCell renderCell{.cell = cell, .windows = {}};
        if (!cell.create && !cell.karta.synthetic) {
            if (const auto it = windowsByKarta.find(cell.karta.id); it != windowsByKarta.end())
                renderCell.windows = project_thumbnails(it->second.windows, cell.previewBox);
        }
        renderMap.cells.push_back(std::move(renderCell));
    }

    renderMap.selectionOutlineBox = update_and_evaluate_selection_outline(renderMap.map, selectedCell, monitor, inOverview, now);
    return renderMap;
}

Map mapForMonitor(const PHLMONITOR& monitor, steady_tp now) {
    if (!monitor)
        return {};
    const bool inOverview = is_overview_active();
    const double focusWeight = inOverview ? overviewAttentionWeight(now) : 1.0;
    auto& repository = KartaLayoutState::kartaRepository();
    return build_map_layout_readonly(monitor, repository.kartas(), repository.activeKartaId(), inOverview, focusWeight, nullptr);
}

bool handleOverviewClick(double globalX, double globalY) {
    if (!is_overview_active())
        return false;
    const auto now = std::chrono::steady_clock::now();
    if (overviewVisibilityWeight(now) <= 0.05)
        return false;
    if (minimapStateSlot().hasInstance() && minimapStateSlot().get().attention.toVisibility <= 0.0)
        return false;
    const auto monitor = monitor_at_global_point(globalX, globalY);
    if (!visible(monitor, now))
        return false;

    const auto map = mapForMonitor(monitor, now);
    const double x = globalX - monitor->m_position.x;
    const double y = globalY - monitor->m_position.y;
    if (!pointInBox(map.panel, x, y))
        return false;

    click(globalX, globalY, &map);
    return true;
}

void click(double globalX, double globalY, const Map* precomputedMap) {
    const auto now = std::chrono::steady_clock::now();
    const auto monitor = monitor_at_global_point(globalX, globalY);
    if (!is_overview_active() || !visible(monitor, now))
        return;

    const Map computedMap = precomputedMap ? Map{} : mapForMonitor(monitor, now);
    const Map& map = precomputedMap ? *precomputedMap : computedMap;

    const auto cell = hit(map, globalX - monitor->m_position.x, globalY - monitor->m_position.y);
    if (!cell) {
        notifyOverviewKartaActivity();
        return;
    }
    if (!cell->create) {
        session().previewKarta(cell->karta.id);
        return;
    }

    const auto anchor = std::find_if(map.cells.begin(), map.cells.end(), [](const auto& c) { return c.selected; });
    if (anchor == map.cells.end())
        return;
    const auto direction = cell->karta.x < anchor->karta.x ? Direction::Left :
                           cell->karta.x > anchor->karta.x ? Direction::Right :
                           cell->karta.y < anchor->karta.y ? Direction::Up : Direction::Down;
    session().moveKartaSelection(direction);
}

} // namespace Overview::Minimap
