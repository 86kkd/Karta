#pragma once

#include <optional>

#include "layout/lane/lane.h"
#include "dispatch_runtime.h"
#include "layout.h"

namespace KartaLayoutInternal {
// Recalculate one lane against the given workspace/monitor pair.
void                            recalculate_workspace_lane(Lane* lane, const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, bool honor_fullscreen);
// Pick the preferred visible workspace on a monitor for cross-monitor handoff.
WORKSPACEID                     preferred_workspace_id(const PHLMONITOR& monitor, WORKSPACEID source_workspace_id);
// Resolve the monitor currently showing a workspace, including special workspaces.
PHLMONITOR                      visible_monitor_for_workspace(const PHLWORKSPACE& workspace);
// Lookup the karta layout instance that owns a workspace.
KartaLayout*                    get_karta_for_workspace(WORKSPACEID workspace_id);
// Translate plugin direction to Hyprland monitor direction when possible.
std::optional<Math::eDirection> direction_to_math(Direction direction);
// Return whether workspace focus should be re-synced before running a focus move.
bool                            should_sync_workspace_focus_before_move(const Lane* activeLane);
// Resolve the neighboring monitor in a plugin direction when one exists.
PHLMONITOR                      resolve_monitor_in_direction(const PHLMONITOR& sourceMonitor, Direction direction);
// Sweep hidden special kartas so stale empty-lane state gets marked for restore.
void                            sync_hidden_special_workspace_kartas();
// Pick the best target window on another monitor when crossing focus.
PHLWINDOW                       pick_cross_monitor_target_window(const PHLMONITOR& monitor, WORKSPACEID workspace_id, Direction direction, const PHLWINDOW& source_window);
// Thin wrappers for builtin directional movefocus/movewindow actions.
void                            dispatch_builtin_movefocus(Direction direction);
void                            dispatch_builtin_movewindow(Direction direction);
// Focus a monitor, and optionally re-activate its visible normal workspace.
bool                            focus_monitor_workspace(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallback_workspace_id,
                                                        bool require_monitor_focus = true, const char* context = nullptr,
                                                        bool warp_cursor = false);
// Focus a target window and optionally warp the cursor to it.
bool                            switch_to_window(const PHLWINDOW& window, bool warp_cursor = false);
void                            sync_new_window_pointer(const PHLWINDOW& window);
// Return the workspace id associated with the current karta command context.
int                             get_workspace_id();
}
