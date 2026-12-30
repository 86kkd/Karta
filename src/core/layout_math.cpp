#include "layout_math.h"

#include <algorithm>
#include <cmath>

#include "layout_profile.h"

namespace KartaCore {

double choose_anchor_x(bool has_next, bool has_prev, double active_width, double next_width,
                       double prev_width, double fallback_x, const Box &visible_box) {
    if (has_next) {
        if (active_width + next_width <= visible_box.w)
            return visible_box.x + visible_box.w - active_width - next_width;
        if (has_prev && prev_width + active_width <= visible_box.w)
            return visible_box.x + prev_width;
        if (!has_prev)
            return visible_box.x;
        return fallback_x;
    }

    if (has_prev) {
        if (prev_width + active_width <= visible_box.w)
            return visible_box.x + prev_width;
        return visible_box.x + visible_box.w - active_width;
    }

    return fallback_x;
}

double choose_anchor_y(bool has_next, bool has_prev, double active_height, double next_height,
                       double prev_height, const Box &visible_box) {
    if (has_next && active_height + next_height <= visible_box.h)
        return visible_box.y + visible_box.h - active_height - next_height;
    if (has_prev) {
        if (prev_height + active_height <= visible_box.h)
            return visible_box.y + prev_height;
        if (!has_next)
            return visible_box.y + visible_box.h - active_height;
    }
    return visible_box.y;
}

LocalRenderInterval rendered_local_interval(double local_pos, double local_size,
                                            double border, double gap_before, double gap_after) {
    const auto start = local_pos + border + gap_before;
    const auto span = std::max(local_size - 2.0 * border - gap_before - gap_after, 1.0);
    return {.start = start, .end = start + span};
}

OverviewProjection compute_overview_projection(std::span<const OverviewRect> items,
                                               const Box &visible_box) {
    if (items.empty() ||
        !std::isfinite(visible_box.w) || !std::isfinite(visible_box.h) ||
        visible_box.w <= 0.0 || visible_box.h <= 0.0)
        return {};

    Hyprutils::Math::Vector2D bmin(items.front().x0, items.front().y0);
    Hyprutils::Math::Vector2D bmax(items.front().x1, items.front().y1);
    for (const auto &item : items) {
        if (item.x0 < bmin.x)
            bmin.x = item.x0;
        if (item.x1 > bmax.x)
            bmax.x = item.x1;
        if (item.y0 < bmin.y)
            bmin.y = item.y0;
        if (item.y1 > bmax.y)
            bmax.y = item.y1;
    }

    const auto width = bmax.x - bmin.x;
    const auto height = bmax.y - bmin.y;
    if (width <= 0.0 || height <= 0.0) {
        const auto offset = Hyprutils::Math::Vector2D(bmin.x - visible_box.x, bmin.y - visible_box.y);
        return OverviewProjection{bmin, bmax, width, height, 1.0, offset};
    }

    const auto scale = std::min(visible_box.w / width, visible_box.h / height);
    const auto offset = Hyprutils::Math::Vector2D(0.5 * (visible_box.w - width * scale),
                                                  0.5 * (visible_box.h - height * scale));
    return OverviewProjection{bmin, bmax, width, height, scale, offset};
}

bool stack_overflows_viewport_in_direction(double active_start, double active_span,
                                           double viewport_start, double viewport_span,
                                           Mode mode, Direction direction) {
    if (!std::isfinite(active_start) || !std::isfinite(active_span) ||
        !std::isfinite(viewport_start) || !std::isfinite(viewport_span) ||
        active_span <= 0.0 || viewport_span <= 0.0)
        return false;

    const auto backward = local_item_backward_direction(mode);
    const auto forward = local_item_forward_direction(mode);
    if (direction != backward && direction != forward)
        return false;

    const double roundedStart = std::round(active_start);
    const double roundedEnd = std::round(active_start + active_span);
    const double roundedViewportStart = std::round(viewport_start);
    const double roundedViewportEnd = std::round(viewport_start + viewport_span);

    if (direction == backward)
        return roundedStart < roundedViewportStart;

    // An oversized stack already pinned at viewport_start cannot be shifted any
    // further by lane relayout, so let forward focus advance instead of looping.
    if (active_span >= viewport_span && roundedStart == roundedViewportStart)
        return false;

    return roundedEnd > roundedViewportEnd;
}

} // namespace KartaCore
