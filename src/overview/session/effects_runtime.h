/**
 * @file overview/session/effects_runtime.h
 * @brief Runtime seam for overview accept/restore side-effect orchestration.
 */
#pragma once

#include <vector>

#include "overview/model/model.h"

namespace Overview::SessionEffects {

struct Runtime {
    virtual ~Runtime() = default;

    virtual WORKSPACEID               currentWorkspaceId() const = 0;
    virtual PHLWORKSPACE              getWorkspaceByID(WORKSPACEID workspaceId) const = 0;
    virtual std::vector<PHLWORKSPACE> getWorkspaces() const = 0;
    virtual PHLMONITOR                getMonitorFromID(MONITORID monitorId) const = 0;
    virtual PHLMONITOR                getFocusedMonitor() const = 0;

    virtual MONITORID                 monitorId(const PHLMONITOR& monitor) const = 0;
    virtual WORKSPACEID               workspaceId(const PHLWORKSPACE& workspace) const = 0;
    virtual MONITORID                 workspaceMonitorId(const PHLWORKSPACE& workspace) const = 0;
    virtual bool                      isWorkspaceSpecial(const PHLWORKSPACE& workspace) const = 0;
    virtual PHLWINDOW                 workspaceLastFocusedWindow(const PHLWORKSPACE& workspace) const = 0;

    virtual MONITORID                 windowMonitorId(const PHLWINDOW& window) const = 0;
    virtual bool                      isWindowMapped(const PHLWINDOW& window) const = 0;

    virtual PHLMONITOR                visibleMonitorForWorkspace(const PHLWORKSPACE& workspace) const = 0;
    virtual void                      syncKartaTargetWindow(const PHLWORKSPACE& workspace, const PHLWINDOW& window, MONITORID monitorId) const = 0;
    virtual bool                      focusMonitorWorkspace(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId,
                                                            bool requireMonitorFocus, const char* context, bool warpCursor = false) const = 0;
    virtual bool                      switchToWindow(const PHLWINDOW& window, bool warpCursor) const = 0;
};

OriginState captureOrigin(const Runtime& runtime);
WORKSPACEID nextWorkspaceId(const Runtime& runtime);
bool        acceptTarget(const Runtime& runtime, const Target& selection);
bool        restoreOrigin(const Runtime& runtime, const OriginState& origin);

} // namespace Overview::SessionEffects
