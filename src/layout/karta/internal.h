#pragma once

#include <optional>
#include <string_view>

#include "layout/lane/lane.h"
#include "dispatch_runtime.h"
#include "layout.h"

namespace KartaLayoutInternal {
/**
 * @brief Cached monitor bounds used by karta and lane relayout code.
 *
 * `full` keeps the raw monitor rectangle, while `max` keeps the workarea after
 * Hyprland reserved areas and outer gaps are applied.
 */
struct KartaBounds {
    KartaCore::Box full;
    KartaCore::Box max;
    int               gap;
};

// Compute monitor bounds once so karta and lane logic use the same workarea math.
KartaBounds                    compute_karta_bounds(PHLMONITOR monitor);
// Recalculate one lane against the given workspace/monitor pair.
void                            recalculate_workspace_lane(Lane* lane, PHLMONITOR monitor, PHLWORKSPACE workspace, bool honor_fullscreen);
// Pick the preferred visible workspace on a monitor for cross-monitor handoff.
WORKSPACEID                     preferred_workspace_id(PHLMONITOR monitor, WORKSPACEID source_workspace_id);
// Resolve the monitor currently showing a workspace, including special workspaces.
PHLMONITOR                      visible_monitor_for_workspace(PHLWORKSPACE workspace);
// Lookup the karta layout instance that owns a workspace.
KartaLayout*                   get_karta_for_workspace(WORKSPACEID workspace_id);
// Translate plugin direction to Hyprland monitor direction when possible.
std::optional<Math::eDirection> direction_to_math(Direction direction);
// Pick the best target window on another monitor when crossing focus.
PHLWINDOW                       pick_cross_monitor_target_window(PHLMONITOR monitor, WORKSPACEID workspace_id, Direction direction, PHLWINDOW source_window);
// Return true when a dispatcher call is well-formed and the target dispatcher exists.
bool                            can_invoke_dispatcher(const char* dispatcher, std::string_view arg, const char* context = nullptr);
// Call a Hyprland dispatcher through the shared checked invocation path.
bool                            invoke_dispatcher(const char* dispatcher, std::string_view arg, const char* context = nullptr);
// Dispatch a Hyprland builtin directional command with shared direction mapping.
void                            dispatch_directional_builtin(const char* dispatcher, Direction direction);
// Thin wrapper for builtin movefocus dispatch.
void                            dispatch_builtin_movefocus(Direction direction);
// Focus a monitor, and optionally re-activate its visible normal workspace.
bool                            focus_monitor_workspace(PHLMONITOR monitor, PHLWORKSPACE workspace, WORKSPACEID fallback_workspace_id,
                                                        bool require_monitor_focus = true, const char* context = nullptr,
                                                        bool warp_cursor = false);
// Focus the monitor hosting a target window before focusing the window itself.
void                            focus_window_monitor(PHLWINDOW window);
// Focus a target window and optionally warp the cursor to it.
bool                            switch_to_window(PHLWINDOW window, bool warp_cursor = false);
void                            sync_new_window_pointer(PHLWINDOW window);
// Return the workspace id associated with the current karta command context.
int                             get_workspace_id();
}
