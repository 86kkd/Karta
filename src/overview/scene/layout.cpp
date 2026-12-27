/**
 * @file overview/scene/layout.cpp
 * @brief Pure projection helpers for overview scene construction.
 */
#include "overview/scene/layout.h"

#include <algorithm>
#include <vector>

#include "core/layout_math.h"
#include "overview/scene/geometry_utils.h"

namespace Overview {
namespace {

using KartaCore::OverviewProjection;

OverviewProjection computeProjection(std::span<const KartaCore::Box> items, const KartaCore::Box& visibleBox) {
    std::vector<KartaCore::OverviewRect> rects;
    rects.reserve(items.size());

    for (const auto& item : items) {
        rects.push_back({
            .x0 = item.x,
            .x1 = item.x + item.w,
            .y0 = item.y,
            .y1 = item.y + item.h,
        });
    }

    return KartaCore::compute_overview_projection(rects, visibleBox);
}

KartaCore::Box applyProjection(const KartaCore::Box& source,
                                  const KartaCore::Box& visibleBox,
                                  const OverviewProjection& projection) {
    if (projection.width <= 0.0 || projection.height <= 0.0)
        return visibleBox;

    return {
        visibleBox.x + projection.offset.x + (source.x - projection.min.x) * projection.scale,
        visibleBox.y + projection.offset.y + (source.y - projection.min.y) * projection.scale,
        std::max(24.0, source.w * projection.scale),
        std::max(24.0, source.h * projection.scale),
    };
}

} // namespace

KartaCore::Box localizeGlobalBox(const KartaCore::Box& box, double originX, double originY) {
    return translateBox(box, -originX, -originY);
}

std::vector<KartaCore::Box> projectBoxesToContent(std::span<const KartaCore::Box> sourceBoxes,
                                                     const KartaCore::Box& contentBox) {
    const auto projection = computeProjection(sourceBoxes, contentBox);

    std::vector<KartaCore::Box> projected;
    projected.reserve(sourceBoxes.size());
    for (const auto& sourceBox : sourceBoxes)
        projected.push_back(applyProjection(sourceBox, contentBox, projection));

    return projected;
}

std::vector<KartaCore::Box> projectGlobalBoxesToContent(std::span<const KartaCore::Box> sourceBoxes,
                                                           const KartaCore::Box& contentBox,
                                                           double originX,
                                                           double originY) {
    // Projection is translation-invariant with respect to the shared monitor
    // origin: shifting source boxes and contentBox by (-origin) and shifting
    // the output back by (+origin) cancels algebraically.
    (void)originX;
    (void)originY;
    return projectBoxesToContent(sourceBoxes, contentBox);
}

} // namespace Overview
