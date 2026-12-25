/**
 * @file actions.cpp
 * @brief Command-facing lane operations and focus movement.
 *
 * These methods mutate the active lane in response to user commands: inserting
 * and removing windows, moving focus, reordering stacks, and splitting/merging
 * windows between neighboring stacks.
 */
#include "lane.h"

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/output/Monitor.hpp>

#include "core/layout_profile.h"

using KartaModel::Stack;
using KartaModel::StackWidth;

// Insert a new window into the active lane as a peer stack.
void Lane::add_active_window(PHLWINDOW window) {
    if (!window)
        return;

    const bool singleWindowWorkspace = stacks.size() == 1 && stacks.first()->data()->size() == 1;
    if (singleWindowWorkspace)
        stacks.first()->data()->leave_solo_span(max.w, max.h);

    active = stacks.emplace_after(active, std::make_unique<Stack>(window, max.w, max.h, mode));
    recalculate_lane_geometry();
}

// Remove a window from this lane and keep stack/lane state coherent.
bool Lane::remove_window(PHLWINDOW window) {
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
bool Lane::swapWindows(PHLWINDOW a, PHLWINDOW b) {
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
void Lane::focus_window(PHLWINDOW window) {
    auto *stack = getStackForWindow(window);
    auto *stackNode = getStackNode(stack);
    if (!stack || !stackNode)
        return;

    stack->focus_window(window);
    active = stackNode;
    recalculate_lane_geometry();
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

    if (active->data()->maximized() ||
        active->data()->fullscreen() ||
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

    const auto primaryOrigin = [this](const Stack *stack) {
        return mode == Mode::Column ? stack->get_geom_y() : stack->get_geom_x();
    };
    const auto primarySpan = [this](const Stack *stack) {
        return mode == Mode::Column ? stack->get_geom_h() : stack->get_geom_w();
    };
    const auto setPrimaryOrigin = [this](Stack *stack, double pos) {
        if (mode == Mode::Column)
            stack->set_geom_pos(max.x, pos);
        else
            stack->set_geom_pos(pos, max.y);
    };

    if (dir == KartaCore::local_item_forward_direction(mode)) {
        if (active != stacks.last()) {
            auto next = active->next();
            auto *activeStack = active->data().get();
            auto *nextStack = next->data().get();
            const double targetPos = primaryOrigin(nextStack) + primarySpan(nextStack) - primarySpan(activeStack);
            setPrimaryOrigin(activeStack, targetPos);
            setPrimaryOrigin(nextStack, targetPos - primarySpan(nextStack));
            stacks.swap(active, next);
        }
    } else if (dir == KartaCore::local_item_backward_direction(mode)) {
        if (active != stacks.first()) {
            auto prev = active->prev();
            auto *activeStack = active->data().get();
            auto *prevStack = prev->data().get();
            const double targetPos = primaryOrigin(prevStack);
            setPrimaryOrigin(activeStack, targetPos);
            setPrimaryOrigin(prevStack, targetPos + primarySpan(activeStack));
            stacks.swap(active, prev);
        }
    } else if (dir == KartaCore::stack_item_backward_direction(mode) ||
               dir == KartaCore::stack_item_forward_direction(mode)) {
        active->data()->move_active(dir);
    } else {
        switch (dir) {
        case Direction::Begin:
            if (active != stacks.first()) {
                auto *firstStack = stacks.first()->data().get();
                setPrimaryOrigin(active->data().get(), primaryOrigin(firstStack));
                stacks.move_before(stacks.first(), active);
            }
            break;
        case Direction::End:
            if (active != stacks.last()) {
                auto *lastStack = stacks.last()->data().get();
                auto *activeStack = active->data().get();
                setPrimaryOrigin(activeStack, primaryOrigin(lastStack) + primarySpan(lastStack) - primarySpan(activeStack));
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
    if (sourceStack->maximized() ||
        sourceStack->fullscreen())
        return;

    auto *target = dir == backward ? active->prev() : active->next();
    if (!target)
        return;

    auto payload = extract_active_window_payload();
    if (!payload)
        return;
    const auto targetWindowCountBefore = target->data()->size();

    // Join the destination stack even when it is karta-fullsize. Expanded
    // stacks already know how to present multiple windows as a fullsize deck,
    // so admitting must not clear that flag or fall back to a sibling stack.
    // Still fit child spans when growing from 1 -> 2 windows so exiting
    // fullsize later does not leave two 100%-tall windows overflowing the stack.
    active = target;
    payload.window->set_fullsize_before_join(payload.fullsize);
    active->data()->admit_window(payload.release_window());

    if (targetWindowCountBefore == 1)
        active->data()->fit_windows_to_span();
    recalculate_lane_geometry();
}

void Lane::move_active_window_to_new_stack(Direction dir) {
    if (!active)
        return;

    const auto backward = KartaCore::local_item_backward_direction(mode);
    const auto forward = KartaCore::local_item_forward_direction(mode);
    if (dir != backward && dir != forward)
        return;

    auto *sourceStack = active->data().get();
    if (sourceStack->maximized() ||
        sourceStack->fullscreen() ||
        sourceStack->size() == 1)
        return;

    // The leftover deck keeps its fullsize flag; the expelled window gets back
    // the fullsize state it had before joining this stack.
    auto *sourceNode = active;
    sourceStack = sourceNode->data().get();
    auto payload = extract_active_window_payload();
    if (!payload)
        return;
    const auto restoreFullsize = payload.fullsize;
    auto stack = create_stack_from_payload(std::move(payload));
    if (!stack)
        return;
    auto *stackPtr = stack.get();

    StackNode *inserted = nullptr;
    if (dir == backward) {
        inserted = stacks.emplace_before(sourceNode, std::move(stack));
    } else {
        inserted = stacks.emplace_after(sourceNode, std::move(stack));
    }
    if (restoreFullsize)
        (void)stackPtr->toggle_fullscreen(max);
    position_stack_relative_to_reference(stackPtr, sourceStack, dir);

    active = inserted;
    recalculate_lane_geometry();
}
