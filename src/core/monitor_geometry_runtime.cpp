/**
 * @file monitor_geometry_runtime.cpp
 * @brief Hyprland monitor wrappers over the pure monitor geometry helpers.
 */
#include "monitor_geometry_runtime.h"

#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/config/shared/complex/ComplexDataTypes.hpp>

#include "layout_profile.h"

namespace KartaCore {

ReservedEdges raw_reserved_edges(const PHLMONITOR& monitor) {
    if (!monitor)
        return {};

    const auto reserved = monitor->m_reservedArea;
    return {
        .top = reserved.top(),
        .right = reserved.right(),
        .bottom = reserved.bottom(),
        .left = reserved.left(),
    };
}

Hyprutils::Math::Vector2D logical_monitor_size(const PHLMONITOR& monitor) {
    if (!monitor)
        return {};

    return monitor->logicalBox().size();
}

Box logical_monitor_box(const PHLMONITOR& monitor) {
    if (!monitor)
        return {};

    const auto box = monitor->logicalBox();
    return {box.pos(), box.size()};
}

Box logical_workarea_box(const PHLMONITOR& monitor, double outerGap) {
    if (!monitor)
        return {};

    // Hyprland's logical box already accounts for transform and scale.
    // Reserved edges and configured gaps are also in logical coordinates.
    return logical_workarea_box(logical_monitor_box(monitor),
                                raw_reserved_edges(monitor),
                                outerGap);
}

KartaBounds compute_karta_bounds(const PHLMONITOR& monitor) {
    static auto PGAPSINDATA = CConfigValue<Config::IComplexConfigValue>("general:gaps_in");
    static auto PGAPSOUTDATA = CConfigValue<Config::IComplexConfigValue>("general:gaps_out");
    auto* const PGAPSIN = dynamic_cast<Config::CCssGapData*>(PGAPSINDATA.ptr());
    auto* const PGAPSOUT = dynamic_cast<Config::CCssGapData*>(PGAPSOUTDATA.ptr());

    // Karta uses one shared interpretation of monitor space. `full` is the
    // logical monitor rectangle and `max` is the workarea after reserved areas
    // and outer gaps are applied. Every lane relayout path should go through
    // this helper so lane and stack code agree on the same coordinate space.
    const auto gapsIn = PGAPSIN ? PGAPSIN->m_top : 0;
    const auto gapsOut = PGAPSOUT ? PGAPSOUT->m_top : 0;

    return {
        .full = logical_monitor_box(monitor),
        .max = logical_workarea_box(monitor, gapsOut),
        .gap = static_cast<int>(gapsIn),
    };
}

Mode default_mode_for_monitor(const PHLMONITOR& monitor) {
    const auto size = logical_monitor_size(monitor);
    return default_mode_for_extent(size.x, size.y);
}

} // namespace KartaCore
