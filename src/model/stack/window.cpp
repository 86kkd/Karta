/**
 * @file window.cpp
 * @brief Implementation of the lightweight per-window model used by `Stack`.
 *
 * This file intentionally stays small: it only manages logical height and Y
 * state for a single tiled window. Karta, lane, and stack placement are
 * handled at higher layers.
 */
#include "model/stack/stack.h"

#include "core/layout_profile.h"
#include "core/window_key.h"
#include <hyprland/src/plugins/PluginAPI.hpp>

extern HANDLE PHANDLE;

namespace KartaModel {

Window::Window(const PHLWINDOW &window, double box_h, Mode mode)
    : window(window),
      box_y(window ? KartaCore::stack_local_origin_for_window(mode, KartaCore::HyprlandRuntime::windowPosition(window)) - KartaCore::HyprlandRuntime::windowBorderSize(window) : 0.0),
      box_h(box_h) {}

Window::~Window() {
    if (labelDecoration) {
        HyprlandAPI::removeWindowDecoration(PHANDLE, labelDecoration.get());
        labelDecoration.reset();
    }
}

void Window::set_deck_label(DeckLabelEdge edge, double span) {
    if (edge == DeckLabelEdge::None) {
        if (labelDecoration) {
            labelDecoration->configure(DeckLabelEdge::None, 0.0);
            HyprlandAPI::removeWindowDecoration(PHANDLE, labelDecoration.get());
            labelDecoration.reset();
        }
        return;
    }

    const auto win = window.lock();
    if (!win)
        return;
    if (!labelDecoration) {
        labelDecoration = makeShared<StackLabelDecoration>(win);
        if (!HyprlandAPI::addWindowDecoration(PHANDLE, win, SP<IHyprWindowDecoration>(labelDecoration))) {
            labelDecoration.reset();
            return;
        }
    }
    labelDecoration->configure(edge, span);
}

const PHLWINDOWREF &Window::ptr() const {
    return window;
}

double Window::get_geom_h() const {
    return box_h;
}

double Window::get_geom_y() const {
    return box_y;
}

void Window::set_geom_h(double geom_h) {
    box_h = geom_h;
}

void Window::set_geom_y(double geom_y) {
    box_y = geom_y;
}

std::optional<bool> Window::get_fullsize_before_join() const {
    return fullsizeBeforeJoin;
}

void Window::set_fullsize_before_join(std::optional<bool> fullsize) {
    fullsizeBeforeJoin = fullsize;
}

WindowHeight Window::get_height() const {
    return height;
}

void Window::update_height(WindowHeight h, double max) {
    height = h;
    switch (height) {
    case WindowHeight::One:
        box_h = max;
        break;
    case WindowHeight::TwoThirds:
        box_h = 2.0 * max / 3.0;
        break;
    case WindowHeight::OneHalf:
        box_h = 0.5 * max;
        break;
    case WindowHeight::OneThird:
        box_h = max / 3.0;
        break;
    default:
        break;
    }
}

void Window::set_height_free() {
    height = WindowHeight::Free;
}

void Window::swap_slot_geometry(Window &other) {
    std::swap(height, other.height);
    std::swap(box_y, other.box_y);
    std::swap(box_h, other.box_h);
    std::swap(mem, other.mem);
}

void Window::restore_state(WindowHeight h, double geom_y, double geom_h, double mem_y, double mem_h) {
    height = h;
    box_y = geom_y;
    box_h = geom_h;
    mem.box_y = mem_y;
    mem.box_h = mem_h;
}

KartaLayoutSnapshot::WindowSnapshot Window::capture_snapshot() const {
    const auto compositorWindow = window.lock();
    return {
        .key = KartaCore::window_key(compositorWindow),
        .heightMode = static_cast<int>(height),
        .geomY = box_y,
        .geomH = box_h,
        .memY = mem.box_y,
        .memH = mem.box_h,
    };
}

} // namespace KartaModel
