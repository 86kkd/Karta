/** @file runtime.h
 * @brief Session-owned HUD lifetime and read-only repository/model adaptation.
 */
#pragma once
#include <vector>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include "logic.h"
#include "overview/render/animation.h"
namespace Overview::Minimap {
struct ThumbnailWindow {
    PHLWINDOW      window;
    KartaCore::Box box;
};
struct RenderCell {
    Cell                         cell;
    std::vector<ThumbnailWindow> windows;
};
struct RenderMap {
    Map                           map;
    std::vector<RenderCell>       cells;
    std::optional<KartaCore::Box> selectionOutlineBox;
};
void notifySwitch(int fromKarta, int toKarta, std::optional<std::pair<int, int>> fromTile = std::nullopt);
void reset();
int displayMonitorId();
bool visible(const PHLMONITOR& monitor, steady_tp now);
bool animating(const PHLMONITOR& monitor, steady_tp now);
double alpha(steady_tp now);
Map mapForMonitor(const PHLMONITOR& monitor);
RenderMap renderMapForMonitor(const PHLMONITOR& monitor, steady_tp now = std::chrono::steady_clock::now());
void click(double globalX, double globalY, const Map* precomputedMap = nullptr);
} // namespace Overview::Minimap
