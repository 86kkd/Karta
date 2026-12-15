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
#include <cmath>
#include <string>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/layout/target/Target.hpp>

#include "core/interval.h"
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

double stack_cross_span(const KartaCore::Box &geom, Mode mode) {
    return mode == Mode::Column ? geom.h : geom.w;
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
    const auto cross_size = std::max(stack_cross_span(geom, mode) - 2.0 * border - cross_gap.x - cross_gap.y, 1.0);
    const auto main_size = std::max(local_size - 2.0 * border - local_gap0 - local_gap1, 1.0);
    if (mode == Mode::Column)
        return Vector2D(main_size, cross_size);

    return Vector2D(cross_size, main_size);
}

StackWidthPreset parse_stack_width_preset(PHLWINDOW window, double fallback_maxw) {
    // The setting is a visible-stack count, or "floating" to seed the stack
    // from the window's last known floating size when possible.
    const auto defaultWidth = global_stack_width();
    const std::string preset = karta::plugin_config::columnDefaultWidth();
    if (visible_stacks_override() || preset != "floating")
        return {.width = defaultWidth, .maxw = fallback_maxw};

    auto target = window ? window->layoutTarget() : nullptr;
    if (target && target->lastFloatingSize().y > 0)
        return {.width = StackWidth::free(), .maxw = target->lastFloatingSize().x};

    return {.width = defaultWidth, .maxw = fallback_maxw};
}

bool is_window_fully_visible(Window *window, const KartaCore::Box &geom, Mode mode) {
    if (!window)
        return false;

    const auto p0 = std::round(window->get_geom_y());
    const auto p1 = std::round(window->get_geom_y() + window->get_geom_h());
    return KartaCore::Interval::fully_visible(p0, p1, stack_local_origin(geom, mode), local_viewport_end(geom, mode));
}

bool is_window_intersect_viewport(Window *window, const KartaCore::Box &geom, Mode mode) {
    if (!window)
        return false;

    const auto p0 = window->get_geom_y();
    const auto p1 = window->get_geom_y() + window->get_geom_h();
    return KartaCore::Interval::intersects(p0, p1, stack_local_origin(geom, mode), local_viewport_end(geom, mode));
}

// Keep Hyprland's layout target in sync after stack code mutates the logical
// model geometry. Stack/lane code treats the model as authoritative, then
// mirrors the final result back into the compositor target.
void sync_window_target_geometry(PHLWINDOW window) {
    if (!window)
        return;

    const auto target = window->layoutTarget();
    if (!target)
        return;

    target->setPositionGlobal(Hyprutils::Math::CBox(
        KartaCore::HyprlandRuntime::windowPosition(window),
        KartaCore::HyprlandRuntime::windowSize(window)));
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

Stack::Stack(PHLWINDOW cwindow, double maxw, double maxh, Mode mode)
    : mode(mode), height(WindowHeight::One), initialized(false), maxdim(false) {
    // New stacks start from the configured default width preset, then create one
    // model window whose local-axis span matches the stack's current mode.
    const auto preset = StackInternal::parse_stack_width_preset(cwindow, maxw);
    width = preset.width;
    maxw = preset.maxw;

    auto window = std::make_unique<Window>(cwindow, mode == Mode::Column ? maxw : maxh, mode);
    update_width(width, maxw, maxh);
    windows.push_back(std::move(window));
    active = windows.first();
}

Stack::Stack(double maxw, double maxh, Mode mode)
    : mode(mode), height(WindowHeight::One), initialized(true), maxdim(false) {
    update_width(width, maxw, maxh);
}

Stack::Stack(std::unique_ptr<Window> window, StackWidth width, double maxw, double maxh, Mode mode)
    : width(width), mode(mode), height(WindowHeight::One), initialized(true), maxdim(false) {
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

Vector2D Stack::get_height() const {
    if (windows.empty())
        return Vector2D(geom.y, geom.y);

    if (mode == Mode::Column || uses_deck())
        return Vector2D(geom.y, geom.y + geom.h);

    Vector2D height;
    auto *first = windows.first()->data().get();
    auto *last = windows.last()->data().get();
    height.x = first->get_geom_y();
    height.y = last->get_geom_y() + last->get_geom_h();
    return height;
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

Mode Stack::get_mode() const {
    return mode;
}

void Stack::set_mode(Mode nextMode, double maxw, double maxh) {
    if (mode == nextMode)
        return;

    // Mode flips reinterpret which axis is local. Recompute stack bounds for the
    // new orientation, then rewrite the single active window when the stack only
    // owns one item so that its local coordinates still span the whole stack.
    const bool wasExpanded = expanded();
    if (wasExpanded)
        geom = mem.geom;
    mode = nextMode;
    update_width(width, maxw, maxh);
    if (wasExpanded) {
        // Restore into the new orientation, while keeping the focused-window
        // fullsize deck spread over the entire monitor workarea.
        mem.geom = geom;
        geom.w = maxw;
        geom.h = maxh;
    }
    if (active && size() == 1) {
        active->data()->set_geom_h(StackInternal::stack_local_span(geom, mode));
        active->data()->set_geom_y(StackInternal::stack_local_origin(geom, mode));
    }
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
}

#ifdef COLORS_IPC
std::string Stack::get_width_name() const {
    return width.is_free() ? "Free" : "Visible" + std::to_string(width.visible_stacks());
}

std::string Stack::get_height_name() const {
    switch (height) {
    case WindowHeight::Auto:
        return "Auto";
    case WindowHeight::Free:
        return "Free";
    default:
        return "";
    }
}
#endif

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
}

void Stack::apply_width(StackWidth cwidth, double maxw, double maxh) {
    if (!expanded() && !maximized()) {
        update_width(cwidth, maxw, maxh);
        return;
    }

    width = cwidth;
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
                          bool restoredFullscreened, bool restoredMaximized) {
    width = restoredWidth;
    geom = restoredGeom;
    mem.geom = restoredMemGeom;
    fullscreened = restoredFullscreened;
    maxdim = restoredMaximized;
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
