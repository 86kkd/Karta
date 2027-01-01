#pragma once

#include <string>
#include <sys/types.h>
#include <unordered_map>
#include <unordered_set>

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/helpers/signal/Signal.hpp>

#include "core/service_slot.h"
#include "core/session_snapshot.h"

namespace KartaLayoutState {

/**
 * @brief Runtime bridge for cross-reboot Karta session export and restore.
 *
 * Export serializes Karta's live 2D workspace topology, per-workspace lane/stack
 * layout snapshots, floating/special windows, monitor connector names, and
 * window marks into a JSON document for the external `karta-session` CLI.
 *
 * Restore loads a compact restore plan, holds empty kartas open so temporary
 * karta reclamation does not discard them while apps are starting, listens for
 * newly mapped windows (and title updates for multi-window singleton apps like
 * Firefox), places each matched window into its saved workspace/lane/stack slot,
 * and finally restores the saved active Karta and focus.
 */
class SessionController {
  public:
    bool exportSession(const std::string& outputPath);
    bool beginRestore(const std::string& planPath);
    bool finishRestore();
    void cancelRestore();
    void shutdown();

    std::string statusSummary() const;
    bool        writeStatusJson(const std::string& outputPath) const;

  private:
    void disconnectListeners();
    void handleWindowOpened(PHLWINDOW window);
    void handleWindowTitleChanged(PHLWINDOW window);
    void handleWindowClosed(PHLWINDOW window);

    KartaSession::WindowCandidate buildCandidate(PHLWINDOW window) const;
    PHLWORKSPACE ensureTargetWorkspace(const KartaSession::SlotAssignment& assignment) const;
    void applyAssignment(PHLWINDOW window, const KartaSession::SlotAssignment& assignment);
    void applyMarks(PHLWINDOW window, const std::vector<std::string>& marks) const;
    void reprojectWorkspace(int workspaceId) const;
    void reprojectWorkspaces(const std::unordered_set<int>& workspaceIds) const;
    void syncRememberedWorkspaceFocus(const std::unordered_set<int>& workspaceIds) const;
    PHLWINDOW findLiveWindowByKey(uintptr_t windowKey) const;

    KartaSession::PendingRestoreState           pending_;
    std::unordered_map<pid_t, PHLWORKSPACE>     restoredWorkspaceByPid_;
    int                                         focusedMonitorId_ = -1;
    bool                                        handlingEvent_ = false;
    CHyprSignalListener               windowOpen_;
    CHyprSignalListener               windowTitle_;
    CHyprSignalListener               windowClose_;
};

KartaCore::ServiceSlot<SessionController>& sessionControllerSlot();
SessionController&                         sessionController();

} // namespace KartaLayoutState
