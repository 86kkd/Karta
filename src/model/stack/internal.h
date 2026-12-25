#pragma once

#include "model/stack/stack.h"

namespace KartaModel::StackInternal {

struct StackWidthPreset {
    StackWidth width = StackWidth::visible(StackWidth::kDefaultVisibleStacks);
    double     primarySpan = 0.0;
};

double stack_local_origin(const KartaCore::Box &geom, Mode mode);
double stack_local_span(const KartaCore::Box &geom, Mode mode);
double stack_primary_span(const KartaCore::Box &geom, Mode mode);
double local_viewport_end(const KartaCore::Box &geom, Mode mode);

Vector2D compose_window_position(const KartaCore::Box &geom, Mode mode, double border,
                                 const Vector2D &cross_gap, double local_pos, double local_gap);
Vector2D compose_window_size(const KartaCore::Box &geom, Mode mode, double border,
                             const Vector2D &cross_gap, double local_size,
                             double local_gap0, double local_gap1);

StackWidthPreset parse_stack_width_preset(const PHLWINDOW &window, double maxw, double maxh, Mode mode);

} // namespace KartaModel::StackInternal
