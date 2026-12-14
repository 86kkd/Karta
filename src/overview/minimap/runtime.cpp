/** @file runtime.cpp
 * @brief Adapt the karta repository and overview preview to one shared map.
 */
#include "runtime.h"
#include "core/core.h"
#include "core/hyprland_runtime.h"
#include "core/layout_math.h"
#include "core/monitor_geometry_runtime.h"
#include "layout/karta/internal.h"
#include "layout/karta/karta_workspace_repository.h"
#include "overview/render/state.h"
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
std::optional<steady_tp> switchedAt;
int hudMonitor = -1;
int desktopFromKarta = -1;
std::optional<std::pair<int, int>> desktopFromTile;
SP<CEventLoopTimer> hudTimer;

struct OverviewSelectionAnim {
    bool                 hasState = false;
    int                  monitorId = -1;
    int                  kartaId = -1;
    std::pair<int, int>  tile{0, 0};
    KartaCore::Box       panel{};
    BoxTransition        transition{};
};
OverviewSelectionAnim overviewSelection;

bool boxes_close(const KartaCore::Box& lhs, const KartaCore::Box& rhs) {
    return std::abs(lhs.x - rhs.x) <= 0.5 && std::abs(lhs.y - rhs.y) <= 0.5 &&
           std::abs(lhs.w - rhs.w) <= 0.5 && std::abs(lhs.h - rhs.h) <= 0.5;
}
}
int displayMonitorId() {
    const auto active = session().active();
    const auto* selection = active ? session().model().selection() : nullptr;
    const int selectedMonitorId = selection ? selection->monitorId : INVALID_MONITOR_ID;
    const int originMonitorId = active ? session().model().origin().monitorId : INVALID_MONITOR_ID;
    return resolveDisplayMonitorId(active, selectedMonitorId, originMonitorId, hudMonitor);
}
void notifySwitch(int fromKarta, int toKarta, std::optional<std::pair<int, int>> fromTile) {
    if (fromKarta == toKarta || fromKarta < 0 || toKarta < 0)
        return;
    const auto monitor = KartaCore::monitorForKeyboardAction();
    if (!monitor)
        return;
    if (const auto old = KartaCore::HyprlandRuntime::monitorById(hudMonitor))
        g_pHyprRenderer->damageMonitor(old);
    hudMonitor = monitor->m_id;
    desktopFromKarta = fromKarta;
    desktopFromTile = fromTile;
    switchedAt = std::chrono::steady_clock::now();
    // A quiet Wayland output may stop producing frames. A render.pre callback
    // cannot wake that output to animate or expire its own HUD; own the
    // deadline in the compositor event loop and tick during the slide and fade.
    if (!hudTimer) {
        hudTimer = makeShared<CEventLoopTimer>(std::nullopt, [](SP<CEventLoopTimer> timer, void*) {
            if (!switchedAt) {
                timer->updateTimeout(std::nullopt);
                return;
            }
            const auto elapsed = std::chrono::steady_clock::now() - *switchedAt;
            const auto slideEnd = kMapSelectionDuration + std::chrono::milliseconds(16);
            const auto fadeStart = std::chrono::milliseconds(1300);
            const auto expireAt = std::chrono::milliseconds(1500);
            if (elapsed >= expireAt) {
                switchedAt.reset();
                desktopFromKarta = -1;
                desktopFromTile.reset();
                timer->updateTimeout(std::nullopt);
                if (!session().active() && renderStateSlot().hasInstance())
                    renderState().clearTextCache();
                spdlog::debug("karta_minimap: expired monitor={}", hudMonitor);
            } else if (elapsed < slideEnd || elapsed >= fadeStart) {
                timer->updateTimeout(std::chrono::milliseconds(16));
            } else {
                const auto sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(fadeStart - elapsed);
                timer->updateTimeout(std::max(std::chrono::milliseconds(16), sleepMs));
            }
            if (const auto output = KartaCore::HyprlandRuntime::monitorById(hudMonitor)) {
                g_pHyprRenderer->damageMonitor(output);
                output->scheduleFrame();
            }
        }, nullptr);
        g_pEventLoopManager->addTimer(hudTimer);
    }
    hudTimer->updateTimeout(std::chrono::milliseconds(16));
    g_pHyprRenderer->damageMonitor(monitor);
    monitor->scheduleFrame();
    spdlog::debug("karta_minimap: switch from={} to={} monitor={}", fromKarta, toKarta, hudMonitor);
}
void reset() {
    if (const auto monitor = KartaCore::HyprlandRuntime::monitorById(hudMonitor))
        g_pHyprRenderer->damageMonitor(monitor);
    switchedAt.reset();
    hudMonitor = -1;
    desktopFromKarta = -1;
    desktopFromTile.reset();
    overviewSelection = {};
    if (hudTimer) {
        g_pEventLoopManager->removeTimer(hudTimer);
        hudTimer.reset();
    }
    if (!session().active() && renderStateSlot().hasInstance())
        renderState().clearTextCache();
}
double alpha(steady_tp now) {
    return opacity(session().active(), switchedAt ? std::chrono::duration<double, std::milli>(now - *switchedAt).count() : -1);
}
bool visible(PHLMONITOR monitor, steady_tp now) {
    static auto layoutName = CConfigValue<std::string>("general:layout");
    return *layoutName == "karta"
        && (!g_pSessionLockManager || !g_pSessionLockManager->isSessionLocked())
        && karta::plugin_config::kartaMap()
        && monitor && monitor->m_id == displayMonitorId() && alpha(now) > 0;
}
bool animating(PHLMONITOR monitor, steady_tp now) {
    if (!visible(monitor, now))
        return false;
    if (session().active())
        return overviewSelection.hasState && boxTransitionActive(overviewSelection.transition, now, kMapSelectionDuration);
    if (!switchedAt)
        return false;
    const auto elapsed = now - *switchedAt;
    return elapsed < kMapSelectionDuration ||
           (elapsed >= std::chrono::milliseconds(1300) && elapsed < std::chrono::milliseconds(1500));
}
namespace {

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

KartaWindowSet collect_karta_windows(const KartaLayoutState::KartaWorkspaceRecord& record, size_t maxSummaryNames) {
    KartaWindowSet result;
    std::unordered_set<WORKSPACEID> memberWorkspaces;
    std::unordered_set<const void*> activeWindows;
    std::unordered_map<const void*, KartaCore::Box> logicalBoxes;

    for (const auto& member : record.members) {
        if (member.special || member.workspaceId == WORKSPACE_INVALID)
            continue;
        memberWorkspaces.insert(member.workspaceId);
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

    if (memberWorkspaces.empty())
        return result;

    std::vector<std::string> activeAppIds;
    std::vector<std::string> otherAppIds;
    for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
        if (!window || !window->mapped() || window->isHidden())
            continue;
        const auto workspaceId = KartaCore::HyprlandRuntime::windowWorkspaceId(window);
        if (!memberWorkspaces.contains(workspaceId))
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
        result.windows.push_back({
            .window = window,
            .box = box,
            .floating = window->isFloating(),
            .active = isActive,
        });

        auto label = window->metadata().appID();
        if (label.empty())
            label = window->metadata().title();
        if (isActive)
            activeAppIds.push_back(std::move(label));
        else
            otherAppIds.push_back(std::move(label));
    }

    std::stable_sort(result.windows.begin(), result.windows.end(), [](const CollectedWindow& lhs, const CollectedWindow& rhs) {
        if (lhs.floating != rhs.floating)
            return !lhs.floating && rhs.floating;
        return !lhs.active && rhs.active;
    });

    activeAppIds.insert(activeAppIds.end(), otherAppIds.begin(), otherAppIds.end());
    result.summary = summarizeApps(activeAppIds, maxSummaryNames);
    return result;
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

} // namespace

RenderMap renderMapForMonitor(PHLMONITOR monitor, steady_tp now) {
    RenderMap renderMap;
    if (!monitor)
        return renderMap;

    const bool inOverview = session().active();
    const auto mode = inOverview ? MapMode::OverviewCompact : MapMode::DesktopCenter;
    const size_t maxSummaryNames = inOverview ? 1 : 2;

    std::vector<Karta> kartas;
    std::unordered_map<int, KartaWindowSet> windowsByKarta;
    auto& repository = KartaLayoutState::kartaRepository();
    for (const auto& record : repository.kartas()) {
        auto collected = collect_karta_windows(record, maxSummaryNames);
        kartas.push_back({
            .id = record.kartaId,
            .x = record.tileX,
            .y = record.tileY,
            .temporary = record.ephemeral,
            .synthetic = false,
            .summary = collected.summary,
            .windowCount = static_cast<int>(collected.windows.size()),
            .lastActiveOrder = record.lastActiveOrder,
        });
        windowsByKarta.emplace(record.kartaId, std::move(collected));
    }

    int selected = repository.activeKartaId();
    if (inOverview) {
        selected = session().model().selectionKartaId().value_or(selected);
        for (const auto& node : session().model().kartaGraph()) {
            const auto previewOrder = session().previewActiveOrder(node.kartaId);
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
    renderMap.map = layout(std::move(kartas), repository.activeKartaId(), selected, area, mode);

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

    if (selectedCell) {
        if (!inOverview) {
            if (switchedAt) {
                const auto startBox = resolveSelectionStartBox(renderMap.map, desktopFromKarta, desktopFromTile, *selectedCell);
                renderMap.selectionOutlineBox = evaluateBoxTransition({startBox, selectedCell->box, *switchedAt}, now, kMapSelectionDuration);
            } else {
                renderMap.selectionOutlineBox = selectedCell->box;
            }
        } else {
            const std::pair<int, int> currentTile{selectedCell->karta.x, selectedCell->karta.y};
            if (!overviewSelection.hasState || overviewSelection.monitorId != static_cast<int>(monitor->m_id)) {
                overviewSelection = {
                    .hasState = true,
                    .monitorId = static_cast<int>(monitor->m_id),
                    .kartaId = selectedCell->karta.id,
                    .tile = currentTile,
                    .panel = renderMap.map.panel,
                    .transition = {selectedCell->box, selectedCell->box, now - kMapSelectionDuration},
                };
            } else if (overviewSelection.kartaId != selectedCell->karta.id || overviewSelection.tile != currentTile) {
                const auto previousCell = std::find_if(renderMap.map.cells.begin(), renderMap.map.cells.end(),
                                                       [&](const auto& cell) {
                                                           return !cell.create && cell.karta.id == overviewSelection.kartaId;
                                                       });
                const bool previousStationary = previousCell != renderMap.map.cells.end() &&
                                                boxes_close(overviewSelection.panel, renderMap.map.panel) &&
                                                boxes_close(previousCell->box, overviewSelection.transition.to);
                const auto startBox = previousStationary
                    ? evaluateBoxTransition(overviewSelection.transition, now, kMapSelectionDuration)
                    : resolveSelectionStartBox(renderMap.map, overviewSelection.kartaId, overviewSelection.tile, *selectedCell);
                overviewSelection = {
                    .hasState = true,
                    .monitorId = static_cast<int>(monitor->m_id),
                    .kartaId = selectedCell->karta.id,
                    .tile = currentTile,
                    .panel = renderMap.map.panel,
                    .transition = {startBox, selectedCell->box, now},
                };
            } else if (!boxes_close(overviewSelection.transition.to, selectedCell->box)) {
                overviewSelection.panel = renderMap.map.panel;
                overviewSelection.transition.to = selectedCell->box;
            }
            renderMap.selectionOutlineBox = evaluateBoxTransition(overviewSelection.transition, now, kMapSelectionDuration);
        }
    }

    return renderMap;
}

Map mapForMonitor(PHLMONITOR monitor) {
    return renderMapForMonitor(monitor, std::chrono::steady_clock::now()).map;
}
void click(double globalX, double globalY) {
    const auto monitor = KartaCore::HyprlandRuntime::monitorById(displayMonitorId());
    if (!session().active() || !visible(monitor, std::chrono::steady_clock::now()))
        return;
    const auto cell = hit(mapForMonitor(monitor), globalX - monitor->m_position.x, globalY - monitor->m_position.y);
    if (!cell)
        return;
    if (!cell->create) {
        session().previewKarta(cell->karta.id);
        return;
    }
    const auto map = mapForMonitor(monitor);
    const auto anchor = std::find_if(map.cells.begin(), map.cells.end(), [](const auto& c) { return c.selected; });
    if (anchor == map.cells.end())
        return;
    const auto direction = cell->karta.x < anchor->karta.x ? Direction::Left :
                           cell->karta.x > anchor->karta.x ? Direction::Right :
                           cell->karta.y < anchor->karta.y ? Direction::Up : Direction::Down;
    session().moveKartaSelection(direction);
}
} // namespace Overview::Minimap
