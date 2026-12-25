/**
 * @file overview/render/hooks.cpp
 * @brief Internal overview render hook bootstrap.
 */
#include "overview/render/hooks.h"

#include <chrono>
#include <exception>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/devices/IKeyboard.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <linux/input-event-codes.h>
#include <spdlog/spdlog.h>

#include "core/hyprland_runtime.h"
#include "overview/minimap/runtime.h"
#include "overview/navigation/selection.h"
#include "overview/render/draw.h"
#include "overview/render/pass_element.h"
#include "overview/render/state.h"
#include "overview/scene/scene.h"
#include "overview/session/session.h"

namespace Overview {
namespace {

CHyprSignalListener g_renderPreListener = nullptr;
CHyprSignalListener g_renderStageListener = nullptr;
CHyprSignalListener g_keyboardKeyListener = nullptr;
CHyprSignalListener g_mapButtonListener = nullptr;
CHyprSignalListener g_windowCloseListener = nullptr;
CHyprSignalListener g_monitorRemovedListener = nullptr;
CHyprSignalListener g_monitorDestroyListener = nullptr;
bool g_mapPressed = false;

void clear_all_listeners() {
    g_renderPreListener = nullptr;
    g_renderStageListener = nullptr;
    g_keyboardKeyListener = nullptr;
    g_mapButtonListener = nullptr;
    g_windowCloseListener = nullptr;
    g_monitorRemovedListener = nullptr;
    g_monitorDestroyListener = nullptr;
    g_mapPressed = false;
}

bool no_overview_modifiers_remaining() {
    if (!g_pSeatManager)
        return true;

    const auto keyboard = g_pSeatManager->m_keyboard.lock();
    if (!keyboard)
        return true;

    // Hold-to-preview overview commits once the last transient modifier
    // (super/alt/ctrl/shift-style keys) has been released, ignoring lock state
    // such as NumLock (MOD2) and CapsLock.
    return noTransientOverviewModifiersRemaining(keyboard->getModifiers());
}

void damage_monitor_safe(const PHLMONITOR& monitor) {
    if (monitor && g_pHyprRenderer)
        g_pHyprRenderer->damageMonitor(monitor);
}

void damage_monitor_if_animating(const PHLMONITOR& monitor, steady_tp now) {
    if (!monitor || !g_pHyprRenderer)
        return;

    if (renderStateSlot().hasInstance()) {
        auto& state = renderState();
        if (state.previewAnimationActive(monitor->m_id)) {
            g_pHyprRenderer->damageMonitor(monitor);
            return;
        }

        const bool overviewActive = sessionSlot().hasInstance() && session().active();
        if (state.openingAnimationActive(monitor->m_id, now, overviewActive)) {
            g_pHyprRenderer->damageMonitor(monitor);
            return;
        }

        if (state.selectionAnimationActive(monitor->m_id, now)) {
            g_pHyprRenderer->damageMonitor(monitor);
            return;
        }
    }

    if (Minimap::animating(monitor, now))
        g_pHyprRenderer->damageMonitor(monitor);
}

bool backdrop_snapshots_stale(const PHLMONITOR& monitor, const RenderState& state) {
    if (!monitor)
        return false;

    const auto* snapshots = state.backdropSnapshotsForMonitor(static_cast<int>(monitor->m_id));
    if (!snapshots)
        return false;

    for (const auto& snapshot : *snapshots) {
        if (!snapshot || !snapshot->isAllocated() || snapshot->m_size != monitor->m_transformedSize)
            return true;
    }
    return false;
}

void handle_session_transition(steady_tp now) {
    auto& overview = session();
    auto& state = renderState();
    const auto overviewActive = overview.active();
    if (overviewActive == state.lastOverviewActive())
        return;

    if (overviewActive) {
        Minimap::reset();
        state.clearSessionState();
        // Window previews render directly from live surface textures; only
        // background/bottom backdrop layers need an upfront snapshot.
        snapshotBackdropLayers(overview.model(), state);
        for (const auto& region : overview.model().monitors()) {
            state.markOpened(region.monitorId, now);
            damage_monitor_safe(region.monitor);
        }
        state.setLastOverviewActive(true);
        spdlog::info("overview_renderer: enabled monitors={}", overview.model().monitors().size());
    } else {
        clearRenderSessionState();
        spdlog::info("overview_renderer: disabled monitors=0");
    }
}

void update_live_scene_for_monitor(const PHLMONITOR& monitor, steady_tp now) {
    if (!monitor)
        return;

    auto& state = renderState();
    if (backdrop_snapshots_stale(monitor, state))
        snapshotBackdropLayersForMonitor(monitor, state);

    auto scene = buildSceneForMonitor(monitor, session().model());
    if (!scene) {
        state.eraseScene(monitor->m_id);
        return;
    }

    state.updateSelectionPulse(*scene, now);
    state.setScene(monitor->m_id, std::move(*scene));
}

void handle_monitor_gone(const PHLMONITOR& monitor) {
    if (!monitor)
        return;

    if (Minimap::displayMonitorId() == static_cast<int>(monitor->m_id))
        Minimap::reset();

    if (sessionSlot().hasInstance())
        session().handleMonitorDisconnected(monitor);
}

} // namespace

void clearRenderSessionState() {
    g_mapPressed = false;
    if (!renderStateSlot().hasInstance())
        return;

    auto& state = renderState();
    if (g_pHyprRenderer) {
        for (const auto& [monitorId, _scene] : state.scenes()) {
            if (const auto monitor = KartaCore::HyprlandRuntime::monitorById(monitorId)) {
                if (monitor->m_enabled)
                    g_pHyprRenderer->damageMonitor(monitor);
            }
        }
    }
    state.clearSessionState();
    state.setLastOverviewActive(false);
}

bool initializeRendererHooksImpl(HANDLE handle) {
    (void)handle;
    if (g_renderPreListener || g_renderStageListener || g_keyboardKeyListener || g_mapButtonListener ||
        g_windowCloseListener || g_monitorRemovedListener || g_monitorDestroyListener)
        return true;

    if (!Event::bus())
        return false;

    try {
        g_renderPreListener = Event::bus()->m_events.render.pre.listen([](const PHLMONITOR& monitor) {
            if (!monitor || !g_pHyprRenderer || g_pHyprRenderer->context().m_renderingSnapshot)
                return;

            const auto now = std::chrono::steady_clock::now();
            const bool overviewActive = sessionSlot().hasInstance() && session().active();
            if (overviewActive || (renderStateSlot().hasInstance() && renderState().lastOverviewActive()))
                handle_session_transition(now);

            if (sessionSlot().hasInstance() && session().active())
                update_live_scene_for_monitor(monitor, now);

            damage_monitor_if_animating(monitor, now);
        });

        g_renderStageListener = Event::bus()->m_events.render.stage.listen([](const Event::SRenderStageEvent& event) {
            if (!event.context || !g_pHyprRenderer)
                return;

            auto& ctx = event.context->get();
            if (ctx.m_renderingSnapshot)
                return;

            if (event.stage == RENDER_LAST_MOMENT) {
                if (Minimap::visible(event.monitor, std::chrono::steady_clock::now()))
                    g_pHyprRenderer->addPassElement(ctx, makeUnique<KartaMapPassElement>(event.monitor));
                return;
            }
            if (event.stage != RENDER_POST_WINDOWS)
                return;

            const auto monitor = event.monitor;
            if (!monitor || !sessionSlot().hasInstance() || !session().active() || !renderStateSlot().hasInstance())
                return;

            if (renderState().sceneForMonitor(monitor->m_id)) {
                enqueueMonitorBackdrop(ctx, monitor, renderState());
                g_pHyprRenderer->addPassElement(ctx, makeUnique<OverviewPassElement>(monitor));
            }
        });

        g_mapButtonListener = Event::bus()->m_events.input.mouse.button.listen([](IPointer::SButtonEvent event, Event::SCallbackInfo& info) {
            if (event.button != BTN_LEFT)
                return;
            if (event.state == WL_POINTER_BUTTON_STATE_RELEASED && g_mapPressed) {
                g_mapPressed = false;
                info.cancelled = true;
                return;
            }
            if (!sessionSlot().hasInstance() || !session().active() || event.state != WL_POINTER_BUTTON_STATE_PRESSED)
                return;
            if (!Pointer::mgr())
                return;
            const auto monitor = KartaCore::HyprlandRuntime::monitorById(Minimap::displayMonitorId());
            if (!Minimap::visible(monitor, std::chrono::steady_clock::now()))
                return;
            const auto pointer = Pointer::mgr()->position();
            const auto map = Minimap::mapForMonitor(monitor);
            const double x = pointer.x - monitor->m_position.x;
            const double y = pointer.y - monitor->m_position.y;
            if (x < map.panel.x || y < map.panel.y || x >= map.panel.x + map.panel.w || y >= map.panel.y + map.panel.h)
                return;
            info.cancelled = true;
            g_mapPressed = true;
            Minimap::click(pointer.x, pointer.y, &map);
        });

        g_keyboardKeyListener = Event::bus()->m_events.input.keyboard.key.listen([](IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
            (void)info;
            auto& overview = session();
            const auto released = event.state == WL_KEYBOARD_KEY_STATE_RELEASED;
            const auto handledByOverview = overview.consumeInputHandled(released, event.keycode);
            const auto noModifiersRemaining = released && event.updateMods && no_overview_modifiers_remaining();

            if (shouldCloseOverviewOnKeyRelease(overview.active(),
                                                released,
                                                event.updateMods,
                                                handledByOverview,
                                                noModifiersRemaining))
                overview.close(true);
        });

        g_windowCloseListener = Event::bus()->m_events.window.close.listen([](const PHLWINDOW& window) {
            if (sessionSlot().hasInstance() && session().active())
                session().handleWindowClosed(window);
        });

        g_monitorRemovedListener = Event::bus()->m_events.monitor.removed.listen([](const PHLMONITOR& monitor) {
            handle_monitor_gone(monitor);
        });

        g_monitorDestroyListener = Event::bus()->m_events.monitor.destroyMon.listen([](const PHLMONITOR& monitor) {
            handle_monitor_gone(monitor);
        });

        spdlog::info("overview_renderer_init: using render-pass overlay backend");
        return true;
    } catch (const std::exception& e) {
        clear_all_listeners();
        Minimap::reset();
        if (renderStateSlot().hasInstance())
            renderState().clearAll();
        spdlog::warn("overview_renderer_init: disabled after exception: {}", e.what());
        return false;
    }
}

void shutdownRendererHooksImpl(HANDLE handle) {
    (void)handle;
    clear_all_listeners();
    Minimap::reset();
    if (renderStateSlot().hasInstance())
        renderState().clearAll();
    if (g_pHyprRenderer) {
        auto& ctx = g_pHyprRenderer->context();
        if (ctx.active()) {
            ctx.m_pass.removeAllOfType("OverviewPassElement");
            ctx.m_pass.removeAllOfType("KartaMapPassElement");
        }
    }
    spdlog::info("overview_renderer_shutdown");
}

} // namespace Overview
