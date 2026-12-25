/**
 * @file plugin/dispatch/session_commands.cpp
 * @brief Lua command entrypoints for cross-reboot Karta session save/restore.
 */
#include "plugin/dispatch/shared.h"

#include <lua.hpp>

#include "layout/karta/session_controller.h"

namespace dispatchers::detail {
namespace {

int lua_export_session(lua_State* state) {
    bool ok = false;
    try {
        const auto path = luaStringArg(state);
        ok = !path.empty() && KartaLayoutState::sessionController().exportSession(path);
    } catch (const std::exception& e) {
        spdlog::error("hl.plugin.karta.export_session: uncaught exception: {}", e.what());
    } catch (...) {
        spdlog::error("hl.plugin.karta.export_session: uncaught unknown exception");
    }
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int lua_begin_session_restore(lua_State* state) {
    bool ok = false;
    try {
        const auto path = luaStringArg(state);
        ok = !path.empty() && KartaLayoutState::sessionController().beginRestore(path);
    } catch (const std::exception& e) {
        spdlog::error("hl.plugin.karta.begin_session_restore: uncaught exception: {}", e.what());
    } catch (...) {
        spdlog::error("hl.plugin.karta.begin_session_restore: uncaught unknown exception");
    }
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int lua_finish_session_restore(lua_State* state) {
    bool ok = false;
    try {
        ok = KartaLayoutState::sessionController().finishRestore();
    } catch (const std::exception& e) {
        spdlog::error("hl.plugin.karta.finish_session_restore: uncaught exception: {}", e.what());
    } catch (...) {
        spdlog::error("hl.plugin.karta.finish_session_restore: uncaught unknown exception");
    }
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int lua_cancel_session_restore(lua_State* state) {
    try {
        KartaLayoutState::sessionController().cancelRestore();
    } catch (const std::exception& e) {
        spdlog::error("hl.plugin.karta.cancel_session_restore: uncaught exception: {}", e.what());
    } catch (...) {
        spdlog::error("hl.plugin.karta.cancel_session_restore: uncaught unknown exception");
    }
    lua_pushboolean(state, 1);
    return 1;
}

int lua_session_restore_status(lua_State* state) {
    std::string summary;
    try {
        const auto outPath = luaStringArg(state);
        auto& controller = KartaLayoutState::sessionController();
        if (!outPath.empty())
            (void)controller.writeStatusJson(outPath);
        summary = controller.statusSummary();
    } catch (const std::exception& e) {
        spdlog::error("hl.plugin.karta.session_restore_status: uncaught exception: {}", e.what());
    } catch (...) {
        spdlog::error("hl.plugin.karta.session_restore_status: uncaught unknown exception");
    }
    lua_pushlstring(state, summary.data(), summary.size());
    return 1;
}

} // namespace

void registerSessionLuaFunctions() {
    registerLuaFunction("export_session", lua_export_session);
    registerLuaFunction("begin_session_restore", lua_begin_session_restore);
    registerLuaFunction("finish_session_restore", lua_finish_session_restore);
    registerLuaFunction("cancel_session_restore", lua_cancel_session_restore);
    registerLuaFunction("session_restore_status", lua_session_restore_status);
}

} // namespace dispatchers::detail
