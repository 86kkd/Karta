#pragma once

#include <span>

#include "types.h"

namespace KartaCore {

// Minimal geometry input needed to compute overview projection bounds.
struct OverviewRect {
    double x0 = 0.0;
    double x1 = 0.0;
    double y0 = 0.0;
    double y1 = 0.0;
};

// Pure overview projection result shared by layout code and tests.
struct OverviewProjection {
    Hyprutils::Math::Vector2D min;
    Hyprutils::Math::Vector2D max;
    double   width = 0.0;
    double   height = 0.0;
    double   scale = 1.0;
    Hyprutils::Math::Vector2D offset;
};

// Final client interval on the stack-local axis after borders and gaps are applied.
struct LocalRenderInterval {
    double start = 0.0;
    double end = 0.0;
};

// Choose the horizontal anchor that keeps the active stack and a useful neighbor visible.
double choose_anchor_x(bool has_next, bool has_prev, double active_width, double next_width,
                       double prev_width, double fallback_x, const Box &visible_box);

// Choose the vertical anchor that keeps the active window and a useful neighbor visible.
double choose_anchor_y(bool has_next, bool has_prev, double active_height, double next_height,
                       double prev_height, const Box &visible_box);

// Compute the final client interval on the local axis after border and gap trimming.
LocalRenderInterval rendered_local_interval(double local_pos, double local_size,
                                            double border, double gap_before, double gap_after);

// Compute the overview projection for a set of stack bounds inside the visible box.
OverviewProjection compute_overview_projection(std::span<const OverviewRect> items,
                                               const Box &visible_box);

// Return true when the active stack extends past the visible viewport along
// the lane's primary axis in `direction`, so keyboard move_focus can reveal it
// before advancing to a neighbor.
bool stack_overflows_viewport_in_direction(double active_start, double active_span,
                                           double viewport_start, double viewport_span,
                                           Mode mode, Direction direction);

} // namespace KartaCore
