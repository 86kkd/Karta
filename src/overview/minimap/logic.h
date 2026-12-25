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
enum class MapMode {
    DesktopCenter,
    OverviewCompact,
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
    std::vector<Cell> cells;
    bool              left = false, right = false, up = false, down = false;
};
std::string shortAppName(const std::string& appId);
std::string summarizeApps(const std::vector<std::string>& appIds, size_t maxNames = 2);
Map layout(std::vector<Karta> kartas, int current, int selected, const KartaCore::Box& workarea,
           MapMode mode = MapMode::OverviewCompact);
KartaCore::Box resolveSelectionStartBox(const Map& map,
                                        int fromKartaId,
                                        std::optional<std::pair<int, int>> fromTile,
                                        const Cell& targetCell);
std::optional<Cell> hit(const Map& map, double x, double y);
// Overview is persistent; the desktop HUD holds for 1.3s then fades for 0.2s.
double opacity(bool overview, double elapsedMs);
inline int resolveDisplayMonitorId(bool overviewActive, int selectedMonitorId, int originMonitorId, int hudMonitorId) {
    if (!overviewActive)
        return hudMonitorId;
    return selectedMonitorId >= 0 ? selectedMonitorId : originMonitorId;
}
} // namespace Overview::Minimap
