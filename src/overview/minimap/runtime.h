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
    Map                     map;
    std::vector<RenderCell> cells;
};
void notifySwitch(int fromKarta, int toKarta);
void reset();
bool visible(PHLMONITOR monitor, steady_tp now);
double alpha(steady_tp now);
Map mapForMonitor(PHLMONITOR monitor);
RenderMap renderMapForMonitor(PHLMONITOR monitor);
void click(double globalX, double globalY);
} // namespace Overview::Minimap
