/** @file logic.h
 * @brief Read-only karta map geometry; independent of compositor state.
 */
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "core/types.h"
#include "overview/ids.h"

namespace Overview::Minimap {
// Portrait minimap card outer aspect ratio (W / H = 1/phi) from tools/minimap-tuner/final-ratios.json.
inline constexpr double kPortraitCardAspectRatio = 0.618;

enum class MapMode {
    DesktopCenter,
    OverviewCompact,
    OverviewFocused,
};
struct Karta {
    int         id = Overview::INVALID_KARTA_ID;
    int         x = 0;
    int         y = 0;
    bool        temporary = false;
    bool        synthetic = false;
    std::string summary{};
    int         windowCount = 0;
    uint64_t    lastActiveOrder = 0;
};
struct Cell {
    Karta          karta;
    int            number = 0; // Creation order, matching numbered karta navigation.
    KartaCore::Box box;
    KartaCore::Box previewBox;
    bool           current = false;
    bool           selected = false;
    bool           create = false;
};
struct Map {
    MapMode           mode = MapMode::OverviewCompact;
    KartaCore::Box    panel;
    double            cellGap = 0.0;
    double            focusWeight = 0.0;
    double            uiScale = 1.0;
    int               totalKartas = 0;
    std::vector<Cell> cells;
    bool              left = false, right = false, up = false, down = false;
};
double computeUiScale(const KartaCore::Box& workarea);
bool isPortraitWorkarea(const KartaCore::Box& workarea);
size_t summaryNameLimit(const KartaCore::Box& workarea, bool inOverview, double focusWeight);
std::string shortAppName(const std::string& appId);
std::string summarizeApps(const std::vector<std::string>& appIds, size_t maxNames = 2);
Map layout(std::vector<Karta> kartas, int current, int selected, const KartaCore::Box& workarea,
           MapMode mode = MapMode::OverviewCompact);
Map layoutOverview(std::vector<Karta> kartas, int current, int selected, const KartaCore::Box& workarea,
                   double focusWeight);
KartaCore::Box resolveSelectionStartBox(const Map& map,
                                        int fromKartaId,
                                        std::optional<std::pair<int, int>> fromTile,
                                        const Cell& targetCell);
bool pointInBox(const KartaCore::Box& box, double x, double y);
KartaCore::Box unionPanelBox(const KartaCore::Box& a, const KartaCore::Box& b);
std::optional<Cell> hit(const Map& map, double x, double y);
// Overview is persistent; the desktop HUD holds for 1.3s then fades for 0.2s,
// or fades out in 160ms when dismissed early by move_focus.
double opacity(bool overview, double elapsedMs);
double desktopHudOpacity(double elapsedMs, double dismissElapsedMs = -1.0, double dismissFromOpacity = 1.0);
double overviewBackdropDimAlpha(double focusWeight);
double overviewMonitorProminence(bool focusedMonitor, double focusWeight);
struct WorkspaceBinding {
    int         monitorId = Overview::INVALID_MONITOR_ID;
    WORKSPACEID workspaceId = Overview::INVALID_WORKSPACE_ID;
    bool        special = false;
};
bool workspaceBindingBelongsToMonitor(const WorkspaceBinding& binding, int monitorId);
std::vector<WORKSPACEID> boundWorkspacesForMonitor(const std::vector<WorkspaceBinding>& bindings, int monitorId);
inline bool workspaceRuntimeMatchesMonitor(int runtimeMonitorId, int targetMonitorId) {
    if (targetMonitorId < 0)
        return false;
    return runtimeMonitorId < 0 || runtimeMonitorId == targetMonitorId;
}
inline int resolveDisplayMonitorId(bool overviewActive, int selectedMonitorId, int originMonitorId, int hudMonitorId) {
    if (!overviewActive)
        return hudMonitorId;
    return selectedMonitorId >= 0 ? selectedMonitorId : originMonitorId;
}
inline bool shouldDisplayOnMonitor(bool overviewActive, int monitorId, bool desktopHudActive) {
    if (monitorId < 0)
        return false;
    return overviewActive || desktopHudActive;
}
} // namespace Overview::Minimap
