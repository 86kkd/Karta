/**
 * @file plugin/dispatch/shared.h
 * @brief Shared internal helpers for dispatcher registration and argument parsing.
 */
#pragma once

#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/includes.hpp>
#include <hyprland/src/layout/algorithm/Algorithm.hpp>
#include <hyprland/src/layout/space/Space.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprutils/string/VarList.hpp>
#include <lua.hpp>
#include <spdlog/spdlog.h>

#include "core/direction.h"
#include "core/hyprland_runtime.h"
#include "layout/karta/internal.h"
#include "layout/karta/layout.h"
#include "overview/session/session.h"

extern HANDLE PHANDLE;

namespace dispatchers::detail {

struct WorkspaceActionLayout {
    KartaLayout* layout = nullptr;
    int           workspace = -1;

    explicit operator bool() const {
        return layout != nullptr && workspace != -1;
    }
};

inline bool isOverviewCancelArg(std::string_view arg) {
    return arg == "cancel" || arg == "abort" || arg == "close";
}

inline bool isOverviewAcceptArg(std::string_view arg) {
    return arg == "accept" || arg == "confirm" || arg == "enter";
}

inline PHLWORKSPACE getWorkspaceForAction(PHLMONITOR monitor) {
    if (!monitor)
        return nullptr;

    const auto specialWorkspaceId = KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor);
    if (const auto specialWorkspace = KartaCore::HyprlandRuntime::workspaceById(specialWorkspaceId))
        return specialWorkspace;

    const auto activeWorkspaceId = KartaCore::HyprlandRuntime::activeWorkspaceId(monitor);
    if (activeWorkspaceId == WORKSPACE_INVALID)
        return nullptr;

    return KartaCore::HyprlandRuntime::workspaceById(activeWorkspaceId);
}

inline PHLWORKSPACE workspaceForActionContext(int* workspace) {
    if (Overview::session().active()) {
        spdlog::debug("layout_for_action: ignored while global overview is active");
        if (workspace)
            *workspace = -1;
        return nullptr;
    }

    PHLMONITOR monitor = KartaCore::HyprlandRuntime::monitorForKeyboardAction();
    if (!monitor) {
        spdlog::warn("layout_for_action: no focused monitor or cursor monitor");
        if (workspace)
            *workspace = -1;
        return nullptr;
    }

    const auto specialWorkspaceId = KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor);
    const auto activeWorkspaceId = KartaCore::HyprlandRuntime::activeWorkspaceId(monitor);
    const auto specialWorkspace = KartaCore::HyprlandRuntime::workspaceById(specialWorkspaceId);
    const auto selectedWorkspace = getWorkspaceForAction(monitor);
    const auto workspaceId = selectedWorkspace ? KartaCore::HyprlandRuntime::workspaceId(selectedWorkspace) : WORKSPACE_INVALID;

    if (!selectedWorkspace || KartaCore::HyprlandRuntime::workspaceHasFullscreen(selectedWorkspace)) {
        spdlog::debug("layout_for_action: rejected chosen_ws={} special_ws={} active_ws={} special_exists={} exists={} fullscreen={}",
                      workspaceId,
                      specialWorkspaceId,
                      activeWorkspaceId,
                      specialWorkspace != nullptr,
                      selectedWorkspace != nullptr,
                      KartaCore::HyprlandRuntime::workspaceHasFullscreen(selectedWorkspace));
        if (workspace)
            *workspace = -1;
        return nullptr;
    }

    spdlog::debug("layout_for_action: selected chosen_ws={} special_ws={} active_ws={} special_exists={}",
                  workspaceId,
                  specialWorkspaceId,
                  activeWorkspaceId,
                  specialWorkspace != nullptr);
    if (workspace)
        *workspace = workspaceId;

    return selectedWorkspace;
}

inline KartaLayout* layoutForAction(int* workspace) {
    const auto selectedWorkspace = workspaceForActionContext(workspace);
    if (!selectedWorkspace || !selectedWorkspace->space())
        return nullptr;

    const auto algorithm = selectedWorkspace->space()->algorithm();
    if (!algorithm || !algorithm->tiledAlgo())
        return nullptr;

    auto* layout = dynamic_cast<KartaLayout*>(algorithm->tiledAlgo().get());
    if (layout)
        layout->prepareForActionContext();
    return layout;
}

inline WorkspaceActionLayout workspaceLayoutForAction() {
    WorkspaceActionLayout action;
    action.layout = layoutForAction(&action.workspace);
    return action;
}

template <typename Fn>
inline void withWorkspaceLayout(Fn&& fn) {
    const auto action = workspaceLayoutForAction();
    if (!action)
        return;

    fn(*action.layout, action.workspace);
}

inline std::string firstDispatchArg(const std::string& arg) {
    auto args = Hyprutils::String::CVarList(arg);
    return args[0];
}

inline std::optional<Direction> parsedDirectionArg(const std::string& arg) {
    return KartaCore::parse_direction_arg(firstDispatchArg(arg));
}

inline std::optional<Mode> parsedModeArg(const std::string& arg) {
    return KartaCore::parse_mode_arg(firstDispatchArg(arg));
}

template <typename Fn>
inline void withParsedModeArgOrWarn(const char* dispatcher, const std::string& arg, Fn&& fn) {
    const auto mode = parsedModeArg(arg);
    if (!mode) {
        spdlog::warn("{}: unsupported arg='{}'", dispatcher, arg);
        return;
    }

    fn(*mode);
}

inline Overview::Session& overviewSessionForDispatch() {
    auto& overview = Overview::session();
    overview.markInputHandled();
    return overview;
}

inline void closeOverviewIfActive(bool acceptSelection) {
    auto& overview = Overview::session();
    if (!overview.active())
        return;
    overview.markInputHandled();
    overview.close(acceptSelection);
}

inline std::string luaStringArg(lua_State* state) {
    if (!state || lua_gettop(state) < 1 || !lua_isstring(state, 1))
        return {};

    size_t length = 0;
    const char* value = lua_tolstring(state, 1, &length);
    return value ? std::string(value, length) : std::string();
}

template <typename Fn>
inline int runLuaCallback(const char* name, lua_State* state, Fn&& fn) {
    try {
        std::forward<Fn>(fn)(luaStringArg(state));
    } catch (const std::exception& e) {
        spdlog::error("hl.plugin.karta.{}: uncaught exception: {}", name, e.what());
    } catch (...) {
        spdlog::error("hl.plugin.karta.{}: uncaught unknown exception", name);
    }
    return 0;
}

inline void registerLuaFunction(const char* name, PLUGIN_LUA_FN function) {
    if (!HyprlandAPI::addLuaFunction(PHANDLE, "karta", name, function))
        spdlog::warn("failed to register Lua function hl.plugin.karta.{}", name);
}

void registerLayoutLuaFunctions();
void registerOverviewMarkLuaFunctions();

} // namespace dispatchers::detail
