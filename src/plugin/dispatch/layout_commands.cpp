/**
 * @file plugin/dispatch/layout_commands.cpp
 * @brief Layout-oriented dispatcher entrypoints and registration.
 */
#include "plugin/dispatch/shared.h"

#include <hyprland/src/Compositor.hpp>

#include "core/core.h"
#include "core/direction.h"
#include "layout/karta/internal.h"
#include "layout/karta/workspace_controller.h"
#include "model/stack/width.h"
#include "overview/session/session.h"

namespace dispatchers::detail {
namespace {

// setwindowsize <n>: size the active stack so `n` stacks share the monitor
// workarea along the lane axis.
void dispatch_setwindowsize(const std::string& arg) {
    const auto count = KartaModel::parse_visible_stack_count(firstDispatchArg(arg));
    if (!count)
        return;

    if (const auto action = workspaceLayoutForAction())
        action.layout->setWindowSize(static_cast<int>(action.workspace), *count);
}

// movefocus <dir>: move focus inside karta layout, with optional monitor
// fallback when the active lane cannot move in requested direction.
// This is the top of the focus path:
// keybind -> dispatcher parse -> active karta -> `KartaLayout::moveFocus`.
void dispatch_movefocus(const std::string& arg) {
    const auto direction = parsedDirectionArg(arg);
    if (!direction) {
        spdlog::warn("dispatch_movefocus: unsupported arg='{}'", arg);
        return;
    }

    if (Overview::session().active()) {
        spdlog::info("dispatch_movefocus: overview arg='{}'", arg);
        Overview::session().markInputHandled();
        (void)Overview::session().moveSelection(*direction);
        return;
    }

    const auto action = workspaceLayoutForAction();
    if (action) {
        spdlog::info("dispatch_movefocus: arg='{}' workspace={}", arg, action.workspace);
        action.layout->moveFocus(static_cast<int>(action.workspace), *direction);
        return;
    }

    spdlog::warn("dispatch_movefocus: no layout for arg='{}', fallback builtin", arg);
    KartaLayoutInternal::dispatch_builtin_movefocus(*direction);
}

// focusmonitor <dir>: move monitor focus in normal mode, or move between
// karta-workspace tiles in overview mode.
void dispatch_focusmonitor(const std::string& arg) {
    const auto direction = parsedDirectionArg(arg);
    if (!direction) {
        spdlog::warn("dispatch_focusmonitor: unsupported arg='{}'", arg);
        return;
    }

    if (Overview::session().active()) {
        spdlog::info("dispatch_focusmonitor: overview arg='{}'", arg);
        overviewSessionForDispatch().moveKartaSelection(*direction);
        return;
    }

    if (!g_pCompositor) {
        spdlog::warn("dispatch_focusmonitor: compositor unavailable direction={}",
                     KartaCore::direction_name(*direction));
        return;
    }

    const auto sourceMonitor = KartaCore::monitorForKeyboardAction();
    const auto monitorDirection = KartaLayoutInternal::direction_to_math(*direction);
    if (!sourceMonitor || !monitorDirection) {
        spdlog::warn("dispatch_focusmonitor: no route direction={} source_monitor={}",
                     KartaCore::direction_name(*direction),
                     sourceMonitor ? sourceMonitor->m_id : MONITOR_INVALID);
        return;
    }

    const auto targetMonitor = KartaCore::HyprlandRuntime::monitorInDirection(sourceMonitor, *monitorDirection);
    if (!targetMonitor) {
        spdlog::info("dispatch_focusmonitor: no adjacent monitor direction={} source_monitor={}",
                     KartaCore::direction_name(*direction),
                     sourceMonitor->m_id);
        return;
    }

    const auto targetWorkspaceId = KartaLayoutInternal::preferred_workspace_id(targetMonitor, KartaCore::HyprlandRuntime::activeWorkspaceId(targetMonitor));
    const auto targetWorkspace = KartaCore::HyprlandRuntime::workspaceById(targetWorkspaceId);
    if (!KartaLayoutInternal::focus_monitor_workspace(targetMonitor,
                                                       targetWorkspace,
                                                       targetWorkspaceId,
                                                       true,
                                                       "dispatch_focusmonitor",
                                                       true)) {
        spdlog::warn("dispatch_focusmonitor: failed direction={} target_monitor={} workspace={}",
                     KartaCore::direction_name(*direction),
                     targetMonitor->m_id,
                     targetWorkspaceId);
    }
}

// movewindow <dir>: reorder active window inside lane/stack.
// This is the top of the window-move path:
// keybind -> dispatcher parse -> active karta -> `KartaLayout::moveWindow`.
void dispatch_movewindow(const std::string& arg) {
    const auto direction = parsedDirectionArg(arg);
    if (!direction) {
        spdlog::warn("dispatch_movewindow: unsupported arg='{}'", arg);
        return;
    }

    const auto action = workspaceLayoutForAction();
    if (action) {
        spdlog::info("dispatch_movewindow: arg='{}' workspace={}", arg, action.workspace);
        action.layout->moveWindow(static_cast<int>(action.workspace), *direction);
        return;
    }

    spdlog::warn("dispatch_movewindow: no layout for arg='{}'", arg);
}

// setmode row|col: switch between row mode and column mode.
void dispatch_setmode(const std::string& arg) {
    withParsedModeArgOrWarn("dispatch_setmode", arg, [&](Mode mode) {
        if (const auto action = workspaceLayoutForAction())
            action.layout->setMode(static_cast<int>(action.workspace), mode);
    });
}

// togglefullscreen: expand the active karta window to the monitor bounds.
void dispatch_togglefullscreen(const std::string& arg) {
    (void)arg;
    if (const auto action = workspaceLayoutForAction()) {
        spdlog::info("dispatch_togglefullscreen: workspace={}", action.workspace);
        action.layout->toggleFullscreen(static_cast<int>(action.workspace));
    }
}

// Switch kartas directly via `KartaWorkspaceController` in desktop mode, or
// update the preview selection when Overview is already open.
void dispatch_switch_workspace(const std::string& arg) {
    const auto token = firstDispatchArg(arg);
    const auto direction = KartaCore::parse_direction_arg(token);
    const int number = token == "10" ? 10 :
        (token.size() == 1 && token[0] >= '1' && token[0] <= '9' ? token[0] - '0' : 0);
    if (direction && *direction != Direction::Left && *direction != Direction::Right &&
        *direction != Direction::Up && *direction != Direction::Down) {
        spdlog::warn("dispatch_switch_workspace: unsupported arg='{}'", arg);
        return;
    }
    if (!direction && number == 0) {
        spdlog::warn("dispatch_switch_workspace: unsupported arg='{}'", arg);
        return;
    }

    auto& overview = Overview::session();
    spdlog::info("dispatch_switch_workspace: arg='{}' overview={}", token, overview.active());
    if (overview.active()) {
        overview.markInputHandled();
        (void)(direction ? overview.moveKartaSelection(*direction) : overview.selectKartaNumber(number));
        return;
    }

    auto& controller = KartaLayoutState::workspaceController();
    (void)(direction ? controller.switchByDirection(*direction) : controller.switchByNumber(number));
}

void dispatch_move_window_to_monitor(const std::string& arg) {
    if (Overview::session().active())
        return;
    const auto direction = parsedDirectionArg(arg);
    if (!direction || !KartaLayoutInternal::direction_to_math(*direction))
        return;
    if (const auto action = workspaceLayoutForAction())
        action.layout->moveWindowToMonitor(static_cast<int>(action.workspace), *direction);
}

void dispatch_move_window_to_workspace(const std::string& arg) {
    if (Overview::session().active())
        return;
    const auto direction = parsedDirectionArg(arg);
    if (direction) {
        spdlog::info("dispatch_move_window_to_workspace: arg='{}'", arg);
        (void)KartaLayoutState::workspaceController().moveFocusedWindowToKarta(*direction);
    }
}

void dispatch_swap_window(const std::string& arg) {
    if (Overview::session().active())
        return;
    const auto direction = parsedDirectionArg(arg);
    if (!direction)
        return;
    if (const auto action = workspaceLayoutForAction()) {
        spdlog::info("dispatch_swapwindow: arg='{}' workspace={}", arg, action.workspace);
        action.layout->swapWindow(static_cast<int>(action.workspace), *direction);
    }
}

int lua_move_focus(lua_State* state) {
    return runLuaCallback("move_focus", state, dispatch_movefocus);
}

int lua_set_window_size(lua_State* state) {
    return runLuaCallback("set_window_size", state, dispatch_setwindowsize);
}

int lua_focus_monitor(lua_State* state) {
    return runLuaCallback("focus_monitor", state, dispatch_focusmonitor);
}

int lua_switch_workspace(lua_State* state) {
    return runLuaCallback("switch_workspace", state, dispatch_switch_workspace);
}

int lua_move_window(lua_State* state) {
    return runLuaCallback("move_window", state, dispatch_movewindow);
}

int lua_move_window_to_monitor(lua_State* state) {
    return runLuaCallback("move_window_to_monitor", state, dispatch_move_window_to_monitor);
}

int lua_move_window_to_workspace(lua_State* state) {
    return runLuaCallback("move_window_to_workspace", state, dispatch_move_window_to_workspace);
}

int lua_swap_window(lua_State* state) {
    return runLuaCallback("swap_window", state, dispatch_swap_window);
}

int lua_set_mode(lua_State* state) {
    return runLuaCallback("set_mode", state, dispatch_setmode);
}

int lua_toggle_fullscreen(lua_State* state) {
    return runLuaCallback("toggle_fullscreen", state, dispatch_togglefullscreen);
}

} // namespace

void registerLayoutLuaFunctions() {
    registerLuaFunction("set_window_size", lua_set_window_size);
    registerLuaFunction("move_focus", lua_move_focus);
    registerLuaFunction("focus_monitor", lua_focus_monitor);
    registerLuaFunction("switch_workspace", lua_switch_workspace);
    registerLuaFunction("move_window", lua_move_window);
    registerLuaFunction("move_window_to_monitor", lua_move_window_to_monitor);
    registerLuaFunction("move_window_to_workspace", lua_move_window_to_workspace);
    registerLuaFunction("swap_window", lua_swap_window);
    registerLuaFunction("set_mode", lua_set_mode);
    registerLuaFunction("toggle_fullscreen", lua_toggle_fullscreen);
}

} // namespace dispatchers::detail
