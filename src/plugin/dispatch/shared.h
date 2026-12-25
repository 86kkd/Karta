/**
 * @file plugin/dispatch/shared.h
 * @brief Shared internal declarations and small templates for dispatchers.
 */
#pragma once

#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <lua.hpp>
#include <spdlog/spdlog.h>

#include "core/types.h"

class KartaLayout;

namespace Overview {
class Session;
} // namespace Overview

namespace dispatchers::detail {

struct WorkspaceActionLayout {
    KartaLayout* layout = nullptr;
    WORKSPACEID  workspace = WORKSPACE_INVALID;

    explicit operator bool() const {
        return layout != nullptr && workspace != WORKSPACE_INVALID;
    }
};

inline bool isOverviewCancelArg(std::string_view arg) {
    return arg == "cancel" || arg == "abort" || arg == "close";
}

inline bool isOverviewAcceptArg(std::string_view arg) {
    return arg == "accept" || arg == "confirm" || arg == "enter";
}

PHLWORKSPACE             getWorkspaceForAction(const PHLMONITOR& monitor);
PHLWORKSPACE             workspaceForActionContext(WORKSPACEID* workspace);
KartaLayout*             layoutForAction(WORKSPACEID* workspace);
WorkspaceActionLayout    workspaceLayoutForAction();
std::string              firstDispatchArg(const std::string& arg);
std::optional<Direction> parsedDirectionArg(const std::string& arg);
std::optional<Mode>      parsedModeArg(const std::string& arg);
Overview::Session&       overviewSessionForDispatch();
void                     closeOverviewIfActive(bool acceptSelection);
std::string              luaStringArg(lua_State* state);
void                     registerLuaFunction(const char* name, PLUGIN_LUA_FN function);

template <typename Fn>
inline void withWorkspaceLayout(Fn&& fn) {
    const auto action = workspaceLayoutForAction();
    if (!action)
        return;

    fn(*action.layout, action.workspace);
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

void registerLayoutLuaFunctions();
void registerOverviewMarkLuaFunctions();
void registerSessionLuaFunctions();

} // namespace dispatchers::detail
