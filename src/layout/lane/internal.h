/**
 * @file layout/lane/internal.h
 * @brief Shared axis-projection and direction helpers for lane translation units.
 */
#pragma once

#include "layout/lane/lane.h"

namespace LaneInternal {

inline double stack_primary_origin(const KartaModel::Stack *stack, Mode mode) {
    return mode == Mode::Column ? stack->get_geom_y() : stack->get_geom_x();
}

inline double stack_primary_span(const KartaModel::Stack *stack, Mode mode) {
    return mode == Mode::Column ? stack->get_geom_h() : stack->get_geom_w();
}

inline void set_stack_primary_span(KartaModel::Stack *stack, Mode mode, double span) {
    if (!stack)
        return;

    if (mode == Mode::Column)
        stack->set_geom_h(span);
    else
        stack->set_geom_w(span);
}

inline void set_stack_primary_position(KartaModel::Stack *stack, Mode mode,
                                       const KartaCore::Box &bounds, double primaryPos) {
    if (!stack)
        return;

    if (mode == Mode::Column)
        stack->set_geom_pos(bounds.x, primaryPos);
    else
        stack->set_geom_pos(primaryPos, bounds.y);
}

inline double box_primary_origin(const KartaCore::Box &box, Mode mode) {
    return mode == Mode::Column ? box.y : box.x;
}

inline double box_primary_span(const KartaCore::Box &box, Mode mode) {
    return mode == Mode::Column ? box.h : box.w;
}

inline double box_primary_end(const KartaCore::Box &box, Mode mode) {
    return box_primary_origin(box, mode) + box_primary_span(box, mode);
}

inline double box_cross_origin(const KartaCore::Box &box, Mode mode) {
    return mode == Mode::Column ? box.x : box.y;
}

inline double box_cross_span(const KartaCore::Box &box, Mode mode) {
    return mode == Mode::Column ? box.w : box.h;
}

inline bool direction_inserts_before(Direction direction) {
    return direction == Direction::Left || direction == Direction::Up || direction == Direction::Begin;
}

} // namespace LaneInternal
