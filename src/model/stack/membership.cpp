/**
 * @file model/stack/membership.cpp
 * @brief Stack membership, focus movement, and active-window transitions.
 *
 * Geometry code assumes the linked-list order of `windows` is authoritative.
 * The helpers in this file therefore do two jobs together: mutate that list and
 * keep the `active` cursor pointing at the logical window the user expects.
 */
#include "model/stack/internal.h"

#include <hyprland/src/Compositor.hpp>

#include "core/layout_profile.h"

#include "model/stack/logic.h"

namespace KartaModel {

Stack::WindowNode *Stack::findWindowNode(const PHLWINDOW &window) const {
    if (!window)
        return nullptr;

    // The list is usually short, so a linear scan keeps membership logic simple
    // and avoids maintaining extra pointer-to-node indexes.
    for (auto win = windows.first(); win != nullptr; win = win->next()) {
        if (win->data()->ptr().lock() == window)
            return win;
    }

    return nullptr;
}

bool Stack::has_window(const PHLWINDOW &window) const {
    return findWindowNode(window) != nullptr;
}

bool Stack::swap_windows(const PHLWINDOW &a, const PHLWINDOW &b) {
    if (a == b)
        return false;

    auto *na = findWindowNode(a);
    auto *nb = findWindowNode(b);
    if (!na || !nb)
        return false;

    na->data()->swap_slot_geometry(*nb->data());
    // Swapping node payloads leaves the old node holding the other window, so
    // advance `active` to keep tracking the same logical window.
    KartaCore::List<std::unique_ptr<Window>>::swap_data(na, nb);
    if (active == na)
        active = nb;
    else if (active == nb)
        active = na;
    return true;
}

bool Stack::swap_active_window_with(Stack &other) {
    if (this == &other || mode != other.mode || !active || !other.active ||
        !get_active_window() || !other.get_active_window() || fullscreen() || other.fullscreen())
        return false;

    auto *a = active->data().get();
    auto *b = other.active->data().get();
    if (other.size() > 1)
        a->set_fullsize_before_join(a->get_fullsize_before_join().value_or(expanded()));
    else
        a->set_fullsize_before_join(std::nullopt);
    if (size() > 1)
        b->set_fullsize_before_join(b->get_fullsize_before_join().value_or(other.expanded()));
    else
        b->set_fullsize_before_join(std::nullopt);
    a->swap_slot_geometry(*b);
    // Swap payloads only: active cursors and list positions stay in their stacks.
    std::swap(active->data(), other.active->data());
    if (previousActive == a)
        previousActive = nullptr;
    if (other.previousActive == b)
        other.previousActive = nullptr;
    return true;
}

void Stack::remove_window(const PHLWINDOW &window) {
    auto *win = findWindowNode(window);
    if (!win)
        return;

    // When the active node is removed, pick the successor that should inherit
    // focus before erasing the node so we do not lose neighborhood context.
    if (active && window == active->data()->ptr().lock())
        active = StackLogic::next_active_after_removal(active, windows.last());

    if (previousActive == win->data().get())
        previousActive = nullptr;
    windows.erase(win);
    if (windows.size() != 1 || !active)
        return;

    // A single surviving window should reset to the canonical full-height state
    // rather than preserving whatever fragment size it previously had.
    active->data()->set_geom_h(StackInternal::stack_local_span(geom, mode));
    active->data()->set_geom_y(StackInternal::stack_local_origin(geom, mode));
}

void Stack::activate_window(WindowNode *node) {
    if (node == active)
        return;
    previousActive = active ? active->data().get() : nullptr;
    active = node;
}

void Stack::focus_window(const PHLWINDOW &window) {
    if (auto *win = findWindowNode(window))
        activate_window(win);
}

PHLWINDOW Stack::get_active_window() {
    return active ? active->data()->ptr().lock() : nullptr;
}

bool Stack::active_at_edge(Direction direction) const {
    if (!active)
        return false;

    switch (direction) {
    case Direction::Left:
        return mode == Mode::Column && active == windows.first();
    case Direction::Right:
        return mode == Mode::Column && active == windows.last();
    case Direction::Up:
        return mode == Mode::Row && active == windows.first();
    case Direction::Down:
        return mode == Mode::Row && active == windows.last();
    default:
        return false;
    }
}

void Stack::move_active(Direction direction) {
    if (!active)
        return;

    const auto backward = KartaCore::stack_item_backward_direction(mode);
    const auto forward = KartaCore::stack_item_forward_direction(mode);
    if (direction == backward && active != windows.first()) {
        auto previous = active->prev();
        auto *activeWin = active->data().get();
        auto *prevWin = previous->data().get();
        const double targetPos = prevWin->get_geom_y();
        activeWin->set_geom_y(targetPos);
        prevWin->set_geom_y(targetPos + activeWin->get_geom_h());
        previousActive = prevWin;
        KartaCore::List<std::unique_ptr<Window>>::swap_data(active, previous);
        active = previous;
        return;
    }

    if (direction == forward && active != windows.last()) {
        auto next = active->next();
        auto *activeWin = active->data().get();
        auto *nextWin = next->data().get();
        const double targetPos = nextWin->get_geom_y() + nextWin->get_geom_h() - activeWin->get_geom_h();
        activeWin->set_geom_y(targetPos);
        nextWin->set_geom_y(targetPos - nextWin->get_geom_h());
        previousActive = nextWin;
        KartaCore::List<std::unique_ptr<Window>>::swap_data(active, next);
        active = next;
    }
}

size_t Stack::active_index() const {
    size_t index = 0;
    for (auto *node = windows.first(); node != nullptr && node != active; node = node->next())
        ++index;
    return index;
}

void Stack::focus_index(size_t index) {
    auto *node = windows.first();
    for (size_t i = 0; node != nullptr && i < index; ++i)
        node = node->next();
    if (node)
        activate_window(node);
}

void Stack::admit_window(std::unique_ptr<Window> window) {
    if (!window)
        return;

    // New windows are inserted adjacent to the active window and inherit its
    // size so the subsequent relayout can start from a stable local geometry.
    if (active) {
        const auto *activeWindow = active->data().get();
        window->set_geom_h(activeWindow->get_geom_h());
        window->set_geom_y(activeWindow->get_geom_y() + activeWindow->get_geom_h());
    } else {
        window->set_geom_h(StackInternal::stack_local_span(geom, mode));
        window->set_geom_y(StackInternal::stack_local_origin(geom, mode));
    }

    activate_window(windows.emplace_after(active, std::move(window)));
}

void Stack::restore_window(std::unique_ptr<Window> window, bool insertBeforeActive) {
    if (!window)
        return;

    // Restoring a detached window differs from admitting a brand-new one: we
    // preserve its remembered size/position unless the stack is currently empty.
    if (!active) {
        window->set_geom_h(StackInternal::stack_local_span(geom, mode));
        window->set_geom_y(StackInternal::stack_local_origin(geom, mode));
        activate_window(windows.emplace_after(active, std::move(window)));
        return;
    }

    activate_window(insertBeforeActive
        ? windows.emplace_before(active, std::move(window))
        : windows.emplace_after(active, std::move(window)));
}

std::unique_ptr<Window> Stack::expel_active() {
    if (!active)
        return {};

    // Ownership is transferred back to the caller. We compute the replacement
    // active node before extracting so later code still has a valid focus cursor.
    auto *nextActive = StackLogic::next_active_after_removal(active, windows.last());
    auto window = windows.extract(active);
    active = nextActive;
    if (window) {
        window->set_deck_label(DeckLabelEdge::None);
        if (previousActive == window.get())
            previousActive = nullptr;
    }
    if (windows.size() == 1 && active) {
        active->data()->set_geom_h(StackInternal::stack_local_span(geom, mode));
        active->data()->set_geom_y(StackInternal::stack_local_origin(geom, mode));
    }
    return window;
}

} // namespace KartaModel
