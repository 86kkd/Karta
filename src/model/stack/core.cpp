/**
 * @file model/stack/core.cpp
 * @brief Stack construction, preset sizing, and basic state accessors.
 *
 * This file introduces the coordinate vocabulary used by the rest of the stack
 * implementation. The important idea for new readers is that a `Stack` reasons
 * in a stack-local axis:
 * - in row mode, the local axis is vertical (`y` / `h`)
 * - in column mode, the local axis is horizontal (`x` / `w`)
 *
 * Later files (`geometry.cpp`, `membership.cpp`) build on that
 * vocabulary, so understanding the helpers below makes the rest of the stack
 * code much easier to follow.
 */
#include "model/stack/internal.h"
#include "model/stack/pointer.h"

#include <algorithm>
#include <string>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/layout/target/Target.hpp>

#include "core/window_key.h"
#include "plugin/config.h"

namespace KartaModel::StackInternal {

// These helpers translate one `KartaCore::Box` into "what does this mean
// along the stack's scrolling axis versus the cross axis?" They are small, but
// they remove a huge amount of mode-dependent branching from later code.
double stack_local_origin(const KartaCore::Box &geom, Mode mode) {
    return mode == Mode::Column ? geom.x : geom.y;
}

double stack_local_span(const KartaCore::Box &geom, Mode mode) {
    return mode == Mode::Column ? geom.w : geom.h;
}

double stack_primary_span(const KartaCore::Box &geom, Mode mode) {
    return mode == Mode::Column ? geom.h : geom.w;
}

double local_viewport_end(const KartaCore::Box &geom, Mode mode) {
    return stack_local_origin(geom, mode) + stack_local_span(geom, mode);
}

// Turn a logical geometry request back into compositor-space coordinates. The
// caller passes values in stack-local vocabulary (`local_pos`, `local_size`);
// these helpers remap them onto x/y/w/h depending on the current mode.
Vector2D compose_window_position(const KartaCore::Box &geom, Mode mode, double border,
                                 const Vector2D &cross_gap, double local_pos, double local_gap) {
    if (mode == Mode::Column)
        return Vector2D(local_pos + border + local_gap, geom.y + border + cross_gap.x);

    return Vector2D(geom.x + border + cross_gap.x, local_pos + border + local_gap);
}

Vector2D compose_window_size(const KartaCore::Box &geom, Mode mode, double border,
                             const Vector2D &cross_gap, double local_size,
                             double local_gap0, double local_gap1) {
    const auto cross_size = std::max(stack_primary_span(geom, mode) - 2.0 * border - cross_gap.x - cross_gap.y, 1.0);
    const auto main_size = std::max(local_size - 2.0 * border - local_gap0 - local_gap1, 1.0);
    if (mode == Mode::Column)
        return Vector2D(main_size, cross_size);

    return Vector2D(cross_size, main_size);
}

StackWidthPreset parse_stack_width_preset(const PHLWINDOW &window, double maxw, double maxh, Mode mode) {
    // The setting is a visible-stack count, or "floating" to seed the stack
    // from the window's last known floating size along the lane primary axis.
    const auto defaultWidth = global_stack_width();
    const double maxPrimary = mode == Mode::Column ? maxh : maxw;
    const std::string preset = karta::plugin_config::columnDefaultWidth();
    if (visible_stacks_override() || preset != "floating")
        return {.width = defaultWidth, .primarySpan = maxPrimary};

    if (const auto target = window ? window->layoutTarget() : nullptr) {
        const auto floatingSize = target->lastFloatingSize();
        const double floatingPrimary = mode == Mode::Column ? floatingSize.y : floatingSize.x;
        if (floatingPrimary > 0.0) {
            const double clamped = maxPrimary > 0.0
                ? std::clamp(floatingPrimary, 1.0, maxPrimary)
                : floatingPrimary;
            return {.width = StackWidth::free(), .primarySpan = clamped};
        }
    }

    return {.width = defaultWidth, .primarySpan = maxPrimary};
}

} // namespace KartaModel::StackInternal

namespace KartaModel {

StackWidth global_stack_width() {
    if (const auto count = visible_stacks_override())
        return StackWidth::visible(*count);
    if (const auto count = parse_visible_stack_count(karta::plugin_config::columnDefaultWidth()))
        return StackWidth::visible(*count);
    return StackWidth::visible(StackWidth::kDefaultVisibleStacks);
}

Stack::Stack(const PHLWINDOW &cwindow, double maxw, double maxh, Mode mode)
    : mode(mode) {
    // New stacks start from the configured default width preset, then create one
    // model window whose local-axis span matches the stack's current mode.
    const auto preset = StackInternal::parse_stack_width_preset(cwindow, maxw, maxh, mode);
    width = preset.width;
    const double targetMaxW = mode == Mode::Column ? maxw : preset.primarySpan;
    const double targetMaxH = mode == Mode::Column ? preset.primarySpan : maxh;

    auto window = std::make_unique<Window>(cwindow, mode == Mode::Column ? maxw : maxh, mode);
    update_width(width, targetMaxW, targetMaxH);
    windows.push_back(std::move(window));
    active = windows.first();
}

Stack::Stack(double maxw, double maxh, Mode mode)
    : mode(mode), initialized(true) {
    update_width(width, maxw, maxh);
}

Stack::Stack(std::unique_ptr<Window> window, StackWidth width, double maxw, double maxh, Mode mode)
    : width(width), mode(mode), initialized(true) {
    // This constructor is used when a window model is already detached from a
    // source stack and must be rebuilt into a fresh one-window destination stack.
    update_width(width, maxw, maxh);
    if (!window)
        return;

    window->set_geom_h(StackInternal::stack_local_span(geom, mode));
    windows.push_back(std::move(window));
    active = windows.first();
}

Stack::~Stack() {
    DeckPointer::forget(this);
}

bool Stack::get_init() const {
    return initialized;
}

void Stack::set_init() {
    initialized = true;
}

size_t Stack::size() const {
    return windows.size();
}

double Stack::get_geom_x() const {
    return geom.x;
}

double Stack::get_geom_y() const {
    return geom.y;
}

double Stack::get_geom_w() const {
    return geom.w;
}

double Stack::get_geom_h() const {
    return geom.h;
}

void Stack::set_geom_w(double w) {
    geom.w = w;
}

void Stack::set_geom_h(double h) {
    geom.h = h;
}

bool Stack::fullscreen() const {
    if (!active)
        return false;

    auto window = active->data()->ptr().lock();
    return KartaCore::HyprlandRuntime::windowIsFullscreen(window);
}

bool Stack::uses_deck() const {
    return windows.size() >= (expanded() ? 2u : 3u) && !fullscreen() && !maximized();
}

bool Stack::expanded() const {
    return fullscreened;
}

bool Stack::maximized() const {
    return maxdim;
}

void Stack::set_mode(Mode nextMode, const KartaCore::Box &bounds) {
    if (mode == nextMode)
        return;

    const Mode oldMode = mode;
    const double oldLocalOrigin = StackInternal::stack_local_origin(geom, oldMode);
    const double oldLocalSpan = StackInternal::stack_local_span(geom, oldMode);
    const double oldMaxPrimary = oldMode == Mode::Column ? bounds.h : bounds.w;
    const double newMaxPrimary = nextMode == Mode::Column ? bounds.h : bounds.w;
    const bool wasExpanded = expanded();
    const double oldSavedPrimary = wasExpanded
        ? StackInternal::stack_primary_span(mem.geom, oldMode)
        : (soloSavedPrimarySpan ? *soloSavedPrimarySpan : StackInternal::stack_primary_span(geom, oldMode));

    mode = nextMode;

    // Compute the non-expanded restored bounds directly in the target
    // orientation so `fullscreened` never poisons `mem.geom` into full workarea.
    double restoredPrimary = newMaxPrimary;
    if (!width.is_free()) {
        restoredPrimary = width.extent(newMaxPrimary);
    } else if (oldSavedPrimary > 0.0 && oldMaxPrimary > 0.0 && newMaxPrimary > 0.0) {
        restoredPrimary = std::clamp(oldSavedPrimary * (newMaxPrimary / oldMaxPrimary), 1.0, newMaxPrimary);
    }
    if (soloSavedPrimarySpan && oldMaxPrimary > 0.0 && newMaxPrimary > 0.0)
        *soloSavedPrimarySpan = std::clamp(*soloSavedPrimarySpan * (newMaxPrimary / oldMaxPrimary), 1.0, newMaxPrimary);

    KartaCore::Box restoredGeom = bounds;
    if (mode == Mode::Column) {
        restoredGeom.w = bounds.w;
        restoredGeom.h = restoredPrimary;
    } else {
        restoredGeom.w = restoredPrimary;
        restoredGeom.h = bounds.h;
    }

    if (wasExpanded || maximized()) {
        mem.geom = restoredGeom;
        geom = bounds;
    } else {
        geom = restoredGeom;
    }

    const double newLocalOrigin = StackInternal::stack_local_origin(geom, mode);
    const double newLocalSpan = StackInternal::stack_local_span(geom, mode);
    if (active && size() == 1) {
        active->data()->set_geom_y(newLocalOrigin);
        active->data()->set_geom_h(newLocalSpan);
    } else if (size() > 1 && newLocalSpan > 0.0) {
        if (oldLocalSpan > 0.0) {
            const double scale = newLocalSpan / oldLocalSpan;
            for (auto win = windows.first(); win != nullptr; win = win->next()) {
                auto *window = win->data().get();
                window->set_geom_y(newLocalOrigin + (window->get_geom_y() - oldLocalOrigin) * scale);
                window->set_geom_h(window->get_geom_h() * scale);
            }
        } else {
            const double equalSpan = newLocalSpan / static_cast<double>(size());
            double cursor = newLocalOrigin;
            for (auto win = windows.first(); win != nullptr; win = win->next()) {
                auto *window = win->data().get();
                window->set_geom_y(cursor);
                window->set_geom_h(equalSpan);
                cursor += equalSpan;
            }
        }
    }
}

void Stack::adapt_to_bounds(const KartaCore::Box &previousBounds, const KartaCore::Box &nextBounds) {
    const bool column = mode == Mode::Column;
    const double oldLocalOrigin = column ? previousBounds.x : previousBounds.y;
    const double newLocalOrigin = column ? nextBounds.x : nextBounds.y;
    const double oldLocalSpan = column ? previousBounds.w : previousBounds.h;
    const double newLocalSpan = column ? nextBounds.w : nextBounds.h;
    const double oldPrimaryOrigin = column ? previousBounds.y : previousBounds.x;
    const double newPrimaryOrigin = column ? nextBounds.y : nextBounds.x;
    const double oldPrimarySpan = column ? previousBounds.h : previousBounds.w;
    const double newPrimarySpan = column ? nextBounds.h : nextBounds.w;

    if (newPrimarySpan <= 0.0 || newLocalSpan <= 0.0) {
        shift_local_geometry(newLocalOrigin - oldLocalOrigin);
        return;
    }

    if (column) {
        geom.x = nextBounds.x;
        geom.w = nextBounds.w;
        if (oldPrimarySpan > 0.0 && newPrimaryOrigin != oldPrimaryOrigin)
            geom.y += newPrimaryOrigin - oldPrimaryOrigin;
    } else {
        geom.y = nextBounds.y;
        geom.h = nextBounds.h;
        if (oldPrimarySpan > 0.0 && newPrimaryOrigin != oldPrimaryOrigin)
            geom.x += newPrimaryOrigin - oldPrimaryOrigin;
    }

    if (expanded() || maximized()) {
        if (column) {
            geom.h = newPrimarySpan;
            mem.geom.w = nextBounds.w;
            mem.geom.h = !width.is_free()
                ? width.extent(newPrimarySpan)
                : (mem.geom.h > 0.0 ? std::clamp(mem.geom.h, 1.0, newPrimarySpan) : newPrimarySpan);
        } else {
            geom.w = newPrimarySpan;
            mem.geom.h = nextBounds.h;
            mem.geom.w = !width.is_free()
                ? width.extent(newPrimarySpan)
                : (mem.geom.w > 0.0 ? std::clamp(mem.geom.w, 1.0, newPrimarySpan) : newPrimarySpan);
        }
    } else if (!width.is_free()) {
        if (column)
            geom.h = width.extent(newPrimarySpan);
        else
            geom.w = width.extent(newPrimarySpan);
    } else {
        const double currentPrimary = StackInternal::stack_primary_span(geom, mode);
        const double clampedPrimary = currentPrimary > 0.0
            ? std::clamp(currentPrimary, 1.0, newPrimarySpan)
            : newPrimarySpan;
        if (column)
            geom.h = clampedPrimary;
        else
            geom.w = clampedPrimary;
    }

    if (soloSavedPrimarySpan)
        *soloSavedPrimarySpan = std::clamp(*soloSavedPrimarySpan, 1.0, newPrimarySpan);

    if (size() == 1 && active) {
        active->data()->set_geom_y(newLocalOrigin);
        active->data()->set_geom_h(newLocalSpan);
    } else if (oldLocalSpan > 0.0 && oldLocalSpan != newLocalSpan) {
        const double localScale = newLocalSpan / oldLocalSpan;
        for (auto win = windows.first(); win != nullptr; win = win->next()) {
            auto *window = win->data().get();
            window->set_geom_y(newLocalOrigin + (window->get_geom_y() - oldLocalOrigin) * localScale);
            window->set_geom_h(window->get_geom_h() * localScale);
        }
    } else if (newLocalOrigin != oldLocalOrigin) {
        shift_local_geometry(newLocalOrigin - oldLocalOrigin);
    }
}

void Stack::enter_solo_span(const KartaCore::Box &workarea) {
    const double maxPrimary = mode == Mode::Column ? workarea.h : workarea.w;
    if (width.is_free() && !expanded() && !soloSavedPrimarySpan) {
        const double currentPrimary = StackInternal::stack_primary_span(geom, mode);
        if (currentPrimary > 0.0 && currentPrimary < maxPrimary)
            soloSavedPrimarySpan = currentPrimary;
    }

    geom = workarea;
    initialized = true;
    if (active && size() == 1) {
        active->data()->update_height(WindowHeight::One, StackInternal::stack_local_span(geom, mode));
        active->data()->set_geom_y(StackInternal::stack_local_origin(geom, mode));
    }
}

void Stack::leave_solo_span(double maxw, double maxh) {
    if (expanded() || maximized())
        return;

    if (!width.is_free()) {
        update_width(width, maxw, maxh);
        return;
    }

    if (soloSavedPrimarySpan) {
        const double maxPrimary = mode == Mode::Column ? maxh : maxw;
        const double restored = maxPrimary > 0.0
            ? std::clamp(*soloSavedPrimarySpan, 1.0, maxPrimary)
            : *soloSavedPrimarySpan;
        if (mode == Mode::Column) {
            geom.w = maxw;
            geom.h = restored;
        } else {
            geom.w = restored;
            geom.h = maxh;
        }
        soloSavedPrimarySpan.reset();
    }
}

double Stack::transfer_primary_span() const {
    if (width.is_free()) {
        if (soloSavedPrimarySpan)
            return *soloSavedPrimarySpan;
        if (expanded()) {
            const double savedPrimary = StackInternal::stack_primary_span(mem.geom, mode);
            if (savedPrimary > 0.0)
                return savedPrimary;
        }
    }
    return StackInternal::stack_primary_span(geom, mode);
}

void Stack::shift_local_geometry(double delta) {
    if (delta == 0.0)
        return;

    for (auto win = windows.first(); win != nullptr; win = win->next()) {
        auto *window = win->data().get();
        window->set_geom_y(window->get_geom_y() + delta);
    }
}

void Stack::set_geom_pos(double x, double y) {
    geom.set_pos(x, y);
}

StackWidth Stack::get_width() const {
    return width;
}

const KartaCore::Box &Stack::get_saved_geom() const {
    return mem.geom;
}

void Stack::set_width_free() {
    width = StackWidth::free();
    soloSavedPrimarySpan.reset();
}

void Stack::update_width(StackWidth cwidth, double maxw, double maxh) {
    // Width intent applies to the stack's primary axis. In column mode that axis
    // is height-like (`geom.h`); in row mode it is width-like (`geom.w`).
    if (mode == Mode::Column) {
        geom.w = maxw;
        geom.h = (maximized() || expanded()) ? maxh : cwidth.extent(maxh);
    } else {
        geom.w = (maximized() || expanded()) ? maxw : cwidth.extent(maxw);
        geom.h = maxh;
    }
    width = cwidth;
    soloSavedPrimarySpan.reset();
}

void Stack::apply_width(StackWidth cwidth, double maxw, double maxh) {
    if (!expanded() && !maximized()) {
        update_width(cwidth, maxw, maxh);
        return;
    }

    width = cwidth;
    soloSavedPrimarySpan.reset();
    if (cwidth.is_free())
        return;
    if (mode == Mode::Column)
        mem.geom.h = cwidth.extent(maxh);
    else
        mem.geom.w = cwidth.extent(maxw);
}

void Stack::append_restored_window(std::unique_ptr<Window> window) {
    if (!window)
        return;

    windows.push_back(std::move(window));
    if (!active)
        active = windows.first();
}

void Stack::restore_state(StackWidth restoredWidth,
                          const KartaCore::Box &restoredGeom, const KartaCore::Box &restoredMemGeom,
                          bool restoredFullscreened, bool /*restoredMaximized*/) {
    width = restoredWidth;
    geom = restoredGeom;
    mem.geom = restoredMemGeom;
    fullscreened = restoredFullscreened;
    maxdim = false;
    soloSavedPrimarySpan.reset();
    initialized = true;
}

KartaLayoutSnapshot::StackSnapshot Stack::capture_snapshot() const {
    KartaLayoutSnapshot::StackSnapshot snapshot;
    snapshot.width = width.to_snapshot();
    snapshot.fullscreened = fullscreened;
    snapshot.maximized = maxdim;
    snapshot.geom = geom;
    snapshot.memGeom = mem.geom;
    snapshot.activeWindowKey = active
        ? KartaCore::window_key(active->data()->ptr().lock())
        : 0;
    for_each_window_model([&](const Window *window) {
        if (window)
            snapshot.windows.push_back(window->capture_snapshot());
    });
    return snapshot;
}

} // namespace KartaModel
