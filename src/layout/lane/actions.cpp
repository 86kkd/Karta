/**
 * @file actions.cpp
 * @brief Command-facing lane operations and focus movement.
 *
 * These methods mutate the active lane in response to user commands: inserting
 * and removing windows, moving focus, reordering stacks, and splitting/merging
 * windows between neighboring stacks.
 */
#include "layout/lane/internal.h"

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/output/Monitor.hpp>

#include "core/layout_profile.h"

using KartaModel::Stack;
using KartaModel::StackWidth;

// Insert a new window into the active lane as a peer stack.
void Lane::add_active_window(const PHLWINDOW &window) {
    if (!window)
        return;

    insert_standalone_stack(std::make_unique<Stack>(window, max.w, max.h, mode),
                            KartaCore::local_item_forward_direction(mode),
                            false);
}

// Remove a window from this lane and keep stack/lane state coherent.
bool Lane::remove_window(const PHLWINDOW &window) {
    auto *col = getStackForWindow(window);
    auto *c = getStackNode(col);
    if (!col || !c)
        return !stacks.empty();

    col->remove_window(window);

    if (col->size() == 0) {
        if (c == active)
            active = active != stacks.last() ? active->next() : active->prev();

        stacks.erase(c);
        if (stacks.empty())
            return false;

        recalculate_lane_geometry();
        return true;
    }

    if (stacks.size() == 1 && col->size() == 1) {
        recalculate_lane_geometry();
        return true;
    }

    if (col->size() > 1 && !col->uses_deck())
        col->fit_windows_to_span();
    col->recalculate_stack_geometry(calculate_gap_x(c), gap, max, full);
    return true;
}

// Swap two windows when they both belong to the same stack in this lane.
bool Lane::swapWindows(const PHLWINDOW &a, const PHLWINDOW &b) {
    auto *stackA = getStackForWindow(a);
    auto *stackB = getStackForWindow(b);
    if (!stackA || !stackB || stackA != stackB)
        return false;

    if (!stackA->swap_windows(a, b))
        return false;

    recalculate_lane_geometry();
    return true;
}

// Focus the stack and window that owns the given compositor window.
void Lane::focus_window(const PHLWINDOW &window, bool revealViewport) {
    auto *stack = getStackForWindow(window);
    auto *stackNode = getStackNode(stack);
    if (!stack || !stackNode)
        return;

    const bool windowChangedInStack = stack->get_active_window() != window;
    stack->focus_window(window);
    active = stackNode;
    if (revealViewport) {
        recalculate_lane_geometry();
        return;
    }

    // Preserve the monitor's visible lane viewport (do not shift or pin stacks
    // along the lane axis), while still fanning a card deck when pointer focus
    // activates a different card inside that stack.
    if (windowChangedInStack && stack->uses_deck())
        stack->recalculate_stack_geometry(calculate_gap_x(stackNode), gap, max, full);
}

void Lane::focus_position(size_t stackIndex, std::optional<size_t> windowIndex) {
    set_active_stack_by_index(stackIndex);
    if (!active)
        return;
    if (windowIndex)
        active->data()->focus_index(*windowIndex);
    recalculate_lane_geometry();
}

// Give every stack the same width intent; the caller relayouts.
void Lane::apply_stack_width(StackWidth width) {
    for (auto stack = stacks.first(); stack != nullptr; stack = stack->next())
        stack->data()->apply_width(width, max.w, max.h);
}

// Resize the active window inside the current stack when resizing is allowed.
void Lane::resize_active_window(const Vector2D &delta) {
    if (!active)
        return;

    if (active->data()->fullscreen() ||
        active->data()->expanded())
        return;

    active->data()->resize_active_window(max, calculate_gap_x(active), gap, delta);
    recalculate_lane_geometry();
}

// Change the lane traversal mode used by focus and insertion logic.
void Lane::set_mode(Mode m) {
    if (mode == m)
        return;

    mode = m;
    for (auto stack = stacks.first(); stack != nullptr; stack = stack->next())
        stack->data()->set_mode(mode, max);
    recalculate_lane_geometry();
}

// Reorder stacks along the stack axis, or windows along the stack-item axis.
void Lane::move_active_stack(Direction dir) {
    if (!active)
        return;

    if (dir == KartaCore::local_item_forward_direction(mode)) {
        if (active != stacks.last()) {
            auto next = active->next();
            auto *activeStack = active->data().get();
            auto *nextStack = next->data().get();
            const double nextSpan = LaneInternal::stack_primary_span(nextStack, mode);
            const double targetPos = LaneInternal::stack_primary_origin(nextStack, mode) + nextSpan
                - LaneInternal::stack_primary_span(activeStack, mode);
            LaneInternal::set_stack_primary_position(activeStack, mode, max, targetPos);
            LaneInternal::set_stack_primary_position(nextStack, mode, max, targetPos - nextSpan);
            KartaCore::List<std::unique_ptr<Stack>>::swap_data(active, next);
            active = next;
        }
    } else if (dir == KartaCore::local_item_backward_direction(mode)) {
        if (active != stacks.first()) {
            auto prev = active->prev();
            auto *activeStack = active->data().get();
            auto *prevStack = prev->data().get();
            const double targetPos = LaneInternal::stack_primary_origin(prevStack, mode);
            LaneInternal::set_stack_primary_position(activeStack, mode, max, targetPos);
            LaneInternal::set_stack_primary_position(prevStack, mode, max,
                                                     targetPos + LaneInternal::stack_primary_span(activeStack, mode));
            KartaCore::List<std::unique_ptr<Stack>>::swap_data(active, prev);
            active = prev;
        }
    } else if (dir == KartaCore::stack_item_backward_direction(mode) ||
               dir == KartaCore::stack_item_forward_direction(mode)) {
        active->data()->move_active(dir);
    } else {
        switch (dir) {
        case Direction::Begin:
            if (active != stacks.first()) {
                auto *firstStack = stacks.first()->data().get();
                LaneInternal::set_stack_primary_position(active->data().get(), mode, max,
                                                         LaneInternal::stack_primary_origin(firstStack, mode));
                stacks.move_before(stacks.first(), active);
            }
            break;
        case Direction::End:
            if (active != stacks.last()) {
                auto *lastStack = stacks.last()->data().get();
                auto *activeStack = active->data().get();
                const double targetPos = LaneInternal::stack_primary_origin(lastStack, mode)
                    + LaneInternal::stack_primary_span(lastStack, mode)
                    - LaneInternal::stack_primary_span(activeStack, mode);
                LaneInternal::set_stack_primary_position(activeStack, mode, max, targetPos);
                stacks.move_after(stacks.last(), active);
            }
            break;
        case Direction::Center:
            return;
        default:
            return;
        }
    }

    recalculate_lane_geometry();
}

bool Lane::swap_active_window_with_stack(size_t stackIndex) {
    if (!active)
        return false;
    auto *target = stacks.first();
    for (size_t i = 0; target && i < stackIndex; ++i)
        target = target->next();
    if (!target || (target != active->prev() && target != active->next()))
        return false;

    auto *sourceStack = active->data().get();
    auto *targetStack = target->data().get();
    if (!sourceStack->swap_active_window_with(*targetStack))
        return false;
    active = target;
    recalculate_lane_geometry();
    return true;
}

void Lane::move_active_window_to_adjacent_stack(Direction dir) {
    if (!active)
        return;

    const auto backward = KartaCore::local_item_backward_direction(mode);
    const auto forward = KartaCore::local_item_forward_direction(mode);
    if (dir != backward && dir != forward)
        return;

    auto *sourceStack = active->data().get();
    if (sourceStack->fullscreen())
        return;

    auto *target = dir == backward ? active->prev() : active->next();
    if (!target)
        return;

    auto payload = extract_active_window_payload();
    if (!payload)
        return;

    // Join the destination stack even when it is karta-fullsize. Expanded
    // stacks already know how to present multiple windows as a fullsize deck,
    // so admitting must not clear that flag or fall back to a sibling stack.
    // Still fit child spans when growing from 1 -> 2 windows so exiting
    // fullsize later does not leave two 100%-tall windows overflowing the stack.
    admit_payload_into_stack(target, std::move(payload));
}

void Lane::move_active_window_to_new_stack(Direction dir) {
    if (!active)
        return;

    const auto backward = KartaCore::local_item_backward_direction(mode);
    const auto forward = KartaCore::local_item_forward_direction(mode);
    if (dir != backward && dir != forward)
        return;

    auto *sourceStack = active->data().get();
    if (sourceStack->fullscreen() ||
        sourceStack->size() == 1)
        return;

    // The leftover deck keeps its fullsize flag; the expelled window gets back
    // the fullsize state it had before joining this stack.
    auto payload = extract_active_window_payload();
    if (!payload)
        return;
    const bool restoreFullsize = payload.fullsize;
    insert_standalone_stack(create_stack_from_payload(std::move(payload)),
                            dir,
                            restoreFullsize);
}
