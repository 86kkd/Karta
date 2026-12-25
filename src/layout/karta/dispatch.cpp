/**
 * @file dispatch.cpp
 * @brief Strongly-typed Hyprland action helpers for karta focus/workspace flows.
 *
 * Centralizes monitor focus, window focus, workspace activation, and builtin
 * directional fallbacks directly on `Config::Actions` without string selector
 * round-trips.
 */
#include <string>
#include <string_view>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/shared/actions/ConfigActions.hpp>
#include <hyprland/src/output/Monitor.hpp>

#include "core/focus_pointer_sync.h"
#include "core/hyprland_runtime.h"
#include "core/workspace_selector.h"
#include "internal.h"

namespace {

// Default production runtime backed by Hyprland globals.
class HyprlandDispatcherRuntime final : public KartaLayoutInternal::DispatcherRuntime {
public:
    bool focusMonitor(const PHLMONITOR& monitor) const override {
        return monitor && Config::Actions::focusMonitor(monitor).has_value();
    }

    bool focusWindow(const PHLWINDOW& window) const override {
        return window && Config::Actions::focus(window).has_value();
    }

    bool changeWorkspace(std::string_view selector) const override {
        return !selector.empty() && Config::Actions::changeWorkspace(std::string(selector)).has_value();
    }

    bool moveFocusBuiltin(Direction direction) const override {
        const auto mathDir = KartaLayoutInternal::direction_to_math(direction);
        return mathDir && Config::Actions::moveFocus(*mathDir).has_value();
    }

    bool moveWindowBuiltin(Direction direction) const override {
        const auto mathDir = KartaLayoutInternal::direction_to_math(direction);
        return mathDir && Config::Actions::moveInDirection(*mathDir).has_value();
    }

    PHLMONITOR getMonitorFromID(int monitorId) const override {
        return g_pCompositor ? KartaCore::HyprlandRuntime::monitorById(monitorId) : nullptr;
    }

    PHLMONITOR getFocusedMonitor() const override {
        return g_pCompositor ? KartaCore::HyprlandRuntime::monitorForKeyboardAction() : nullptr;
    }

    bool isWindowActive(const PHLWINDOW& window) const override {
        return g_pCompositor && window && KartaCore::HyprlandRuntime::isWindowActive(window);
    }

    std::string monitorName(const PHLMONITOR& monitor) const override {
        return monitor ? monitor->m_name : std::string();
    }

    WORKSPACEID workspaceID(const PHLWORKSPACE& workspace) const override {
        return workspace ? KartaCore::HyprlandRuntime::workspaceId(workspace) : WORKSPACE_INVALID;
    }

    bool isWorkspaceSpecial(const PHLWORKSPACE& workspace) const override {
        return workspace && KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace);
    }

    std::string workspaceSelector(const PHLWORKSPACE& workspace) const override {
        return KartaCore::workspace_selector(workspace);
    }

    bool activateMonitorWorkspaceDirectly(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const override {
        if (!monitor)
            return false;

        auto target = workspace;
        if (!target && fallbackWorkspaceId != WORKSPACE_INVALID) {
            target = KartaCore::HyprlandRuntime::workspaceById(fallbackWorkspaceId);
            if (!target && fallbackWorkspaceId >= 0)
                target = State::workspaceState()->createNumbered(
                    Workspace::SWorkspaceNumberedID(static_cast<Workspace::WorkspaceIDContainer>(fallbackWorkspaceId)), monitor);
        }
        if (!target || target->monitorID() != monitor->m_id)
            return false;

        // Focusing the monitor first refocuses its outgoing workspace and can
        // overwrite the window it remembers. Switch in place, without synthetic
        // pointer movement; background karta members must not acquire focus.
        const bool noFocus = getFocusedMonitor() != monitor;
        if (KartaCore::HyprlandRuntime::isSpecialWorkspace(target)) {
            if (KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor) != KartaCore::HyprlandRuntime::workspaceId(target))
                monitor->setSpecialWorkspace(target, noFocus);
        } else if (monitor->m_activeWorkspace != target) {
            monitor->changeWorkspace(target, false, true, noFocus);
        }

        return isWorkspaceActiveOnMonitor(monitor, target, fallbackWorkspaceId);
    }

    bool isWorkspaceActiveOnMonitor(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const override {
        if (!monitor)
            return false;

        if (workspace) {
            return KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace)
                ? KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor) == KartaCore::HyprlandRuntime::workspaceId(workspace)
                : KartaCore::HyprlandRuntime::activeWorkspaceId(monitor) == KartaCore::HyprlandRuntime::workspaceId(workspace);
        }

        if (fallbackWorkspaceId != WORKSPACE_INVALID)
            return KartaCore::HyprlandRuntime::activeWorkspaceId(monitor) == fallbackWorkspaceId;

        return true;
    }

    bool isWorkspaceBoundToOtherMonitor(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const override {
        if (!monitor)
            return false;

        auto target = workspace;
        if (!target && fallbackWorkspaceId != WORKSPACE_INVALID)
            target = KartaCore::HyprlandRuntime::workspaceById(fallbackWorkspaceId);
        if (!target || KartaCore::HyprlandRuntime::isSpecialWorkspace(target))
            return false;

        const auto boundMonitorId = target->monitorID();
        return boundMonitorId != MONITOR_INVALID && boundMonitorId != monitor->m_id;
    }

    MONITORID windowMonitorID(const PHLWINDOW& window) const override {
        return window ? window->monitorID() : MONITOR_INVALID;
    }

    WORKSPACEID windowWorkspaceID(const PHLWINDOW& window) const override {
        return window ? KartaCore::HyprlandRuntime::windowWorkspaceId(window) : WORKSPACE_INVALID;
    }

    void warpCursorToWindow(const PHLWINDOW& window) const override {
        KartaCore::FocusPointerSync::request(window, KartaCore::FocusPointerSync::Policy::Navigation);
    }

    void warpCursorToMonitor(const PHLMONITOR& monitor) const override {
        KartaCore::FocusPointerSync::requestMonitor(monitor, KartaCore::FocusPointerSync::Policy::Navigation);
    }
};

KartaLayoutInternal::DispatcherRuntime &dispatcher_runtime() {
    static HyprlandDispatcherRuntime runtime;
    return runtime;
}

} // namespace

namespace KartaLayoutInternal {

void sync_new_window_pointer(const PHLWINDOW& window) {
    KartaCore::FocusPointerSync::request(window, KartaCore::FocusPointerSync::Policy::NewWindow);
}

void dispatch_builtin_movefocus(Direction direction) {
    (void)dispatch_builtin_movefocus(dispatcher_runtime(), direction);
}

void dispatch_builtin_movewindow(Direction direction) {
    (void)dispatch_builtin_movewindow(dispatcher_runtime(), direction);
}

// Focus a monitor even when no concrete target window exists yet.
bool focus_monitor_workspace(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallback_workspace_id,
                             bool require_monitor_focus, const char* context, bool warp_cursor) {
    if (require_monitor_focus)
        KartaCore::FocusPointerSync::request(nullptr, KartaCore::FocusPointerSync::Policy::Preserve);
    return focus_monitor_workspace(dispatcher_runtime(), monitor, workspace, fallback_workspace_id,
                                   require_monitor_focus, context, warp_cursor);
}

// Focus a target window and optionally warp the cursor to it.
bool switch_to_window(const PHLWINDOW& window, bool warp_cursor)
{
    KartaCore::FocusPointerSync::request(nullptr, KartaCore::FocusPointerSync::Policy::Preserve);
    return switch_to_window(dispatcher_runtime(), window, warp_cursor);
}

} // namespace KartaLayoutInternal
