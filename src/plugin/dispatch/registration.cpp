/**
 * @file plugin/dispatch/registration.cpp
 * @brief Dispatcher bootstrap and shared non-template dispatcher helpers.
 */
#include "plugin/dispatch/registration.h"
#include "plugin/dispatch/shared.h"

#include <hyprland/src/layout/algorithm/Algorithm.hpp>
#include <hyprland/src/layout/space/Space.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprutils/string/VarList.hpp>

#include "core/direction.h"
#include "core/hyprland_runtime.h"
#include "layout/karta/layout.h"
#include "overview/session/session.h"

extern HANDLE PHANDLE;

namespace dispatchers::detail {

PHLWORKSPACE getWorkspaceForAction(const PHLMONITOR& monitor) {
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

PHLWORKSPACE workspaceForActionContext(WORKSPACEID* workspace) {
    if (Overview::session().active()) {
        spdlog::debug("layout_for_action: ignored while global overview is active");
        if (workspace)
            *workspace = WORKSPACE_INVALID;
        return nullptr;
    }

    const PHLMONITOR monitor = KartaCore::HyprlandRuntime::monitorForKeyboardAction();
    if (!monitor) {
        spdlog::warn("layout_for_action: no focused monitor or cursor monitor");
        if (workspace)
            *workspace = WORKSPACE_INVALID;
        return nullptr;
    }

    const auto specialWorkspaceId = KartaCore::HyprlandRuntime::activeSpecialWorkspaceId(monitor);
    const auto activeWorkspaceId = KartaCore::HyprlandRuntime::activeWorkspaceId(monitor);
    const auto specialWorkspace = KartaCore::HyprlandRuntime::workspaceById(specialWorkspaceId);
    auto selectedWorkspace = getWorkspaceForAction(monitor);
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
            *workspace = WORKSPACE_INVALID;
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

KartaLayout* layoutForAction(WORKSPACEID* workspace) {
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

WorkspaceActionLayout workspaceLayoutForAction() {
    WorkspaceActionLayout action;
    action.layout = layoutForAction(&action.workspace);
    return action;
}

std::string firstDispatchArg(const std::string& arg) {
    auto args = Hyprutils::String::CVarList(arg);
    return args[0];
}

std::optional<Direction> parsedDirectionArg(const std::string& arg) {
    return KartaCore::parse_direction_arg(firstDispatchArg(arg));
}

std::optional<Mode> parsedModeArg(const std::string& arg) {
    return KartaCore::parse_mode_arg(firstDispatchArg(arg));
}

Overview::Session& overviewSessionForDispatch() {
    auto& overview = Overview::session();
    overview.markInputHandled();
    return overview;
}

void closeOverviewIfActive(bool acceptSelection) {
    auto& overview = Overview::session();
    if (!overview.active())
        return;
    overview.markInputHandled();
    overview.close(acceptSelection);
}

std::string luaStringArg(lua_State* state) {
    if (!state || lua_gettop(state) < 1 || !lua_isstring(state, 1))
        return {};

    size_t length = 0;
    const char* value = lua_tolstring(state, 1, &length);
    return value ? std::string(value, length) : std::string();
}

void registerLuaFunction(const char* name, PLUGIN_LUA_FN function) {
    if (!HyprlandAPI::addLuaFunction(PHANDLE, "karta", name, function))
        spdlog::warn("failed to register Lua function hl.plugin.karta.{}", name);
}

} // namespace dispatchers::detail

void dispatchers::addLuaFunctions() {
    detail::registerLayoutLuaFunctions();
    detail::registerOverviewMarkLuaFunctions();
    detail::registerSessionLuaFunctions();
}
