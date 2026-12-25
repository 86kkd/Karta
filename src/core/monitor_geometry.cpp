/**
 * @file monitor_geometry.cpp
 * @brief Logical monitor workarea helper shared by layout code.
 */
#include "monitor_geometry.h"

#include <algorithm>

namespace KartaCore {

Box logical_workarea_box(const Box& logicalMonitor,
                         const ReservedEdges& reserved,
                         double outerGap) {
    return {
        logicalMonitor.x + reserved.left + outerGap,
        logicalMonitor.y + reserved.top + outerGap,
        std::max(0.0, logicalMonitor.w - reserved.left - reserved.right - 2.0 * outerGap),
        std::max(0.0, logicalMonitor.h - reserved.top - reserved.bottom - 2.0 * outerGap),
    };
}

} // namespace KartaCore
