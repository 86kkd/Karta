/**
 * @file model/stack/geometry.cpp
 * @brief Stack geometry transforms, relayout, and resize logic.
 *
 * A Stack owns one viewport-sized strip inside a lane. The functions here keep
 * that strip internally consistent: they rescale child windows, clamp the
 * active window back into view, and translate stack-local coordinates into
 * actual Hyprland window position/size fields.
 */
#include "model/stack/internal.h"

#include <algorithm>
#include <cmath>

#include <hyprland/src/Compositor.hpp>
#include <spdlog/spdlog.h>

#include "model/stack/logic.h"
#include "model/stack/pointer.h"
#include "core/interval.h"
#include "core/span_scale.h"
#include "core/layout_math.h"
#include "core/layout_profile.h"
#include "core/workarea_pager.h"

namespace KartaModel {
namespace {

using KartaCore::Box;

Box logical_window_box(const Box &stackGeom, Mode mode, double border, const Vector2D &gap_x,
                       double localPos, double localSize, double gap0, double gap1) {
    const auto position = StackInternal::compose_window_position(stackGeom, mode, border, gap_x, localPos, gap0);
    const auto size = StackInternal::compose_window_size(stackGeom, mode, border, gap_x, localSize, gap0, gap1);
    return {
        position.x,
        position.y,
        size.x,
        size.y,
    };
}

Box safe_committed_box(const Box &logicalBox, const Box &visibleBox, const Box &fullBox, double minSpan) {
    auto safeBox = logicalBox;
    safeBox.w = std::max(safeBox.w, minSpan);
    safeBox.h = std::max(safeBox.h, minSpan);

    const auto pageBox = KartaCore::project_box_to_workarea_page(logicalBox, fullBox, visibleBox);
    if (pageBox.visible)
        return safeBox;

    const auto visibleRight = visibleBox.x + visibleBox.w;
    const auto visibleBottom = visibleBox.y + visibleBox.h;
    const auto boxRight = logicalBox.x + logicalBox.w;
    const auto boxBottom = logicalBox.y + logicalBox.h;

    if (boxRight <= visibleBox.x)
        safeBox.x = visibleBox.x - safeBox.w;
    else if (logicalBox.x >= visibleRight)
        safeBox.x = visibleRight;

    if (boxBottom <= visibleBox.y)
        safeBox.y = visibleBox.y - safeBox.h;
    else if (logicalBox.y >= visibleBottom)
        safeBox.y = visibleBottom;

    return KartaCore::project_box_to_workarea_page(safeBox, fullBox, visibleBox).committed;
}

std::optional<CBox> commit_window_box(const PHLWINDOW &window, const Box &box) {
    if (!window)
        return std::nullopt;

    // Submit one final goal through the layout target. Writing setBox first and
    // then syncing the target restarts the native animation when target
    // rounding/decorations change that provisional goal.
    const CBox clientBox{box.x, box.y, box.w, box.h};
    if (const auto target = window->layoutTarget()) {
        const auto reserved = window->getFullWindowReservedArea();
        const CBox visualBox{clientBox.pos() - reserved.topLeft,
                             clientBox.size() + reserved.topLeft + reserved.bottomRight};
        target->setPositionGlobal(Layout::STargetBox{.logicalBox = visualBox, .visualBox = visualBox});
        return visualBox;
    }

    window->setBox(clientBox);
    return std::nullopt;
}

bool is_projected_window_fully_visible(const Window *window, double projectedPos,
                                       double viewportStart, double viewportEnd) {
    if (!window)
        return false;

    const auto p0 = std::round(projectedPos);
    const auto p1 = std::round(projectedPos + window->get_geom_h());
    return KartaCore::Interval::fully_visible(p0, p1, std::round(viewportStart), std::round(viewportEnd));
}

} // namespace

std::vector<Stack::DeckWindowEntry> Stack::build_deck_entries(const Vector2D &gap_x) const {
    std::vector<DeckWindowEntry> entries;
    if (!active || !uses_deck())
        return entries;

    std::vector<Window *> models;
    size_t activeIndex = 0;
    std::optional<size_t> previousIndex;
    for (auto node = windows.first(); node; node = node->next()) {
        if (node == active)
            activeIndex = models.size();
        if (node->data().get() == previousActive)
            previousIndex = models.size();
        models.push_back(node->data().get());
    }
    const auto cards = StackLogic::deck_cards(models.size(), activeIndex,
        StackInternal::stack_local_span(geom, mode), StackInternal::stack_primary_span(geom, mode),
        previousIndex, expanded());
    entries.reserve(cards.size());
    for (const auto &card : cards) {
        Window *model = models[card.index];
        const auto window = model->ptr().lock();
        if (!window)
            continue;
        auto frame = geom;
        if (mode == Mode::Column) {
            frame.y += card.inset;
            frame.h -= 2.0 * card.inset;
        } else {
            frame.x += card.inset;
            frame.w -= 2.0 * card.inset;
        }
        const auto border = KartaCore::HyprlandRuntime::windowBorderSize(window);
        const auto labelEdge = !card.narrow ? DeckLabelEdge::None : mode == Mode::Column
            ? (card.index < activeIndex ? DeckLabelEdge::Left : DeckLabelEdge::Right)
            : (card.index < activeIndex ? DeckLabelEdge::Top : DeckLabelEdge::Bottom);
        entries.push_back({
            .model = model,
            .geometry = {window,
                         logical_window_box(frame, mode, border, gap_x,
                                            StackInternal::stack_local_origin(geom, mode) + card.offset,
                                            card.span, 0.0, 0.0),
                         labelEdge,
                         std::max(0.0, card.exposedSpan - 2.0 * border),
                         card.index < activeIndex},
        });
    }
    return entries;
}

std::vector<WindowGeometryEntry> Stack::capture_window_boxes(const Vector2D &gap_x, double gap) const {
    std::vector<WindowGeometryEntry> boxes;
    if (active && uses_deck()) {
        const auto entries = build_deck_entries(gap_x);
        boxes.reserve(entries.size());
        for (const auto &entry : entries)
            boxes.push_back(entry.geometry);
        return boxes;
    }
    for (auto win = windows.first(); win != nullptr; win = win->next()) {
        const auto window = win->data()->ptr().lock();
        if (!window)
            continue;

        const auto gap0 = win == windows.first() ? 0.0 : gap;
        const auto gap1 = win == windows.last() ? 0.0 : gap;
        const auto border = KartaCore::HyprlandRuntime::windowBorderSize(window);
        boxes.push_back({
            .window = window,
            .box = logical_window_box(geom, mode, border, gap_x, win->data()->get_geom_y(), win->data()->get_geom_h(), gap0, gap1),
        });
    }
    return boxes;
}

bool Stack::toggle_fullscreen(const KartaCore::Box &workarea) {
    if (!active)
        return false;

    auto currentGeom = geom;
    if (!fullscreened && width.is_free() && soloSavedPrimarySpan) {
        if (mode == Mode::Column)
            currentGeom.h = *soloSavedPrimarySpan;
        else
            currentGeom.w = *soloSavedPrimarySpan;
    }
    soloSavedPrimarySpan.reset();

    const double fullPrimary = mode == Mode::Column ? workarea.h : workarea.w;
    const double presetPrimary = width.extent(fullPrimary);
    const double fallbackPrimary = global_stack_width().extent(fullPrimary);
    const auto updated = StackLogic::toggle_fullsize_geometry(
        currentGeom,
        mem.geom,
        workarea,
        mode,
        fullscreened,
        width.is_free(),
        presetPrimary,
        fallbackPrimary);
    fullscreened = updated.expanded;
    geom = updated.geom;
    mem.geom = updated.savedGeom;
    for_each_window_model([](Window *window) {
        window->set_fullsize_before_join(std::nullopt);
    });
    return fullscreened;
}

void Stack::set_fullscreen(const KartaCore::Box &fullbbox) {
    full = fullbbox;
}

void Stack::recalculate_stack_geometry(const Vector2D &gap_x, double gap,
                                       const KartaCore::Box &visibleBox,
                                       const KartaCore::Box &fullBox) {
    if (!active)
        return;

    if (fullBox.w > 0.0 && fullBox.h > 0.0)
        full = fullBox;
    const auto effectiveFullBox = (fullBox.w > 0.0 && fullBox.h > 0.0)
        ? fullBox
        : ((full.w > 0.0 && full.h > 0.0) ? full : visibleBox);

    if (!uses_deck()) {
        DeckPointer::forget(this);
        for_each_window_model([](Window *window) { window->set_deck_label(DeckLabelEdge::None); });
    }

    // Hyprland-native fullscreen is a hard override: only the active window is
    // shown and it should exactly match the fullscreen box.
    if (fullscreen()) {
        PHLWINDOW activeWindow = active->data()->ptr().lock();
        if (!activeWindow)
            return;
        active->data()->set_geom_y(StackInternal::stack_local_origin(effectiveFullBox, mode));
        (void)commit_window_box(activeWindow, effectiveFullBox);
        return;
    }

    if (uses_deck()) {
        adjust_windows(active, gap_x, gap, visibleBox, effectiveFullBox);
        return;
    }

    Window *wactive = active->data().get();
    PHLWINDOW win = wactive->ptr().lock();
    if (!win)
        return;
    const auto viewportStart = StackInternal::stack_local_origin(geom, mode);
    const auto viewportSpan = StackInternal::stack_local_span(geom, mode);
    const auto viewportEnd = viewportStart + viewportSpan;
    const auto activeSize = wactive->get_geom_h();
    const auto clampEnd = viewportEnd - activeSize;
    const auto a0 = std::round(wactive->get_geom_y());
    const auto a1 = std::round(wactive->get_geom_y() + activeSize);

    spdlog::debug("stack_recalc_input: active_window={} logical_pos={} logical_span={} geom=({}, {}, {}, {}) mode={}",
                  static_cast<const void*>(win ? win.get() : nullptr),
                  wactive->get_geom_y(),
                  activeSize,
                  geom.x,
                  geom.y,
                  geom.w,
                  geom.h,
                  mode == Mode::Column ? "column" : "row");

    // Pin oversized windows unconditionally so repeated relayouts cannot oscillate.
    if (activeSize >= viewportSpan) {
        wactive->set_geom_y(viewportStart);
        adjust_windows(active, gap_x, gap, visibleBox, effectiveFullBox);
        return;
    }

    // Clamp first when the active window has drifted outside the stack viewport.
    // This catches direct resizes or moves before any reordering heuristics run.
    if (a0 < std::round(viewportStart)) {
        wactive->set_geom_y(viewportStart);
        adjust_windows(active, gap_x, gap, visibleBox, effectiveFullBox);
        return;
    }
    if (a1 > std::round(viewportEnd)) {
        wactive->set_geom_y(clampEnd);
        adjust_windows(active, gap_x, gap, visibleBox, effectiveFullBox);
        return;
    }

    Window *prev = active->prev() ? active->prev()->data().get() : nullptr;
    Window *next = active->next() ? active->next()->data().get() : nullptr;
    const double activePos = wactive->get_geom_y();
    const double prevPos = prev ? activePos - prev->get_geom_h() : 0.0;
    const double nextPos = activePos + activeSize;
    const bool prevVisible = is_projected_window_fully_visible(prev, prevPos, viewportStart, viewportEnd);
    const bool nextVisible = is_projected_window_fully_visible(next, nextPos, viewportStart, viewportEnd);
    // When at least one neighbor is still fully visible at its projected slot,
    // keeping the current anchor avoids unnecessary jumps while navigating.
    if (prevVisible || nextVisible) {
        adjust_windows(active, gap_x, gap, visibleBox, effectiveFullBox);
        return;
    }

    const auto nextSize = next ? next->get_geom_h() : 0.0;
    const auto prevSize = prev ? prev->get_geom_h() : 0.0;
    // If both adjacent windows fell out of view, choose a fresh anchor that
    // brings the active window back to a readable position in the viewport.
    const double newPos =
        mode == Mode::Column
            ? KartaCore::choose_anchor_x(next != nullptr, prev != nullptr, activeSize, nextSize, prevSize, activePos, geom)
            : KartaCore::choose_anchor_y(next != nullptr, prev != nullptr, activeSize, nextSize, prevSize, geom);
    wactive->set_geom_y(newPos);
    adjust_windows(active, gap_x, gap, visibleBox, effectiveFullBox);
    spdlog::debug("stack_recalc_auto: active_window={} prev_visible={} next_visible={} new_pos={}",
                  static_cast<const void*>(win ? win.get() : nullptr),
                  prevVisible,
                  nextVisible,
                  newPos);
}

void Stack::fit_windows_to_span() {
    auto *from = windows.first();
    if (!KartaCore::scale_range_to_span(
            from,
            windows.last(),
            StackInternal::stack_local_span(geom, mode),
            [](WindowNode *node) {
                return node->data()->get_geom_h();
            },
            [](WindowNode *node, double scaledSpan) {
                auto *window = node->data().get();
                window->set_height_free();
                window->set_geom_h(scaledSpan);
            }))
        return;

    double cursor = StackInternal::stack_local_origin(geom, mode);
    for (auto *node = windows.first(); node != nullptr; node = node->next()) {
        node->data()->set_geom_y(cursor);
        cursor += node->data()->get_geom_h();
    }
}

void Stack::adjust_windows(WindowNode *win, const Vector2D &gap_x, double gap,
                           const KartaCore::Box &visibleBox, const KartaCore::Box &fullBox) {
    if (!win)
        return;

    const auto effectiveFullBox = (fullBox.w > 0.0 && fullBox.h > 0.0) ? fullBox : visibleBox;

    if (uses_deck()) {
        // Commit and raise from back to front, so both rendering and pointer
        // hit testing agree with the selected card. Focus itself is unchanged.
        const auto entries = build_deck_entries(gap_x);
        std::vector<DeckPointer::Card> pointerCards;
        pointerCards.reserve(entries.size());
        for (const auto &entry : entries) {
            if (entry.model)
                entry.model->set_deck_label(entry.geometry.labelEdge, entry.geometry.labelSpan);
            const auto border = KartaCore::HyprlandRuntime::windowBorderSize(entry.geometry.window);
            const auto box = safe_committed_box(entry.geometry.box, visibleBox, effectiveFullBox,
                                                std::max(1.0, 2.0 * border + 1.0));
            if (const auto visualBox = commit_window_box(entry.geometry.window, box))
                pointerCards.push_back({entry.geometry.window, *visualBox, entry.geometry.beforeActive});
            Desktop::windowState()->raise(entry.geometry.window);
        }
        DeckPointer::update(this, std::move(pointerCards), mode, visibleBox);
        return;
    }

    // Rebuild pure local ordering around the anchor window without mutating
    // authoritative model `box_y` for monitor reserved edges.
    for (auto w = win->prev(), p = win; w != nullptr; p = w, w = w->prev()) {
        auto *wdata = w->data().get();
        auto *pdata = p->data().get();
        wdata->set_geom_y(pdata->get_geom_y() - wdata->get_geom_h());
    }
    for (auto w = win->next(), p = win; w != nullptr; p = w, w = w->next()) {
        auto *wdata = w->data().get();
        auto *pdata = p->data().get();
        wdata->set_geom_y(pdata->get_geom_y() + pdata->get_geom_h());
    }

    // Translate authoritative model boxes into monitor-relative committed boxes
    // with reserved-edge avoidance applied only at commit time.
    for (auto w = windows.first(); w != nullptr; w = w->next()) {
        PHLWINDOW window = w->data()->ptr().lock();
        if (!window)
            continue;
        const auto gap0 = w == windows.first() ? 0.0 : gap;
        const auto gap1 = w == windows.last() ? 0.0 : gap;
        const auto border = KartaCore::HyprlandRuntime::windowBorderSize(window);
        const auto localSize = w->data()->get_geom_h();
        const auto logicalBox = logical_window_box(geom, mode, border, gap_x, w->data()->get_geom_y(), localSize, gap0, gap1);
        const auto minCommittedSpan = std::max(1.0, 2.0 * border + 1.0);
        const auto committedBox = safe_committed_box(logicalBox, visibleBox, effectiveFullBox, minCommittedSpan);
        (void)commit_window_box(window, committedBox);
    }
}

void Stack::resize_active_window(const KartaCore::Box &bounds, const Vector2D &gap_x, double gap, const Vector2D &delta) {
    if (!active)
        return;

    const auto activeWindow = active->data()->ptr().lock();
    if (!activeWindow)
        return;

    // A pointer drag can resize along two logical axes independently:
    // - stackDelta changes the outer stack size inside the lane
    // - windowDelta changes the active child size inside that stack
    const double stackDelta = mode == Mode::Column ? delta.y : delta.x;
    const double windowDelta = mode == Mode::Column ? delta.x : delta.y;

    if (std::abs(stackDelta) > 0.0) {
        double maxBorder = KartaCore::HyprlandRuntime::windowBorderSize(activeWindow);
        for (auto win = windows.first(); win != nullptr; win = win->next()) {
            if (const auto sibling = win->data()->ptr().lock())
                maxBorder = std::max(maxBorder, KartaCore::HyprlandRuntime::windowBorderSize(sibling));
        }
        const double currentPrimary = StackInternal::stack_primary_span(geom, mode);
        const double nextPrimary = currentPrimary + stackDelta;
        const double minPrimary = 2.0 * (maxBorder + std::max({gap_x.x, gap_x.y, gap}));
        const double maxPrimary = KartaCore::stack_primary_span_limit(mode, bounds);
        const bool stackValid = stackDelta < 0.0 ? (nextPrimary > minPrimary) : (nextPrimary <= maxPrimary);
        if (stackValid) {
            width = StackWidth::free();
            soloSavedPrimarySpan.reset();
            if (mode == Mode::Column)
                geom.h = nextPrimary;
            else
                geom.w = nextPrimary;
        }
    }

    if (!uses_deck() && std::abs(windowDelta) > 0.0) {
        const double gap0 = active == windows.first() ? 0.0 : gap;
        const double gap1 = active == windows.last() ? 0.0 : gap;
        const double activeBorder = KartaCore::HyprlandRuntime::windowBorderSize(activeWindow);
        const double localSpan = StackInternal::stack_local_span(geom, mode);
        const double minLocalSpan = 2.0 * activeBorder + gap0 + gap1;
        const double nextLocalSpan = active->data()->get_geom_h() + windowDelta;
        const bool windowValid = windowDelta < 0.0
            ? (nextLocalSpan > minLocalSpan)
            : (nextLocalSpan <= localSpan);
        if (windowValid) {
            active->data()->set_geom_h(nextLocalSpan);
            active->data()->set_height_free();
        }
    }
}

} // namespace KartaModel
