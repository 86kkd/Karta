/**
 * @file monitor_geometry.h
 * @brief Helpers for monitor workarea bounds in logical space.
 */
#pragma once

#include "types.h"

namespace KartaCore {

struct ReservedEdges {
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    double left = 0.0;
};

// Return the usable monitor workarea in compositor logical space after
// applying reserved edges and outer gaps.
Box logical_workarea_box(const Box& logicalMonitor,
                         const ReservedEdges& reserved,
                         double outerGap);

} // namespace KartaCore
