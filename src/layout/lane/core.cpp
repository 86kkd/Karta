/**
 * @file core.cpp
 * @brief Lane construction, stack ownership, and payload-transfer mechanics.
 *
 * `Lane` is the bridge between karta-level commands and stack-level layout
 * work. A lane owns ordered `Stack` objects, tracks which stack is active, and
 * implements the "take one active window out here, reinsert it there" flows used
 * by move-window and cross-monitor handoff code.
 *
 * Reading guide:
 * - constructors and cache helpers explain lane ownership rules
 * - payload helpers explain how an active window leaves and re-enters a lane
 * - geometry setters describe how a lane reacts when the karta moves/resizes
 */
#include "lane.h"

#include <algorithm>
#include <cmath>

#include <hyprland/src/Compositor.hpp>

#include "core/layout_profile.h"
#include "core/monitor_geometry_runtime.h"

using KartaCore::Box;
using KartaModel::Stack;
using KartaModel::StackWidth;

namespace {

Box page_aligned_full_box(const Box &full_box, const Box &max_box) {
    Box aligned = full_box;
    if (full_box.w > 0.0) {
        const double pageX = std::floor((max_box.x - full_box.x + 1e-9) / full_box.w);
        aligned.x = full_box.x + pageX * full_box.w;
    }
    if (full_box.h > 0.0) {
        const double pageY = std::floor((max_box.y - full_box.y + 1e-9) / full_box.h);
        aligned.y = full_box.y + pageY * full_box.h;
    }
    return aligned;
}

bool direction_inserts_before(Direction direction) {
    return direction == Direction::Left || direction == Direction::Up || direction == Direction::Begin;
}

} // namespace

Lane::Lane(PHLWINDOW window) {
    if (!window)
        return;

    const auto monitor = KartaCore::HyprlandRuntime::monitorById(window->monitorID());
    if (!monitor)
        return;

    mode = KartaCore::default_mode_for_monitor(monitor);
    update_sizes(monitor);
}

Lane::Lane(PHLMONITOR monitor, Mode laneMode)
    : mode(laneMode) {
    if (monitor)
        update_sizes(monitor);
}

Lane::~Lane() = default;

Stack *Lane::getStackForWindow(PHLWINDOW window) const {
    if (!window)
        return nullptr;

    for (auto col = stacks.first(); col != nullptr; col = col->next()) {
        if (col->data()->has_window(window))
            return col->data().get();
    }

    return nullptr;
}

Lane::StackNode *Lane::getStackNode(Stack *stack) const {
    if (!stack)
        return nullptr;

    for (auto node = stacks.first(); node != nullptr; node = node->next()) {
        if (node->data().get() == stack)
            return node;
    }

    return nullptr;
}

bool Lane::empty() const {
    return stacks.empty();
}

bool Lane::is_single_window_lane() const {
    return stacks.size() == 1 && active && active->data()->size() == 1;
}

Mode Lane::get_mode() const {
    return mode;
}

bool Lane::is_ephemeral() const {
    return ephemeral;
}

void Lane::set_ephemeral(bool value) {
    ephemeral = value;
}

bool Lane::has_window(PHLWINDOW window) const {
    return getStackForWindow(window) != nullptr;
}

std::vector<KartaModel::WindowGeometryEntry> Lane::capture_window_boxes() const {
    std::vector<KartaModel::WindowGeometryEntry> boxes;
    for (auto stackNode = stacks.first(); stackNode != nullptr; stackNode = stackNode->next()) {
        const auto stackBoxes = stackNode->data()->capture_window_boxes(calculate_gap_x(stackNode), gap);
        boxes.insert(boxes.end(), stackBoxes.begin(), stackBoxes.end());
    }
    return boxes;
}

PHLWINDOW Lane::get_active_window() const {
    if (!active)
        return nullptr;

    return active->data()->get_active_window();
}

bool Lane::is_active(PHLWINDOW window) const {
    return get_active_window() == window;
}

size_t Lane::stack_count() const {
    return stacks.size();
}

size_t Lane::active_stack_index() const {
    size_t index = 0;
    for (auto *node = stacks.first(); node != nullptr && node != active; node = node->next())
        ++index;
    return index;
}

size_t Lane::active_stack_window_count() const {
    return active ? active->data()->size() : 0;
}

size_t Lane::active_stack_window_index() const {
    return active ? active->data()->active_index() : 0;
}

ActiveWindowRestorePlan Lane::capture_active_window_restore_plan(Direction direction) const {
    ActiveWindowRestorePlan plan;
    plan.direction = direction;

    if (!active)
        return plan;

    auto *stack = active->data().get();
    if (!stack)
        return plan;

    if (stack->size() <= 1) {
        // Removing a non-tail stack shifts `active` to `active->next()`;
        // rollback therefore reinserts before `active` unless it was the tail.
        plan.insertBeforeCurrent = active != stacks.last();
        return plan;
    }

    // If the active stack still contains siblings after extraction, a failed
    // handoff should put the window back next to those siblings instead of
    // materializing a brand-new stack. `expel_active` advances to `next()`
    // unless the extracted window was at the forward edge.
    plan.restoreIntoCurrentStack = true;
    plan.insertBeforeCurrent = !stack->active_at_edge(KartaCore::stack_item_forward_direction(mode));
    return plan;
}

ActiveWindowPayload Lane::extract_active_window_payload() {
    if (!active)
        return {};

    // This is the central "move one active window out of the lane" primitive.
    // The returned payload must carry both the model window and enough sizing
    // intent for the destination lane to rebuild an equivalent stack.
    auto *stack = active->data().get();
    ActiveWindowPayload payload;
    // Free-width stacks need to carry their current rendered primary span so a
    // later reinsertion does not collapse back to the lane default preset.
    payload.width = stack->get_width();
    payload.primarySpan = stack_primary_span_for_transfer(stack);
    const auto stackExpanded = stack->expanded();

    payload.window = stack->expel_active(gap);
    if (!payload.window)
        return {};
    payload.fullsize = payload.window->get_fullsize_before_join().value_or(stackExpanded);
    payload.window->set_fullsize_before_join(std::nullopt);

    if (stack->size() == 0) {
        // If the extracted window was the last member of its stack, the lane no
        // longer owns that stack at all. Remove the empty stack immediately so
        // later relayout code only sees live stacks.
        auto *emptyNode = active;
        active = emptyNode == stacks.last() ? emptyNode->prev() : emptyNode->next();
        stacks.erase(emptyNode);
        return payload;
    }

    if (stack->size() > 1 && !stack->uses_deck())
        stack->fit_windows_to_span();
    return payload;
}

double Lane::stack_primary_span_for_transfer(const Stack *stack) const {
    if (!stack)
        return 0.0;

    // Preset-width stacks can recompute their span from the destination lane's
    // bounds. Only free-width stacks need to carry an explicit axis span.
    if (!stack->get_width().is_free())
        return mode == Mode::Column ? max.h : max.w;

    return stack->transfer_primary_span();
}

std::unique_ptr<Stack> Lane::create_stack_from_payload(ActiveWindowPayload payload) {
    if (!payload)
        return nullptr;

    // Rebuild a single-window stack in this lane's orientation. The payload is
    // already detached from the source lane, so from here on the destination
    // lane becomes the sole owner of the transferred model window.
    auto window = payload.release_window();
    if (!window)
        return nullptr;

    window->set_geom_h(mode == Mode::Column ? max.w : max.h);
    window->set_geom_y(mode == Mode::Column ? max.x : max.y);

    // `primarySpan` refers to the lane axis: width in row mode, height in
    // column mode. Keep the name axis-neutral so transfer code reads the same
    // in both orientations.
    const auto targetPrimarySpan =
        payload.width.is_free() && payload.primarySpan > 0.0
            ? std::min(payload.primarySpan, mode == Mode::Column ? max.h : max.w)
            : (mode == Mode::Column ? max.h : max.w);
    return std::make_unique<Stack>(std::move(window),
                                   payload.width,
                                   mode == Mode::Column ? max.w : targetPrimarySpan,
                                   mode == Mode::Column ? targetPrimarySpan : max.h,
                                   mode);
}

void Lane::position_stack_relative_to_reference(Stack *stack, const Stack *reference, Direction direction) {
    if (!stack || !reference)
        return;

    const bool insertBefore = direction_inserts_before(direction);
    if (mode == Mode::Column) {
        const auto y = insertBefore
            ? reference->get_geom_y() - stack->get_geom_h()
            : reference->get_geom_y() + reference->get_geom_h();
        stack->set_geom_pos(max.x, y);
        return;
    }

    const auto x = insertBefore
        ? reference->get_geom_x() - stack->get_geom_w()
        : reference->get_geom_x() + reference->get_geom_w();
    stack->set_geom_pos(x, max.y);
}

void Lane::insert_window_payload(ActiveWindowPayload payload, Direction direction) {
    if (!payload)
        return;

    // Fullsize destinations accept incoming windows into the same deck so the
    // expanded flag and restore geometry stay on the original stack.
    if (active && active->data()->expanded()) {
        const auto targetWindowCountBefore = active->data()->size();
        payload.window->set_fullsize_before_join(payload.fullsize);
        auto window = payload.release_window();
        if (!window)
            return;
        active->data()->admit_window(std::move(window));
        if (targetWindowCountBefore == 1)
            active->data()->fit_windows_to_span();
        recalculate_lane_geometry();
        return;
    }

    const bool restoreFullsize = payload.fullsize;
    const bool singleWindowLane = stacks.size() == 1 && stacks.first()->data()->size() == 1;
    if (singleWindowLane)
        stacks.first()->data()->leave_solo_span(max.w, max.h);

    auto stack = create_stack_from_payload(std::move(payload));
    if (!stack)
        return;
    auto *stackPtr = stack.get();
    if (restoreFullsize)
        (void)stackPtr->toggle_fullscreen(max);

    if (!active) {
        stackPtr->set_geom_pos(max.x, max.y);
        stacks.push_back(std::move(stack));
        active = stacks.last();
        recalculate_lane_geometry();
        return;
    }

    // Insert relative to the current active stack, then repair widths when two
    // free non-expanded stacks would otherwise overflow the visible lane span.
    auto *current = active;
    auto *currentStack = current->data().get();

    auto *inserted = stacks.emplace_after(current, std::move(stack));
    if (direction_inserts_before(direction))
        stacks.move_before(current, inserted);

    const double maxPrimary = mode == Mode::Column ? max.h : max.w;
    if (currentStack->get_width().is_free() && !currentStack->expanded() &&
        stackPtr->get_width().is_free() && !stackPtr->expanded()) {
        const double currentSpan = mode == Mode::Column ? currentStack->get_geom_h() : currentStack->get_geom_w();
        const double insertedSpan = mode == Mode::Column ? stackPtr->get_geom_h() : stackPtr->get_geom_w();
        const double totalSpan = currentSpan + insertedSpan;
        if (maxPrimary > 0.0 && totalSpan > maxPrimary && currentSpan > 0.0 && insertedSpan > 0.0) {
            const double scale = maxPrimary / totalSpan;
            if (mode == Mode::Column) {
                currentStack->set_geom_h(currentSpan * scale);
                stackPtr->set_geom_h(insertedSpan * scale);
            } else {
                currentStack->set_geom_w(currentSpan * scale);
                stackPtr->set_geom_w(insertedSpan * scale);
            }
        }
    }

    position_stack_relative_to_reference(stackPtr, currentStack, direction);
    active = inserted;
    recalculate_lane_geometry();
}

void Lane::restore_active_window_payload(ActiveWindowPayload payload, const ActiveWindowRestorePlan &plan) {
    if (!payload)
        return;

    // Failed handoff fallback: either rebuild a standalone stack or put the
    // window back into the original active stack, depending on what was
    // captured before extraction.
    if (!plan.restoreIntoCurrentStack || !active || !active->data()) {
        const auto restoreDirection = plan.insertBeforeCurrent
            ? KartaCore::local_item_backward_direction(mode)
            : KartaCore::local_item_forward_direction(mode);
        if (!active || !active->data()) {
            insert_window_payload(std::move(payload), restoreDirection);
            return;
        }

        if (stacks.size() == 1 && stacks.first()->data()->size() == 1)
            stacks.first()->data()->leave_solo_span(max.w, max.h);

        const bool restoreFullsize = payload.fullsize;
        auto stack = create_stack_from_payload(std::move(payload));
        if (!stack)
            return;
        auto *stackPtr = stack.get();
        if (restoreFullsize)
            (void)stackPtr->toggle_fullscreen(max);

        auto *current = active;
        auto *currentStack = current->data().get();
        auto *inserted = plan.insertBeforeCurrent
            ? stacks.emplace_before(current, std::move(stack))
            : stacks.emplace_after(current, std::move(stack));
        position_stack_relative_to_reference(stackPtr, currentStack, restoreDirection);
        active = inserted;
        recalculate_lane_geometry();
        return;
    }

    auto *stack = active->data().get();
    payload.window->set_fullsize_before_join(payload.fullsize);
    auto window = payload.release_window();

    stack->restore_window(std::move(window), plan.insertBeforeCurrent);
    if (stack->size() > 1 && !stack->uses_deck())
        stack->fit_windows_to_span();

    recalculate_lane_geometry();
}

void Lane::set_karta_geometry(const Box &full_box, const Box &max_box, int gap_size) {
    const auto alignedFull = page_aligned_full_box(full_box, max_box);
    const bool boundsChanged =
        max.x != max_box.x || max.y != max_box.y || max.w != max_box.w || max.h != max_box.h;
    if (boundsChanged && !stacks.empty()) {
        for (auto stack = stacks.first(); stack != nullptr; stack = stack->next())
            stack->data()->adapt_to_bounds(max, max_box);
    }

    full = alignedFull;
    max = max_box;
    gap = gap_size;
}

void Lane::set_restored_karta_geometry(const Box &full_box, const Box &max_box, int gap_size) {
    full = page_aligned_full_box(full_box, max_box);
    max = max_box;
    gap = gap_size;
}

void Lane::append_restored_stack(std::unique_ptr<Stack> stack) {
    if (!stack)
        return;

    stacks.push_back(std::move(stack));
    if (!active)
        active = stacks.first();
}

void Lane::set_active_stack_by_index(size_t index) {
    auto *node = stacks.first();
    for (size_t i = 0; node != nullptr && i < index; ++i)
        node = node->next();

    active = node ? node : stacks.first();
}

KartaLayoutSnapshot::LaneSnapshot Lane::capture_snapshot() const {
    KartaLayoutSnapshot::LaneSnapshot snapshot;
    snapshot.mode = static_cast<int>(mode);
    snapshot.ephemeral = ephemeral;

    size_t index = 0;
    for (auto node = stacks.first(); node != nullptr; node = node->next(), ++index) {
        if (node == active)
            snapshot.activeStackIndex = index;
        snapshot.stacks.push_back(node->data()->capture_snapshot());
    }

    return snapshot;
}
