#pragma once

#include <string>
#include <string_view>

#include <hyprland/src/SharedDefs.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>

#include "core/types.h"

namespace KartaLayoutInternal {

// Strongly-typed runtime seam around Hyprland focus, workspace, and builtin
// directional actions.
struct DispatcherRuntime {
    virtual ~DispatcherRuntime() = default;

    virtual bool focusMonitor(const PHLMONITOR& monitor) const = 0;
    virtual bool focusWindow(const PHLWINDOW& window) const = 0;
    virtual bool changeWorkspace(std::string_view selector) const = 0;
    virtual bool moveFocusBuiltin(Direction direction) const = 0;
    virtual bool moveWindowBuiltin(Direction direction) const = 0;

    virtual PHLMONITOR getMonitorFromID(int monitorId) const = 0;
    virtual PHLMONITOR getFocusedMonitor() const = 0;
    virtual bool isWindowActive(const PHLWINDOW& window) const = 0;

    virtual std::string monitorName(const PHLMONITOR& monitor) const = 0;
    virtual WORKSPACEID workspaceID(const PHLWORKSPACE& workspace) const = 0;
    virtual bool isWorkspaceSpecial(const PHLWORKSPACE& workspace) const = 0;
    virtual std::string workspaceSelector(const PHLWORKSPACE& workspace) const = 0;
    virtual bool activateMonitorWorkspaceDirectly(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const = 0;
    virtual bool isWorkspaceActiveOnMonitor(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const = 0;
    virtual bool isWorkspaceBoundToOtherMonitor(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const {
        (void)monitor;
        (void)workspace;
        (void)fallbackWorkspaceId;
        return false;
    }

    virtual MONITORID windowMonitorID(const PHLWINDOW& window) const = 0;
    virtual WORKSPACEID windowWorkspaceID(const PHLWINDOW& window) const = 0;
    virtual void warpCursorToWindow(const PHLWINDOW& window) const = 0;
    virtual void warpCursorToMonitor(const PHLMONITOR& monitor) const = 0;
};

// Logic entry points that accept an explicit runtime so tests can drive them.
bool dispatch_builtin_movefocus(const DispatcherRuntime& runtime, Direction direction);
bool dispatch_builtin_movewindow(const DispatcherRuntime& runtime, Direction direction);
bool focus_monitor_workspace(const DispatcherRuntime& runtime,
                             const PHLMONITOR& monitor,
                             const PHLWORKSPACE& workspace,
                             WORKSPACEID fallback_workspace_id,
                             bool require_monitor_focus = true,
                             const char* context = nullptr,
                             bool warp_cursor = false);
bool switch_to_window(const DispatcherRuntime& runtime, const PHLWINDOW& window, bool warp_cursor = false);
// Return true when a focus change came from pointer hover or click and should
// preserve the current lane viewport instead of scrolling the stack into view.
bool focus_reason_preserves_viewport(Desktop::eFocusReason reason);

} // namespace KartaLayoutInternal
