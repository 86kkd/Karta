/**
 * @file focus_pointer_sync.cpp
 * @brief Coalesce focus-driven pointer updates after layout and mapping settle.
 */
#include "focus_pointer_sync.h"
#include "hyprland_runtime.h"
#include "monitor_geometry_runtime.h"
#include "service_slot.h"
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <cmath>
#include <cstdint>

namespace KartaCore::FocusPointerSync {
namespace {

struct FocusPointerSyncState {
    CHyprSignalListener       mouseMove;
    CHyprSignalListener       mouseButton;
    UP<SEventLoopDoLaterLock> pending;
    uint64_t                  generation = 0;
    Vector2D                  requestedPointer;
};

ServiceSlot<FocusPointerSyncState>& stateSlot() {
    static ServiceSlot<FocusPointerSyncState> slot;
    return slot;
}

void cancel(FocusPointerSyncState& state) {
    ++state.generation;
    state.pending.reset();
}

void cancelIfActive() {
    if (stateSlot().hasInstance())
        cancel(stateSlot().get());
}

bool warpToWindowCenter(const PHLWINDOW& window) {
    const auto& pointerMgr = Pointer::mgr();
    if (!window || !pointerMgr)
        return false;

    const auto size = HyprlandRuntime::windowSize(window);
    const auto center = HyprlandRuntime::windowPosition(window) + size * 0.5;
    if (size.x <= 0 || size.y <= 0 || !std::isfinite(center.x) || !std::isfinite(center.y))
        return false;

    // Position-only warp bypasses no_warps without generating input activity
    // that would wake a hidden cursor or reset its inactivity timer.
    pointerMgr->warpTo(center);
    return true;
}

} // namespace

void initialize() {
    const auto& eventBus = Event::bus();
    if (!eventBus)
        return;

    auto& state = stateSlot().get();
    state.mouseMove = eventBus->m_events.input.mouse.move.listen([](Vector2D position, Event::SCallbackInfo&) {
        if (!stateSlot().hasInstance())
            return;
        auto& current = stateSlot().get();
        if (!current.pending)
            return;
        // Refocus may emit a move notification at unchanged coordinates.
        if (position != current.requestedPointer)
            cancel(current);
    });
    state.mouseButton = eventBus->m_events.input.mouse.button.listen([](IPointer::SButtonEvent, Event::SCallbackInfo&) {
        if (!stateSlot().hasInstance())
            return;
        auto& current = stateSlot().get();
        if (!current.pending)
            return;
        cancel(current);
    });
}

void shutdown() {
    if (!stateSlot().hasInstance())
        return;
    cancel(stateSlot().get());
    stateSlot().reset();
}

void request(const PHLWINDOW& window, Policy policy) {
    if (!stateSlot().hasInstance())
        return;
    cancelIfActive();
    if (!window || policy == Policy::Preserve)
        return;

    const auto& pointerMgr = Pointer::mgr();
    if (!pointerMgr || !g_pEventLoopManager)
        return;

    // Both navigation and mapping must wait for committed target geometry.
    // Never force focus here: compositor no-focus rules remain authoritative.
    auto& state = stateSlot().get();
    const auto ticket = ++state.generation;
    const auto pointer = pointerMgr->position();
    state.requestedPointer = pointer;
    state.pending = g_pEventLoopManager->doLaterLock([weak = PHLWINDOWREF(window), ticket, pointer] {
        if (!stateSlot().hasInstance())
            return;
        auto& current = stateSlot().get();
        if (ticket != current.generation)
            return;
        const auto target = weak.lock();
        const auto expectedPointer = pointer;
        current.pending.reset();

        const auto& mgr = Pointer::mgr();
        if (!target || !mgr || !HyprlandRuntime::isWindowActive(target) ||
            mgr->position() != expectedPointer)
            return;
        (void)warpToWindowCenter(target);
    });
}

void requestMonitor(const PHLMONITOR& monitor, Policy policy) {
    if (!stateSlot().hasInstance())
        return;
    cancelIfActive();
    if (!monitor || policy == Policy::Preserve)
        return;

    const auto& pointerMgr = Pointer::mgr();
    if (!pointerMgr || !g_pEventLoopManager)
        return;

    auto& state = stateSlot().get();
    const auto ticket = ++state.generation;
    const auto pointer = pointerMgr->position();
    state.requestedPointer = pointer;
    state.pending = g_pEventLoopManager->doLaterLock([weak = PHLMONITORREF(monitor), ticket, pointer] {
        if (!stateSlot().hasInstance())
            return;
        auto& current = stateSlot().get();
        if (ticket != current.generation)
            return;
        const auto target = weak.lock();
        const auto expectedPointer = pointer;
        current.pending.reset();

        const auto focusState = Desktop::focusState();
        const auto& mgr = Pointer::mgr();
        if (!target || !focusState || !mgr || focusState->monitor() != target ||
            mgr->position() != expectedPointer)
            return;

        if (const auto active = focusState->window();
            active && active->monitorID() == target->m_id && warpToWindowCenter(active))
            return;

        const auto box = KartaCore::logical_monitor_box(target);
        const Vector2D center{box.x + box.w * 0.5, box.y + box.h * 0.5};
        if (box.w <= 0 || box.h <= 0 || !std::isfinite(center.x) || !std::isfinite(center.y))
            return;
        mgr->warpTo(center);
    });
}

} // namespace KartaCore::FocusPointerSync
