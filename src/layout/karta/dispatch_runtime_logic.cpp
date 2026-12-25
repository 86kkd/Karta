#include <cstdio>
#include <string>

#include <spdlog/spdlog.h>

#include "dispatch_runtime.h"

namespace {

constexpr WORKSPACEID INVALID_WORKSPACE_ID = static_cast<WORKSPACEID>(-1);

std::string monitor_name(const KartaLayoutInternal::DispatcherRuntime& runtime, PHLMONITOR monitor) {
    const auto name = runtime.monitorName(monitor);
    return name.empty() ? "unknown" : name;
}

bool is_focused_monitor(const KartaLayoutInternal::DispatcherRuntime& runtime, PHLMONITOR monitor) {
    if (!monitor)
        return false;

    return runtime.getFocusedMonitor() == monitor;
}

void focus_window_monitor(const KartaLayoutInternal::DispatcherRuntime& runtime, PHLWINDOW window) {
    if (!window)
        return;

    const auto targetMonitor = runtime.getMonitorFromID(runtime.windowMonitorID(window));
    const auto currentMonitor = runtime.getFocusedMonitor();
    const auto targetMonitorName = runtime.monitorName(targetMonitor);
    if (!targetMonitor || !currentMonitor || targetMonitor == currentMonitor || targetMonitorName.empty())
        return;

    spdlog::debug("switch_to_window: focusing monitor={} before window={} workspace={}",
                  targetMonitorName,
                  static_cast<const void*>(window.get()),
                  runtime.windowWorkspaceID(window));
    (void)KartaLayoutInternal::invoke_dispatcher(runtime, "focusmonitor", targetMonitorName, "focus_window_monitor");
}

} // namespace

namespace KartaLayoutInternal {

bool focus_monitor_workspace(const DispatcherRuntime& runtime,
                             PHLMONITOR monitor,
                             PHLWORKSPACE workspace,
                             WORKSPACEID fallback_workspace_id,
                             bool require_monitor_focus,
                             const char* context,
                             bool warp_cursor) {
    const auto *ctx = context ? context : "focus_monitor_workspace";
    if (!monitor)
        return false;

    const auto targetMonitorName = runtime.monitorName(monitor);
    const auto targetWorkspaceId = workspace ? runtime.workspaceID(workspace) : fallback_workspace_id;
    if (targetMonitorName.empty()) {
        spdlog::warn("{}: monitor name missing for workspace focus workspace={}",
                     ctx,
                     targetWorkspaceId);
        return false;
    }

    const auto selector = runtime.workspaceSelector(workspace);
    const auto fallbackSelector = (!workspace && targetWorkspaceId != INVALID_WORKSPACE_ID)
                                    ? std::to_string(targetWorkspaceId)
                                    : std::string();
    const auto specialWorkspace = workspace && runtime.isWorkspaceSpecial(workspace);
    const auto priorMonitor = runtime.getFocusedMonitor();
    const auto priorMonitorName = monitor_name(runtime, priorMonitor);

    spdlog::debug("{}: focusing monitor={} workspace={} prior_monitor={}",
                  ctx,
                  targetMonitorName,
                  targetWorkspaceId,
                  priorMonitorName);

    const auto switched = runtime.activateMonitorWorkspaceDirectly(monitor, workspace, fallback_workspace_id);
    if (switched) {
        spdlog::debug("{}: monitor {} switched to workspace {} via direct API",
                      ctx,
                      targetMonitorName,
                      targetWorkspaceId);
        // Do not replay workspace dispatch after a successful direct switch:
        // it can refocus under the pointer (or trigger workspace back-and-forth).
        if (!require_monitor_focus)
            return runtime.isWorkspaceActiveOnMonitor(monitor, workspace, fallback_workspace_id);
        if (!is_focused_monitor(runtime, monitor))
            (void)invoke_dispatcher(runtime, "focusmonitor", targetMonitorName, ctx);
        const auto focused = is_focused_monitor(runtime, monitor) &&
            runtime.isWorkspaceActiveOnMonitor(monitor, workspace, fallback_workspace_id);
        if (focused && warp_cursor)
            runtime.warpCursorToMonitor(monitor);
        return focused;
    }

    if (runtime.isWorkspaceBoundToOtherMonitor(monitor, workspace, fallback_workspace_id)) {
        spdlog::warn("{}: workspace={} is bound to another monitor, skipping focus fallback monitor={}",
                     ctx,
                     targetWorkspaceId,
                     targetMonitorName);
        return false;
    }

    const std::string workspaceArg = (workspace && !specialWorkspace && !selector.empty())
        ? selector
        : (!workspace && !fallbackSelector.empty() ? fallbackSelector : std::string());

    if (!is_focused_monitor(runtime, monitor))
        (void)invoke_dispatcher(runtime, "focusmonitor", targetMonitorName, ctx);

    const bool monitorFocusedBeforeWorkspace = is_focused_monitor(runtime, monitor);
    if (!workspaceArg.empty())
        (void)invoke_dispatcher(runtime, "workspace", workspaceArg, ctx);

    // If the monitor was already focused before dispatching `workspace` and
    // the workspace dispatch itself moved focus away (or bound the workspace to
    // another monitor), abort immediately instead of ping-ponging focus 3x.
    if ((monitorFocusedBeforeWorkspace && !is_focused_monitor(runtime, monitor)) ||
        runtime.isWorkspaceBoundToOtherMonitor(monitor, workspace, fallback_workspace_id)) {
        spdlog::warn("{}: workspace={} moved focus away from monitor={} (now on {}), aborting retries",
                     ctx,
                     targetWorkspaceId,
                     targetMonitorName,
                     monitor_name(runtime, runtime.getFocusedMonitor()));
        return false;
    }

    if (!is_focused_monitor(runtime, monitor)) {
        const auto retryContext = std::string(ctx).append("_retry");
        (void)invoke_dispatcher(runtime, "focusmonitor", targetMonitorName, retryContext.c_str());
        const bool monitorFocusedBeforeRetryWorkspace = is_focused_monitor(runtime, monitor);
        if (!workspaceArg.empty())
            (void)invoke_dispatcher(runtime, "workspace", workspaceArg, retryContext.c_str());
        if ((monitorFocusedBeforeRetryWorkspace && !is_focused_monitor(runtime, monitor)) ||
            runtime.isWorkspaceBoundToOtherMonitor(monitor, workspace, fallback_workspace_id)) {
            spdlog::warn("{}: workspace={} moved focus away from monitor={} on retry (now on {}), aborting",
                         ctx,
                         targetWorkspaceId,
                         targetMonitorName,
                         monitor_name(runtime, runtime.getFocusedMonitor()));
            return false;
        }
    }

    const auto focusedMonitor = runtime.getFocusedMonitor();
    spdlog::debug("{}: monitor {} focus result prior={} post={} switched={} final_target_active={}",
                  ctx,
                  targetMonitorName,
                  priorMonitorName,
                  monitor_name(runtime, focusedMonitor),
                  switched,
                  is_focused_monitor(runtime, monitor));

    const auto monitorFocused = focusedMonitor == monitor;
    const auto workspaceActive = runtime.isWorkspaceActiveOnMonitor(monitor, workspace, fallback_workspace_id);
    if (workspaceActive && (!require_monitor_focus || monitorFocused)) {
        if (require_monitor_focus && warp_cursor)
            runtime.warpCursorToMonitor(monitor);
        return true;
    }

    if (!workspaceArg.empty()) {
        spdlog::warn("{}: monitor {} still not focused after attempts workspace={} target={}",
                     ctx,
                     targetMonitorName,
                     targetWorkspaceId,
                     monitor_name(runtime, focusedMonitor));
        (void)invoke_dispatcher(runtime, "focusmonitor", targetMonitorName, "focus_monitor_workspace_verify");
        (void)invoke_dispatcher(runtime, "workspace", workspaceArg, "focus_monitor_workspace_verify");
    }

    const auto finalFocusedMonitor = runtime.getFocusedMonitor();
    const auto focused = runtime.isWorkspaceActiveOnMonitor(monitor, workspace, fallback_workspace_id)
        && (!require_monitor_focus || finalFocusedMonitor == monitor);
    if (focused && require_monitor_focus && warp_cursor)
        runtime.warpCursorToMonitor(monitor);
    return focused;
}

bool switch_to_window(const DispatcherRuntime& runtime, PHLWINDOW window, bool warp_cursor)
{
    if (!window)
        return false;

    focus_window_monitor(runtime, window);

    if (!runtime.isWindowActive(window)) {
        spdlog::debug("switch_to_window: focusing window={} workspace={}",
                      static_cast<const void*>(window.get()),
                      runtime.windowWorkspaceID(window));
        char selector[64];
        std::snprintf(selector, sizeof(selector), "address:0x%lx",
                      reinterpret_cast<unsigned long>(window.get()));
        if (!invoke_dispatcher(runtime, "focuswindow", selector, "switch_to_window")) {
            spdlog::warn("switch_to_window: focuswindow dispatcher failed window={} workspace={}",
                         static_cast<const void*>(window.get()),
                         runtime.windowWorkspaceID(window));
        }
    }

    const auto active = runtime.isWindowActive(window);
    if (!active) {
        spdlog::warn("switch_to_window: window did not become active window={} workspace={} monitor={}",
                     static_cast<const void*>(window.get()),
                     runtime.windowWorkspaceID(window),
                     runtime.windowMonitorID(window));
        return false;
    }

    if (warp_cursor)
        runtime.warpCursorToWindow(window);

    return true;
}

} // namespace KartaLayoutInternal
