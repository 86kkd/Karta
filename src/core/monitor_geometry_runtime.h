/**
 * @file monitor_geometry_runtime.h
 * @brief Hyprland monitor wrappers over the pure monitor geometry helpers.
 */
#pragma once

#include <hyprland/src/output/Monitor.hpp>

#include "monitor_geometry.h"

namespace KartaCore {

/**
 * @brief Cached monitor bounds used by karta, lane, and overview relayout code.
 *
 * `full` keeps the logical monitor rectangle, while `max` keeps the workarea
 * after Hyprland reserved areas and outer gaps are applied.
 */
struct KartaBounds {
    Box full;
    Box max;
    int gap = 0;
};

ReservedEdges             raw_reserved_edges(const PHLMONITOR& monitor);
Hyprutils::Math::Vector2D logical_monitor_size(const PHLMONITOR& monitor);
Box                       logical_monitor_box(const PHLMONITOR& monitor);
Box                       logical_workarea_box(const PHLMONITOR& monitor, double outerGap);
KartaBounds               compute_karta_bounds(const PHLMONITOR& monitor);
Mode                      default_mode_for_monitor(const PHLMONITOR& monitor);

} // namespace KartaCore
