/**
 * @file plugin/dispatch/overview_mark_commands.cpp
 * @brief Overview and mark dispatcher entrypoints and registration.
 */
#include "plugin/dispatch/shared.h"

#include "core/core.h"
#include "layout/karta/internal.h"
#include "overview/session/session.h"

namespace dispatchers::detail {
namespace {

// toggleoverview: enter or accept the global logical overview session.
void dispatch_toggleoverview(const std::string& arg) {
    const auto action = firstDispatchArg(arg);

    if (isOverviewCancelArg(action)) {
        closeOverviewIfActive(false);
        return;
    }

    if (isOverviewAcceptArg(action)) {
        closeOverviewIfActive(true);
        return;
    }

    auto& overview = Overview::session();
    if (overview.active()) {
        overview.markInputHandled();
        overview.close(true);
        return;
    }

    overview.open();
    if (overview.active())
        overview.markInputHandled();
}

// canceloverview: leave the global overview session without accepting.
void dispatch_canceloverview(const std::string& arg) {
    (void)arg;
    closeOverviewIfActive(false);
}

// marksadd <name>: save focused window under a named mark.
void dispatch_marksadd(const std::string& arg) {
    if (arg.empty()) {
        spdlog::warn("dispatch_marksadd: empty mark name");
        return;
    }

    withWorkspaceLayout([&](KartaLayout& layout, WORKSPACEID workspace) {
        (void)workspace;
        const auto candidate = layout.getNextCandidate(nullptr);
        if (const auto window = candidate ? candidate->window() : nullptr)
            KartaCore::marksRegistry().add(window, arg);
    });
}

// marksdelete <name>: remove a stored mark entry by name.
void dispatch_marksdelete(const std::string& arg) {
    KartaCore::marksRegistry().del(arg);
}

// marksvisit <name>: focus and activate the marked window if present.
void dispatch_marksvisit(const std::string& arg) {
    if (arg.empty())
        return;

    const auto window = KartaCore::marksRegistry().visit(arg);
    if (!window)
        return;

    if (Overview::sessionSlot().hasInstance() && Overview::session().active()) {
        Overview::session().markInputHandled();
        Overview::session().dismiss();
    }
    (void)KartaLayoutInternal::switch_to_window(window, false);
}

// marksreset: clear all marks.
void dispatch_marksreset(const std::string& arg) {
    (void)arg;
    KartaCore::marksRegistry().reset();
}

int lua_toggle_overview(lua_State* state) {
    return runLuaCallback("toggle_overview", state, dispatch_toggleoverview);
}

int lua_cancel_overview(lua_State* state) {
    return runLuaCallback("cancel_overview", state, dispatch_canceloverview);
}

int lua_marks_add(lua_State* state) {
    return runLuaCallback("marks_add", state, dispatch_marksadd);
}

int lua_marks_delete(lua_State* state) {
    return runLuaCallback("marks_delete", state, dispatch_marksdelete);
}

int lua_marks_visit(lua_State* state) {
    return runLuaCallback("marks_visit", state, dispatch_marksvisit);
}

int lua_marks_reset(lua_State* state) {
    return runLuaCallback("marks_reset", state, dispatch_marksreset);
}

} // namespace

void registerOverviewMarkLuaFunctions() {
    registerLuaFunction("toggle_overview", lua_toggle_overview);
    registerLuaFunction("cancel_overview", lua_cancel_overview);
    registerLuaFunction("marks_add", lua_marks_add);
    registerLuaFunction("marks_delete", lua_marks_delete);
    registerLuaFunction("marks_visit", lua_marks_visit);
    registerLuaFunction("marks_reset", lua_marks_reset);
}

} // namespace dispatchers::detail
