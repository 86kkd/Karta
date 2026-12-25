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
    bool                hasState = false;
    int                 monitorId = INVALID_MONITOR_ID;
    int                 kartaId = INVALID_KARTA_ID;
    std::pair<int, int> tile{0, 0};
    KartaCore::Box      panel;
    BoxTransition       transition{};
};

struct MinimapState {
    std::optional<steady_tp>           switchedAt;
    int                                hudMonitor = INVALID_MONITOR_ID;
    int                                desktopFromKarta = INVALID_KARTA_ID;
    std::optional<std::pair<int, int>> desktopFromTile;
    SP<CEventLoopTimer>                hudTimer;
    OverviewSelectionAnim              overviewSelection;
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

std::unordered_map<int, KartaWindowSet> collect_all_karta_windows(
    const std::vector<KartaLayoutState::KartaWorkspaceRecord>& records,
    size_t maxSummaryNames) {
    std::unordered_map<int, KartaWindowSet> resultByKarta;
    std::unordered_map<WORKSPACEID, std::vector<int>> workspaceToKartas;
    std::unordered_set<const void*> activeWindows;
    std::unordered_map<const void*, KartaCore::Box> logicalBoxes;
    std::unordered_set<WORKSPACEID> snapshottedWorkspaces;

    for (const auto& record : records) {
        resultByKarta.emplace(record.kartaId, KartaWindowSet{});
        for (const auto& member : record.members) {
            if (member.special || member.workspaceId == WORKSPACE_INVALID)
                continue;
            workspaceToKartas[member.workspaceId].push_back(record.kartaId);
            if (!snapshottedWorkspaces.insert(member.workspaceId).second)
                continue;

            if (const auto workspace = KartaCore::HyprlandRuntime::workspaceById(member.workspaceId)) {
                if (const auto lastFocused = workspace->getLastFocusedWindow())
                    activeWindows.insert(lastFocused.get());
            }
            if (const auto* layout = KartaLayoutInternal::get_karta_for_workspace(member.workspaceId)) {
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
Map build_map_layout_readonly(const PHLMONITOR& monitor,
                              const std::vector<KartaLayoutState::KartaWorkspaceRecord>& records,
                              int activeKartaId,
                              bool inOverview,
                              const std::unordered_map<int, KartaWindowSet>* windowsByKarta) {
    if (!monitor)
        return {};

    const auto mode = inOverview ? MapMode::OverviewCompact : MapMode::DesktopCenter;
    std::vector<Karta> kartas;
    kartas.reserve(records.size() + 4);
    for (const auto& record : records) {
        std::string summary;
        int windowCount = 0;
        if (windowsByKarta) {
            if (const auto it = windowsByKarta->find(record.kartaId); it != windowsByKarta->end()) {
                summary = it->second.summary;
                windowCount = static_cast<int>(it->second.windows.size());
            }
        }
        kartas.push_back({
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

    int selected = activeKartaId;
    if (inOverview) {
        const auto& overview = session();
        selected = overview.model().selectionKartaId().value_or(selected);
        for (const auto& node : overview.model().kartaGraph()) {
            const auto previewOrder = overview.previewActiveOrder(node.kartaId);
            const auto existing = std::find_if(kartas.begin(), kartas.end(), [&](const auto& c) { return c.id == node.kartaId; });
            if (existing == kartas.end()) {
                kartas.push_back({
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

    auto area = KartaCore::logical_workarea_box(monitor, 0);
    area.x -= monitor->m_position.x;
    area.y -= monitor->m_position.y;
    return layout(std::move(kartas), activeKartaId, selected, area, mode);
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

    auto& overviewSelection = minimapStateSlot().get().overviewSelection;
    const std::pair<int, int> currentTile{selectedCell->karta.x, selectedCell->karta.y};
    if (!overviewSelection.hasState || overviewSelection.monitorId != static_cast<int>(monitor->m_id)) {
        overviewSelection = {
            .hasState = true,
            .monitorId = static_cast<int>(monitor->m_id),
            .kartaId = selectedCell->karta.id,
            .tile = currentTile,
            .panel = map.panel,
            .transition = {selectedCell->box, selectedCell->box, now - kMapSelectionDuration},
        };
    } else if (overviewSelection.kartaId != selectedCell->karta.id || overviewSelection.tile != currentTile) {
        const auto previousCell = std::find_if(map.cells.begin(), map.cells.end(),
                                               [&](const auto& cell) {
                                                   return !cell.create && cell.karta.id == overviewSelection.kartaId;
                                               });
        const bool previousStationary = previousCell != map.cells.end() &&
                                        Overview::boxesMatch(overviewSelection.panel, map.panel) &&
                                        Overview::boxesMatch(previousCell->box, overviewSelection.transition.to);
        const auto startBox = previousStationary
            ? evaluateBoxTransition(overviewSelection.transition, now, kMapSelectionDuration)
            : resolveSelectionStartBox(map, overviewSelection.kartaId, overviewSelection.tile, *selectedCell);
        overviewSelection = {
            .hasState = true,
            .monitorId = static_cast<int>(monitor->m_id),
            .kartaId = selectedCell->karta.id,
            .tile = currentTile,
            .panel = map.panel,
            .transition = {startBox, selectedCell->box, now},
        };
    } else if (!Overview::boxesMatch(overviewSelection.transition.to, selectedCell->box)) {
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

void notifySwitch(int fromKarta, int toKarta, std::optional<std::pair<int, int>> fromTile) {
    if (fromKarta == toKarta || fromKarta < 0 || toKarta < 0)
        return;
    const auto monitor = KartaCore::monitorForKeyboardAction();
    if (!monitor)
        return;

    auto& state = minimapStateSlot().get();
    if (const auto old = KartaCore::HyprlandRuntime::monitorById(state.hudMonitor))
        damage_monitor_safe(old);
    state.hudMonitor = static_cast<int>(monitor->m_id);
    state.desktopFromKarta = fromKarta;
    state.desktopFromTile = std::move(fromTile);
    state.switchedAt = std::chrono::steady_clock::now();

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
            const auto elapsed = std::chrono::steady_clock::now() - *current.switchedAt;
            const auto slideEnd = kMapSelectionDuration + std::chrono::milliseconds(16);
            const auto fadeStart = std::chrono::milliseconds(1300);
            const auto expireAt = std::chrono::milliseconds(1500);
            const int monitorId = current.hudMonitor;
            if (elapsed >= expireAt) {
                current.switchedAt.reset();
                current.desktopFromKarta = INVALID_KARTA_ID;
                current.desktopFromTile.reset();
                timer->updateTimeout(std::nullopt);
                if (!is_overview_active() && renderStateSlot().hasInstance())
                    renderState().clearTextCache();
                spdlog::debug("karta_minimap: expired monitor={}", monitorId);
            } else if (elapsed < slideEnd || elapsed >= fadeStart) {
                timer->updateTimeout(std::chrono::milliseconds(16));
            } else {
                const auto sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(fadeStart - elapsed);
                timer->updateTimeout(std::max(std::chrono::milliseconds(16), sleepMs));
            }
            if (const auto output = KartaCore::HyprlandRuntime::monitorById(monitorId)) {
                damage_monitor_safe(output);
                output->scheduleFrame();
            }
        }, nullptr);
        g_pEventLoopManager->addTimer(state.hudTimer);
    }
    if (state.hudTimer)
        state.hudTimer->updateTimeout(std::chrono::milliseconds(16));
    damage_monitor_safe(monitor);
    monitor->scheduleFrame();
    spdlog::debug("karta_minimap: switch from={} to={} monitor={}", fromKarta, toKarta, state.hudMonitor);
}

void reset() {
    if (minimapStateSlot().hasInstance()) {
        auto& state = minimapStateSlot().get();
        if (const auto monitor = KartaCore::HyprlandRuntime::monitorById(state.hudMonitor))
            damage_monitor_safe(monitor);
        if (state.hudTimer) {
            if (g_pEventLoopManager)
                g_pEventLoopManager->removeTimer(state.hudTimer);
            state.hudTimer.reset();
        }
        minimapStateSlot().reset();
    }
    if (!is_overview_active() && renderStateSlot().hasInstance())
        renderState().clearTextCache();
}

double alpha(steady_tp now) {
    const auto switchedAt = minimapStateSlot().hasInstance() ? minimapStateSlot().get().switchedAt : std::nullopt;
    return opacity(is_overview_active(), switchedAt ? std::chrono::duration<double, std::milli>(now - *switchedAt).count() : -1);
}

bool visible(const PHLMONITOR& monitor, steady_tp now) {
    static auto layoutName = CConfigValue<std::string>("general:layout");
    return *layoutName == "karta"
        && (!g_pSessionLockManager || !g_pSessionLockManager->isSessionLocked())
        && karta::plugin_config::kartaMap()
        && monitor && monitor->m_id == displayMonitorId() && alpha(now) > 0;
}

bool animating(const PHLMONITOR& monitor, steady_tp now) {
    if (!visible(monitor, now) || !minimapStateSlot().hasInstance())
        return false;
    const auto& state = minimapStateSlot().get();
    if (is_overview_active())
        return state.overviewSelection.hasState && boxTransitionActive(state.overviewSelection.transition, now, kMapSelectionDuration);
    if (!state.switchedAt)
        return false;
    const auto elapsed = now - *state.switchedAt;
    return elapsed < kMapSelectionDuration ||
           (elapsed >= std::chrono::milliseconds(1300) && elapsed < std::chrono::milliseconds(1500));
}

RenderMap renderMapForMonitor(const PHLMONITOR& monitor, steady_tp now) {
    RenderMap renderMap;
    if (!monitor)
        return renderMap;

    const bool inOverview = is_overview_active();
    const size_t maxSummaryNames = inOverview ? 1 : 2;
    auto& repository = KartaLayoutState::kartaRepository();
    const auto records = repository.kartas();
    const auto windowsByKarta = collect_all_karta_windows(records, maxSummaryNames);

    renderMap.map = build_map_layout_readonly(monitor, records, repository.activeKartaId(), inOverview, &windowsByKarta);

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

Map mapForMonitor(const PHLMONITOR& monitor) {
    if (!monitor)
        return {};
    const bool inOverview = is_overview_active();
    auto& repository = KartaLayoutState::kartaRepository();
    return build_map_layout_readonly(monitor, repository.kartas(), repository.activeKartaId(), inOverview, nullptr);
}

void click(double globalX, double globalY, const Map* precomputedMap) {
    const auto monitor = KartaCore::HyprlandRuntime::monitorById(displayMonitorId());
    if (!is_overview_active() || !visible(monitor, std::chrono::steady_clock::now()))
        return;

    const Map computedMap = precomputedMap ? Map{} : mapForMonitor(monitor);
    const Map& map = precomputedMap ? *precomputedMap : computedMap;

    const auto cell = hit(map, globalX - monitor->m_position.x, globalY - monitor->m_position.y);
    if (!cell)
        return;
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
