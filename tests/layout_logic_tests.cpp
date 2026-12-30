#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/layout_math.h"
#include "core/layout_profile.h"
#include "layout/karta/dispatch_runtime.h"
#include "layout/karta/handoff_state.h"
#include "layout/karta/repository_io.h"
#include "layout/karta/workspace_controller_logic.h"

#include "test_suite.h"
#include "test_support.h"

namespace {

constexpr WORKSPACEID INVALID_WORKSPACE_ID = static_cast<WORKSPACEID>(-1);
constexpr MONITORID INVALID_MONITOR_ID = static_cast<MONITORID>(-1);

template <typename T>
SP<T> make_opaque_handle() {
    return reinterpretPointerCast<T>(makeShared<int>(0));
}

struct FakeDispatcherRuntime final : KartaLayoutInternal::DispatcherRuntime {
    bool focusMonitorActionSucceeds = true;
    bool focusWindowActionSucceeds = true;
    bool changeWorkspaceActionSucceeds = true;
    bool moveFocusActionSucceeds = true;
    bool moveWindowActionSucceeds = true;
    mutable std::vector<std::string> actions;
    mutable std::vector<PHLMONITOR> focusedMonitorCalls;
    mutable std::vector<PHLWINDOW> focusedWindowCalls;
    mutable std::vector<std::string> changedWorkspaceSelectors;
    mutable std::vector<Direction> moveFocusDirections;
    mutable std::vector<Direction> moveWindowDirections;
    mutable PHLMONITOR focusedMonitor = nullptr;
    bool directWorkspaceActivationSucceeds = true;
    bool workspaceDispatchActivatesWorkspace = true;
    bool focusWindowDispatchActivatesWindow = true;
    int  focusMonitorSuccessOnAttempt = 1;
    mutable int focusMonitorAttempts = 0;
    PHLMONITOR workspaceDispatchRedirectsMonitor = nullptr;

    struct MonitorState {
        std::string name;
        WORKSPACEID activeWorkspaceId = INVALID_WORKSPACE_ID;
        WORKSPACEID activeSpecialWorkspaceId = INVALID_WORKSPACE_ID;
        mutable bool warpCursorCalled = false;
    };

    struct WorkspaceState {
        WORKSPACEID id = INVALID_WORKSPACE_ID;
        std::string selector;
        bool special = false;
        PHLMONITOR boundMonitor = nullptr;
    };

    struct WindowState {
        MONITORID monitorId = INVALID_MONITOR_ID;
        WORKSPACEID workspaceId = INVALID_WORKSPACE_ID;
        bool active = false;
        mutable bool warpCursorCalled = false;
    };

    mutable std::unordered_map<const void*, MonitorState> monitors;
    mutable std::unordered_map<const void*, WorkspaceState> workspaces;
    mutable std::unordered_map<const void*, WindowState> windows;
    std::unordered_map<int, PHLMONITOR> monitorsById;
    std::unordered_map<std::string, PHLWORKSPACE> workspacesBySelector;

    bool focusMonitor(const PHLMONITOR& monitor) const override {
        if (!monitor || !focusMonitorActionSucceeds)
            return false;

        actions.emplace_back("focusMonitor");
        focusedMonitorCalls.push_back(monitor);
        ++focusMonitorAttempts;
        if (focusMonitorSuccessOnAttempt > 0 &&
            focusMonitorAttempts >= focusMonitorSuccessOnAttempt)
            focusedMonitor = monitor;
        return true;
    }

    bool focusWindow(const PHLWINDOW& window) const override {
        if (!window || !focusWindowActionSucceeds)
            return false;

        actions.emplace_back("focusWindow");
        focusedWindowCalls.push_back(window);
        if (focusWindowDispatchActivatesWindow) {
            const auto it = windows.find(window.get());
            if (it != windows.end()) {
                it->second.active = true;
                const auto monitorIt = monitorsById.find(it->second.monitorId);
                if (monitorIt != monitorsById.end())
                    focusedMonitor = monitorIt->second;
            }
        }
        return true;
    }

    bool changeWorkspace(std::string_view selector) const override {
        if (selector.empty() || !changeWorkspaceActionSucceeds)
            return false;

        actions.emplace_back("changeWorkspace");
        changedWorkspaceSelectors.emplace_back(selector);
        if (workspaceDispatchRedirectsMonitor) {
            focusedMonitor = workspaceDispatchRedirectsMonitor;
            return true;
        }
        if (focusedMonitor && workspaceDispatchActivatesWorkspace) {
            const auto workspaceIt = workspacesBySelector.find(std::string(selector));
            if (workspaceIt != workspacesBySelector.end()) {
                const auto stateIt = workspaces.find(workspaceIt->second.get());
                if (stateIt != workspaces.end()) {
                    auto &monitorState = monitors[focusedMonitor.get()];
                    if (stateIt->second.special)
                        monitorState.activeSpecialWorkspaceId = stateIt->second.id;
                    else
                        monitorState.activeWorkspaceId = stateIt->second.id;
                }
            } else {
                auto &monitorState = monitors[focusedMonitor.get()];
                monitorState.activeWorkspaceId = std::stoll(std::string(selector));
            }
        }
        return true;
    }

    bool moveFocusBuiltin(Direction direction) const override {
        if (!moveFocusActionSucceeds)
            return false;

        actions.emplace_back("moveFocusBuiltin");
        moveFocusDirections.push_back(direction);
        return true;
    }

    bool moveWindowBuiltin(Direction direction) const override {
        if (!moveWindowActionSucceeds)
            return false;

        actions.emplace_back("moveWindowBuiltin");
        moveWindowDirections.push_back(direction);
        return true;
    }

    PHLMONITOR getMonitorFromID(int monitorId) const override {
        const auto it = monitorsById.find(monitorId);
        return it == monitorsById.end() ? nullptr : it->second;
    }

    PHLMONITOR getFocusedMonitor() const override {
        return focusedMonitor;
    }

    bool isWindowActive(const PHLWINDOW& window) const override {
        const auto it = windows.find(window.get());
        return it != windows.end() && it->second.active;
    }

    std::string monitorName(const PHLMONITOR& monitor) const override {
        const auto it = monitors.find(monitor.get());
        return it == monitors.end() ? std::string() : it->second.name;
    }

    WORKSPACEID workspaceID(const PHLWORKSPACE& workspace) const override {
        const auto it = workspaces.find(workspace.get());
        return it == workspaces.end() ? INVALID_WORKSPACE_ID : it->second.id;
    }

    bool isWorkspaceSpecial(const PHLWORKSPACE& workspace) const override {
        const auto it = workspaces.find(workspace.get());
        return it != workspaces.end() && it->second.special;
    }

    std::string workspaceSelector(const PHLWORKSPACE& workspace) const override {
        const auto it = workspaces.find(workspace.get());
        return it == workspaces.end() ? std::string() : it->second.selector;
    }

    bool activateMonitorWorkspaceDirectly(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const override {
        if (!monitor || !directWorkspaceActivationSucceeds)
            return false;

        auto &monitorState = monitors[monitor.get()];
        if (workspace) {
            const auto &workspaceState = workspaces[workspace.get()];
            if (workspaceState.special)
                monitorState.activeSpecialWorkspaceId = workspaceState.id;
            else
                monitorState.activeWorkspaceId = workspaceState.id;
        } else if (fallbackWorkspaceId != INVALID_WORKSPACE_ID) {
            monitorState.activeWorkspaceId = fallbackWorkspaceId;
        }

        return isWorkspaceActiveOnMonitor(monitor, workspace, fallbackWorkspaceId);
    }

    bool isWorkspaceActiveOnMonitor(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const override {
        const auto it = monitors.find(monitor.get());
        if (it == monitors.end())
            return false;

        if (workspace) {
            const auto workspaceIt = workspaces.find(workspace.get());
            if (workspaceIt == workspaces.end())
                return false;

            return workspaceIt->second.special
                ? it->second.activeSpecialWorkspaceId == workspaceIt->second.id
                : it->second.activeWorkspaceId == workspaceIt->second.id;
        }

        if (fallbackWorkspaceId != INVALID_WORKSPACE_ID)
            return it->second.activeWorkspaceId == fallbackWorkspaceId;

        return true;
    }

    bool isWorkspaceBoundToOtherMonitor(const PHLMONITOR& monitor, const PHLWORKSPACE& workspace, WORKSPACEID fallbackWorkspaceId) const override {
        if (!monitor)
            return false;
        if (workspace) {
            const auto it = workspaces.find(workspace.get());
            return it != workspaces.end() && !it->second.special &&
                   it->second.boundMonitor && it->second.boundMonitor != monitor;
        }
        if (fallbackWorkspaceId != INVALID_WORKSPACE_ID) {
            for (const auto &[_, wsState] : workspaces) {
                if (wsState.id == fallbackWorkspaceId && !wsState.special &&
                    wsState.boundMonitor && wsState.boundMonitor != monitor)
                    return true;
            }
        }
        return false;
    }

    MONITORID windowMonitorID(const PHLWINDOW& window) const override {
        const auto it = windows.find(window.get());
        return it == windows.end() ? INVALID_MONITOR_ID : it->second.monitorId;
    }

    WORKSPACEID windowWorkspaceID(const PHLWINDOW& window) const override {
        const auto it = windows.find(window.get());
        return it == windows.end() ? INVALID_WORKSPACE_ID : it->second.workspaceId;
    }

    void warpCursorToWindow(const PHLWINDOW& window) const override {
        auto &state = windows[window.get()];
        state.warpCursorCalled = true;
    }

    void warpCursorToMonitor(const PHLMONITOR& monitor) const override {
        auto &state = monitors[monitor.get()];
        state.warpCursorCalled = true;
    }

    PHLMONITOR addMonitor(int id, std::string name, WORKSPACEID activeWorkspaceId = INVALID_WORKSPACE_ID) {
        auto monitor = make_opaque_handle<Monitor::CMonitor>();
        monitors.emplace(monitor.get(), MonitorState{std::move(name), activeWorkspaceId, INVALID_WORKSPACE_ID});
        monitorsById.emplace(id, monitor);
        return monitor;
    }

    PHLWORKSPACE addWorkspace(WORKSPACEID id, std::string selector, bool special = false, PHLMONITOR boundMonitor = nullptr) {
        auto workspace = make_opaque_handle<Workspace::CHLWorkspace>();
        workspaces.emplace(workspace.get(), WorkspaceState{id, std::move(selector), special, std::move(boundMonitor)});
        workspacesBySelector.emplace(workspaces[workspace.get()].selector, workspace);
        return workspace;
    }

    PHLWINDOW addWindow(MONITORID monitorId, WORKSPACEID workspaceId, bool active = false) {
        auto window = make_opaque_handle<Desktop::View::CWindow>();
        windows.emplace(window.get(), WindowState{monitorId, workspaceId, active, false});
        return window;
    }
};

void test_handoff_state() {
    HandoffState state;

    expect_true(!state.isWorkspaceFocusSyncSuppressed(),
                "handoff state starts with workspace focus sync enabled");
    expect_eq(state.activeLaneSyncPolicy(), ActiveLaneSyncPolicy::WorkspaceFocus,
              "handoff state defaults to workspace focus sync");
    expect_true(!state.shouldIgnoreFocusChange(0x10),
                "handoff state does not ignore focus changes outside suppression scope");

    {
        const auto scope = state.suppressWorkspaceFocusSync(0x10);
        expect_true(state.isWorkspaceFocusSyncSuppressed(),
                    "scoped suppression disables workspace focus sync while active");
        expect_eq(state.activeLaneSyncPolicy(), ActiveLaneSyncPolicy::None,
                  "active lane sync policy is None inside suppression scope");
        expect_true(!state.shouldIgnoreFocusChange(0x10),
                    "suppression scope allows focus change matching expected window");
        expect_true(state.shouldIgnoreFocusChange(0x20),
                    "suppression scope ignores intermediate focus change for other windows");

        {
            const auto innerScope = state.suppressWorkspaceFocusSync(0x20);
            expect_true(!state.shouldIgnoreFocusChange(0x20),
                        "nested suppression scope updates expected target window");
            expect_true(state.shouldIgnoreFocusChange(0x10),
                        "nested suppression scope ignores outer expected window while inner is active");
        }

        expect_true(state.isWorkspaceFocusSyncSuppressed(),
                    "exiting nested suppression scope preserves outer suppression");
        expect_true(!state.shouldIgnoreFocusChange(0x10),
                    "exiting nested suppression scope restores outer expected target window");
        expect_true(state.shouldIgnoreFocusChange(0x20),
                    "exiting nested suppression scope resumes ignoring unrelated windows");
    }

    expect_true(!state.isWorkspaceFocusSyncSuppressed(),
                "suppression clears automatically when scope exits and never leaks");
    expect_eq(state.activeLaneSyncPolicy(), ActiveLaneSyncPolicy::WorkspaceFocus,
              "active lane sync policy returns to WorkspaceFocus after scope exit");
    expect_true(!state.shouldIgnoreFocusChange(0x20),
                "focus changes are no longer ignored after scope exit");

    {
        auto moved = state.suppressWorkspaceFocusSync();
        auto target = std::move(moved);
        expect_true(state.isWorkspaceFocusSyncSuppressed(),
                    "moving suppression guard keeps suppression active");
        expect_true(state.shouldIgnoreFocusChange(0x10),
                    "zero expected key suppresses all intermediate focus changes");
        target.release();
        expect_true(!state.isWorkspaceFocusSyncSuppressed(),
                    "explicit release clears suppression immediately");
    }
    expect_true(!state.isWorkspaceFocusSyncSuppressed(),
                "destroying moved/released suppression guard does not underflow");

    state.rememberManualCrossMonitorInsertion(0x42);
    expect_true(state.hasPendingManualCrossMonitorInsertion(0x42),
                "handoff state tracks manual cross-monitor insertion keys");
    state.forgetManualCrossMonitorInsertion(0x42);
    expect_true(!state.hasPendingManualCrossMonitorInsertion(0x42),
                "handoff state clears manual cross-monitor insertion keys");

    {
        const auto scope = state.suppressWorkspaceFocusSync(0x55);
        state.rememberManualCrossMonitorInsertion(0x99);
        state.reset();
        expect_true(!state.isWorkspaceFocusSyncSuppressed(),
                    "handoff state reset clears active suppression");
        expect_eq(state.activeLaneSyncPolicy(), ActiveLaneSyncPolicy::WorkspaceFocus,
                  "handoff state reset restores default sync policy");
        expect_true(!state.hasPendingManualCrossMonitorInsertion(0x99),
                    "handoff state reset clears pending insertion keys");
    }
    expect_true(!state.isWorkspaceFocusSyncSuppressed(),
                "scope exit after reset does not corrupt suppression depth");
}

void test_repository_io() {
    namespace fs = std::filesystem;
    using namespace KartaLayoutState::RepositoryIO;

    std::ostringstream okStream;
    expect_true(write_all_checked(okStream, "hello\nworld\n"),
                "write_all_checked succeeds on healthy stream");
    expect_eq(okStream.str(), std::string("hello\nworld\n"),
              "write_all_checked writes exact content");

    std::ostringstream failedStream;
    failedStream.setstate(std::ios::badbit);
    expect_true(!write_all_checked(failedStream, "payload"),
                "write_all_checked rejects failed output streams");

    const fs::path tempRoot = fs::temp_directory_path() /
                              ("karta_repo_io_test_" + std::to_string(static_cast<long long>(::getpid())));
    struct Cleanup {
        fs::path root;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(root, ec);
        }
    } cleanup{tempRoot};

    std::error_code ec;
    fs::remove_all(tempRoot, ec);

    const fs::path stateFile = tempRoot / "nested" / "karta.state";
    const auto readAll = [](const fs::path& p) {
        std::ifstream in(p, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };

    expect_true(atomic_write_file(stateFile.string(), "v1-data\n", "repo_io_test"),
                "atomic_write_file creates parent directories and writes file");
    expect_eq(readAll(stateFile), std::string("v1-data\n"),
              "atomic_write_file persists expected initial content");
    expect_true(!fs::exists(stateFile.string() + ".tmp"),
                "atomic_write_file leaves no temporary file behind");

    expect_true(atomic_write_file(stateFile.string(), "v2-updated\n", "repo_io_test"),
                "atomic_write_file atomically replaces existing file");
    expect_eq(readAll(stateFile), std::string("v2-updated\n"),
              "atomic_write_file updates file content");

    // Simulate temp file open failure by placing a directory at path + ".tmp".
    fs::create_directory(stateFile.string() + ".tmp", ec);
    expect_true(!atomic_write_file(stateFile.string(), "v3-should-not-write\n", "repo_io_test"),
                "atomic_write_file returns false when temp file cannot be opened");
    expect_eq(readAll(stateFile), std::string("v2-updated\n"),
              "existing state file remains intact after temp file open failure");
    fs::remove_all(stateFile.string() + ".tmp", ec);

    // Simulate rename failure by targeting an existing directory.
    const fs::path dirTarget = tempRoot / "dir_target";
    fs::create_directories(dirTarget, ec);
    expect_true(!atomic_write_file(dirTarget.string(), "cannot-replace-dir\n", "repo_io_test"),
                "atomic_write_file returns false when rename fails");
    expect_true(!fs::exists(dirTarget.string() + ".tmp"),
                "atomic_write_file unlinks temporary file on rename failure");
}

void test_route_logic() {
    using namespace KartaLayoutInternal;

    expect_true(!KartaCore::direction_moves_between_lanes(Mode::Row, Direction::Left),
                "row left stays inside the current lane");
    expect_true(KartaCore::direction_moves_between_lanes(Mode::Row, Direction::Up),
                "row up moves between lanes");
    expect_true(KartaCore::direction_inserts_before_current(Mode::Column, Direction::Left),
                "column left inserts before current lane");

    expect_true(should_mark_special_ephemeral_lane_for_restore(true, false, true, true),
                "hidden special workspace marks an empty ephemeral lane for restore");
    expect_true(!should_mark_special_ephemeral_lane_for_restore(true, true, true, true),
                "visible special workspace does not mark an empty ephemeral lane for restore");
    expect_true(!should_mark_special_ephemeral_lane_for_restore(true, false, true, false),
                "non-empty lane is not marked for restore when hiding special workspace");
    expect_true(should_restore_marked_special_ephemeral_lane(true, true, true, true, true),
                "reopened special workspace restores a marked empty ephemeral lane");
    expect_true(!should_restore_marked_special_ephemeral_lane(true, true, false, true, true),
                "visible special workspace does not restore without a pending hidden state");
}

void test_dispatch_logic() {
    using namespace KartaLayoutInternal;

    FakeDispatcherRuntime runtime;
    expect_true(!dispatch_builtin_movefocus(runtime, Direction::Begin),
                "builtin movefocus rejects non-cardinal Begin direction");
    expect_true(!dispatch_builtin_movefocus(runtime, Direction::End),
                "builtin movefocus rejects non-cardinal End direction");
    expect_true(runtime.moveFocusDirections.empty(),
                "rejected movefocus directions do not invoke runtime");

    expect_true(dispatch_builtin_movefocus(runtime, Direction::Left),
                "builtin movefocus forwards cardinal direction to typed runtime");
    expect_eq(runtime.moveFocusDirections.size(), std::size_t{1},
              "builtin movefocus records exactly one call");
    expect_eq(runtime.moveFocusDirections[0], Direction::Left,
              "builtin movefocus preserves typed Direction value");

    runtime.moveFocusActionSucceeds = false;
    expect_true(!dispatch_builtin_movefocus(runtime, Direction::Right),
                "builtin movefocus propagates runtime failure");
    expect_eq(runtime.moveFocusDirections.size(), std::size_t{1},
              "failed movefocus does not record a successful call");

    expect_true(!dispatch_builtin_movewindow(runtime, Direction::Begin),
                "builtin movewindow rejects non-cardinal Begin direction");
    expect_true(dispatch_builtin_movewindow(runtime, Direction::Down),
                "builtin movewindow forwards cardinal direction to typed runtime");
    expect_eq(runtime.moveWindowDirections.size(), std::size_t{1},
              "builtin movewindow records exactly one call");
    expect_eq(runtime.moveWindowDirections[0], Direction::Down,
              "builtin movewindow preserves typed Direction value");

    runtime.moveWindowActionSucceeds = false;
    expect_true(!dispatch_builtin_movewindow(runtime, Direction::Up),
                "builtin movewindow propagates runtime failure");
}

void test_focus_monitor_workspace_logic() {
    using namespace KartaLayoutInternal;

    FakeDispatcherRuntime runtime;

    const auto primaryMonitor = runtime.addMonitor(1, "HDMI-A-1", 1);
    const auto targetMonitor = runtime.addMonitor(2, "DP-1", 3);
    const auto targetWorkspace = runtime.addWorkspace(5, "5");
    runtime.focusedMonitor = primaryMonitor;

    expect_true(focus_monitor_workspace(runtime, targetMonitor, targetWorkspace, INVALID_WORKSPACE_ID, true, "layout_test"),
                "focus_monitor_workspace focuses target monitor and workspace");
    expect_eq(runtime.getFocusedMonitor(), targetMonitor,
              "focus_monitor_workspace updates focused monitor");
    expect_true(runtime.isWorkspaceActiveOnMonitor(targetMonitor, targetWorkspace, INVALID_WORKSPACE_ID),
                "focus_monitor_workspace leaves the requested workspace active");
    expect_eq(runtime.actions.size(), std::size_t{1},
              "successful direct switch only focuses the destination monitor");
    expect_eq(runtime.actions.front(), std::string("focusMonitor"),
              "successful direct switch does not replay workspace dispatch");
    expect_eq(runtime.focusedMonitorCalls.size(), std::size_t{1},
              "successful direct switch invokes focusMonitor once");
    expect_eq(runtime.focusedMonitorCalls.front(), targetMonitor,
              "focusMonitor receives the live target monitor handle directly");
    expect_true(!runtime.monitors[targetMonitor.get()].warpCursorCalled,
                "focus_monitor_workspace does not warp cursor when warp_cursor is false");

    runtime.focusedMonitor = primaryMonitor;
    expect_true(focus_monitor_workspace(runtime, targetMonitor, targetWorkspace, INVALID_WORKSPACE_ID, true, "layout_test", true),
                "focus_monitor_workspace focuses target monitor when warp_cursor is requested");
    expect_true(runtime.monitors[targetMonitor.get()].warpCursorCalled,
                "focus_monitor_workspace warps cursor to target monitor after successful focus");

    FakeDispatcherRuntime fallbackWarpRuntime;
    fallbackWarpRuntime.directWorkspaceActivationSucceeds = false;
    const auto fallbackSource = fallbackWarpRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto fallbackTarget = fallbackWarpRuntime.addMonitor(2, "DP-1", 3);
    const auto fallbackWorkspace = fallbackWarpRuntime.addWorkspace(6, "6");
    fallbackWarpRuntime.focusedMonitor = fallbackSource;

    expect_true(focus_monitor_workspace(fallbackWarpRuntime, fallbackTarget, fallbackWorkspace, INVALID_WORKSPACE_ID, true, "layout_test", true),
                "focus_monitor_workspace succeeds via fallback dispatch path");
    expect_true(fallbackWarpRuntime.monitors[fallbackTarget.get()].warpCursorCalled,
                "focus_monitor_workspace warps cursor on fallback dispatch path when requested");

    FakeDispatcherRuntime missingFocusRuntime;
    missingFocusRuntime.focusMonitorSuccessOnAttempt = 0;
    missingFocusRuntime.directWorkspaceActivationSucceeds = false;
    const auto sourceMonitor = missingFocusRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto otherMonitor = missingFocusRuntime.addMonitor(2, "DP-1", 2);
    const auto otherWorkspace = missingFocusRuntime.addWorkspace(7, "7");
    missingFocusRuntime.focusedMonitor = sourceMonitor;

    expect_true(!focus_monitor_workspace(missingFocusRuntime, otherMonitor, otherWorkspace, INVALID_WORKSPACE_ID, true, "layout_test", true),
                "focus_monitor_workspace fails when monitor focus never lands on the target");
    expect_true(!missingFocusRuntime.monitors[otherMonitor.get()].warpCursorCalled,
                "focus_monitor_workspace does not warp cursor when monitor focus fails");

    FakeDispatcherRuntime workspaceOnlyRuntime;
    const auto sourceMonitorForWindow = workspaceOnlyRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto targetMonitorForWindow = workspaceOnlyRuntime.addMonitor(2, "DP-1", 3);
    const auto targetWorkspaceForWindow = workspaceOnlyRuntime.addWorkspace(11, "11");
    workspaceOnlyRuntime.focusedMonitor = sourceMonitorForWindow;

    expect_true(focus_monitor_workspace(workspaceOnlyRuntime, targetMonitorForWindow, targetWorkspaceForWindow,
                                        INVALID_WORKSPACE_ID, false, "layout_test", true),
                "window handoff only requires the destination workspace to become active");
    expect_eq(workspaceOnlyRuntime.getFocusedMonitor(), sourceMonitorForWindow,
              "relaxed window handoff does not require focused monitor movement");
    expect_true(workspaceOnlyRuntime.isWorkspaceActiveOnMonitor(targetMonitorForWindow, targetWorkspaceForWindow, INVALID_WORKSPACE_ID),
                "relaxed window handoff still activates the destination workspace");
    expect_true(workspaceOnlyRuntime.actions.empty(),
                "background workspace activation never refocuses the outgoing workspace");
    expect_true(!workspaceOnlyRuntime.monitors[targetMonitorForWindow.get()].warpCursorCalled,
                "background workspace activation never warps cursor even if warp_cursor is set");

    FakeDispatcherRuntime missingWorkspaceRuntime;
    missingWorkspaceRuntime.directWorkspaceActivationSucceeds = false;
    missingWorkspaceRuntime.workspaceDispatchActivatesWorkspace = false;
    const auto priorMonitor = missingWorkspaceRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto workspaceMonitor = missingWorkspaceRuntime.addMonitor(2, "DP-1", 3);
    const auto workspace = missingWorkspaceRuntime.addWorkspace(9, "9");
    missingWorkspaceRuntime.focusedMonitor = priorMonitor;

    expect_true(!focus_monitor_workspace(missingWorkspaceRuntime, workspaceMonitor, workspace, INVALID_WORKSPACE_ID, true, "layout_test"),
                "focus_monitor_workspace fails when workspace activation never settles");

    // Pre-bound workspace on another monitor must fail fast with zero ping-pong dispatches.
    FakeDispatcherRuntime boundOtherMonitorRuntime;
    boundOtherMonitorRuntime.directWorkspaceActivationSucceeds = false;
    const auto boundMonitorA = boundOtherMonitorRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto boundMonitorB = boundOtherMonitorRuntime.addMonitor(2, "DP-1", 2);
    const auto wsBoundToA = boundOtherMonitorRuntime.addWorkspace(10, "10", false, boundMonitorA);
    boundOtherMonitorRuntime.focusedMonitor = boundMonitorA;

    expect_true(!focus_monitor_workspace(boundOtherMonitorRuntime, boundMonitorB, wsBoundToA, INVALID_WORKSPACE_ID, true, "layout_test"),
                "focus_monitor_workspace fails when target workspace is bound to another monitor");
    expect_eq(boundOtherMonitorRuntime.actions.size(), std::size_t{0},
              "focus_monitor_workspace emits zero dispatches when workspace is already bound to another monitor");

    // Dynamic redirect during workspace dispatch (e.g. workspace rule) must abort
    // after the first attempt instead of ping-ponging focus 3x.
    FakeDispatcherRuntime hijackRuntime;
    hijackRuntime.directWorkspaceActivationSucceeds = false;
    const auto hijackMonitorA = hijackRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto hijackMonitorB = hijackRuntime.addMonitor(2, "DP-1", 2);
    const auto hijackWorkspace = hijackRuntime.addWorkspace(12, "12");
    hijackRuntime.focusedMonitor = hijackMonitorA;
    hijackRuntime.workspaceDispatchRedirectsMonitor = hijackMonitorA;

    expect_true(!focus_monitor_workspace(hijackRuntime, hijackMonitorB, hijackWorkspace, INVALID_WORKSPACE_ID, true, "layout_test"),
                "focus_monitor_workspace fails when workspace dispatch hijacks monitor focus");
    expect_eq(hijackRuntime.actions.size(), std::size_t{2},
              "focus_monitor_workspace aborts after a single focusMonitor+changeWorkspace attempt instead of retrying 3x");

    // Transient focusMonitor failure on attempt 1 should still succeed on retry.
    FakeDispatcherRuntime retrySuccessRuntime;
    retrySuccessRuntime.directWorkspaceActivationSucceeds = false;
    retrySuccessRuntime.focusMonitorSuccessOnAttempt = 2;
    const auto retryMonitorA = retrySuccessRuntime.addMonitor(1, "HDMI-A-1", 1);
    const auto retryMonitorB = retrySuccessRuntime.addMonitor(2, "DP-1", 2);
    const auto retryWorkspace = retrySuccessRuntime.addWorkspace(14, "14");
    retrySuccessRuntime.focusedMonitor = retryMonitorA;

    expect_true(focus_monitor_workspace(retrySuccessRuntime, retryMonitorB, retryWorkspace, INVALID_WORKSPACE_ID, true, "layout_test"),
                "focus_monitor_workspace still recovers from transient first-attempt focusMonitor failure");
}

void test_switch_to_window_logic() {
    using namespace KartaLayoutInternal;

    FakeDispatcherRuntime runtime;

    const auto currentMonitor = runtime.addMonitor(1, "HDMI-A-1", 1);
    const auto targetMonitor = runtime.addMonitor(2, "DP-1", 2);
    const auto targetWindow = runtime.addWindow(2, 2, false);
    runtime.focusedMonitor = currentMonitor;

    expect_true(switch_to_window(runtime, targetWindow, true),
                "switch_to_window focuses the target window when runtime succeeds");
    expect_eq(runtime.getFocusedMonitor(), targetMonitor,
              "switch_to_window focuses the window's monitor first");
    expect_eq(runtime.focusedMonitorCalls.size(), std::size_t{1},
              "switch_to_window calls typed focusMonitor once");
    expect_eq(runtime.focusedMonitorCalls.front(), targetMonitor,
              "switch_to_window passes live monitor handle to focusMonitor");
    expect_eq(runtime.focusedWindowCalls.size(), std::size_t{1},
              "switch_to_window calls typed focusWindow once");
    expect_eq(runtime.focusedWindowCalls.front(), targetWindow,
              "switch_to_window passes live window handle to focusWindow");
    expect_true(runtime.isWindowActive(targetWindow),
                "switch_to_window leaves the requested window active");
    expect_true(runtime.windows[targetWindow.get()].warpCursorCalled,
                "switch_to_window warps the cursor after successful focus");

    FakeDispatcherRuntime failureRuntime;
    failureRuntime.focusWindowDispatchActivatesWindow = false;
    const auto source = failureRuntime.addMonitor(1, "HDMI-A-1", 1);
    failureRuntime.addMonitor(2, "DP-1", 2);
    const auto stuckWindow = failureRuntime.addWindow(2, 2, false);
    failureRuntime.focusedMonitor = source;

    expect_true(!switch_to_window(failureRuntime, stuckWindow, true),
                "switch_to_window reports failure when the target window never becomes active");
    expect_true(!failureRuntime.windows[stuckWindow.get()].warpCursorCalled,
                "switch_to_window does not warp the cursor on failed focus");
}

void test_workspace_controller_navigation_logic() {
    using namespace KartaLayoutState;

    const std::vector<KartaTileNode> grid = {
        {.kartaId = 0, .tileX = 0, .tileY = 0, .ephemeral = false},
        {.kartaId = 1, .tileX = 1, .tileY = 0, .ephemeral = false},
        {.kartaId = 2, .tileX = 1, .tileY = 1, .ephemeral = true},
    };

    const auto rightExisting = planDirectionalKartaMove(grid, 0, Direction::Right);
    expect_eq(static_cast<int>(rightExisting.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "directional karta move selects existing right neighbor");
    expect_eq(rightExisting.targetKartaId, 1, "directional move picks karta 1 to the right of karta 0");

    const auto leftCreate = planDirectionalKartaMove(grid, 0, Direction::Left);
    expect_eq(static_cast<int>(leftCreate.action), static_cast<int>(KartaNavigationAction::CreateSynthetic),
              "directional move from non-ephemeral edge creates synthetic karta");
    expect_eq(leftCreate.anchorKartaId, 0, "synthetic karta anchors on current karta");
    expect_eq(static_cast<int>(leftCreate.createDirection), static_cast<int>(Direction::Left),
              "synthetic karta keeps requested creation direction");

    const auto fromEphemeralEdge = planDirectionalKartaMove(grid, 2, Direction::Down);
    expect_eq(static_cast<int>(fromEphemeralEdge.action), static_cast<int>(KartaNavigationAction::None),
              "ephemeral karta cannot extend further into blank space");

    const auto fromEphemeralBack = planDirectionalKartaMove(grid, 2, Direction::Up);
    expect_eq(static_cast<int>(fromEphemeralBack.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "ephemeral karta can still navigate back to an existing neighbor");
    expect_eq(fromEphemeralBack.targetKartaId, 1, "up from karta 2 returns to karta 1");

    // Workspace lane semantics: horizontal moves stay on the current row and
    // create at row edges; vertical moves switch rows using each row's most
    // recently active karta (falling back to horizontally closest).
    const std::vector<KartaTileNode> laneRows = {
        {.kartaId = 3, .tileX = 0, .tileY = -1, .ephemeral = false, .lastActiveOrder = 5},
        {.kartaId = 1, .tileX = 0, .tileY = 0, .ephemeral = false, .lastActiveOrder = 1},
        {.kartaId = 2, .tileX = 1, .tileY = 0, .ephemeral = false, .lastActiveOrder = 4},
        {.kartaId = 4, .tileX = 0, .tileY = 1, .ephemeral = false, .lastActiveOrder = 2},
    };
    const auto topRowRight = planDirectionalKartaMove(laneRows, 3, Direction::Right);
    expect_eq(static_cast<int>(topRowRight.action), static_cast<int>(KartaNavigationAction::CreateSynthetic),
              "moving right from top row edge creates on the right instead of jumping diagonally to lower row");
    expect_eq(topRowRight.anchorKartaId, 3, "top row right creation anchors on karta 3");
    expect_eq(static_cast<int>(topRowRight.createDirection), static_cast<int>(Direction::Right),
              "top row right creation preserves Right direction");

    const auto topRowLeft = planDirectionalKartaMove(laneRows, 3, Direction::Left);
    expect_eq(static_cast<int>(topRowLeft.action), static_cast<int>(KartaNavigationAction::CreateSynthetic),
              "moving left from top row edge creates on the left");

    const auto topRowUp = planDirectionalKartaMove(laneRows, 3, Direction::Up);
    expect_eq(static_cast<int>(topRowUp.action), static_cast<int>(KartaNavigationAction::CreateSynthetic),
              "moving up from top-most row creates a new row above");

    const auto topRowDownRemembered = planDirectionalKartaMove(laneRows, 3, Direction::Down);
    expect_eq(static_cast<int>(topRowDownRemembered.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "moving down switches to adjacent row below");
    expect_eq(topRowDownRemembered.targetKartaId, 2,
              "moving down lands on the target row's most recently active karta");

    const auto midRightUp = planDirectionalKartaMove(laneRows, 2, Direction::Up);
    expect_eq(static_cast<int>(midRightUp.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "moving up from offset column switches to existing upper row");
    expect_eq(midRightUp.targetKartaId, 3, "moving up from karta 2 switches to upper row karta 3");

    const auto midRightDown = planDirectionalKartaMove(laneRows, 2, Direction::Down);
    expect_eq(static_cast<int>(midRightDown.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "moving down from offset column switches to existing lower row");
    expect_eq(midRightDown.targetKartaId, 4, "moving down from karta 2 switches to lower row karta 4");

    const auto midRightEdge = planDirectionalKartaMove(laneRows, 2, Direction::Right);
    expect_eq(static_cast<int>(midRightEdge.action), static_cast<int>(KartaNavigationAction::CreateSynthetic),
              "moving right from middle row right edge creates on the right");

    // Lane visual projection aligns every row's active karta on column 0.
    const auto findPos = [](const std::vector<KartaLanePosition>& positions, int id) -> KartaLanePosition {
        for (const auto& pos : positions) {
            if (pos.kartaId == id)
                return pos;
        }
        return {-1, -999, -999};
    };
    const auto alignedFromTop = projectLanePositions(laneRows, 3);
    expect_eq(findPos(alignedFromTop, 3).x, int64_t{0}, "anchor karta 3 sits on aligned column 0");
    expect_eq(findPos(alignedFromTop, 2).x, int64_t{0}, "lower row active karta 2 aligns directly below karta 3");
    expect_eq(findPos(alignedFromTop, 1).x, int64_t{-1}, "left sibling karta 1 shifts to column -1");
    expect_eq(findPos(alignedFromTop, 4).x, int64_t{0}, "bottom row active karta 4 aligns on column 0");

    const auto alignedFromMidLeft = projectLanePositions(laneRows, 1);
    expect_eq(findPos(alignedFromMidLeft, 1).x, int64_t{0}, "anchor karta 1 sits on aligned column 0");
    expect_eq(findPos(alignedFromMidLeft, 2).x, int64_t{1}, "right sibling karta 2 sits on column +1");
    expect_eq(findPos(alignedFromMidLeft, 3).x, int64_t{0}, "upper row active karta 3 aligns directly above karta 1");

    const std::vector<KartaTileNode> coldStartRows = {
        {.kartaId = 3, .tileX = 0, .tileY = -1, .ephemeral = false, .lastActiveOrder = 0},
        {.kartaId = 1, .tileX = 0, .tileY = 0, .ephemeral = false, .lastActiveOrder = 0},
        {.kartaId = 2, .tileX = 1, .tileY = 0, .ephemeral = false, .lastActiveOrder = 0},
    };
    const auto coldStartDown = planDirectionalKartaMove(coldStartRows, 3, Direction::Down);
    expect_eq(static_cast<int>(coldStartDown.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "cold-start vertical switch selects existing row below");
    expect_eq(coldStartDown.targetKartaId, 1,
              "without row history, vertical switch falls back to horizontally closest karta");

    const auto numberedExisting = planNumberedKartaMove(grid, 0, 2);
    expect_eq(static_cast<int>(numberedExisting.action), static_cast<int>(KartaNavigationAction::SelectExisting),
              "numbered move selects existing karta in creation order");
    expect_eq(numberedExisting.targetKartaId, 1, "karta #2 maps to second kartaId");

    const auto numberedBlockedByEphemeralTail = planNumberedKartaMove(grid, 0, 4);
    expect_eq(static_cast<int>(numberedBlockedByEphemeralTail.action), static_cast<int>(KartaNavigationAction::None),
              "numbered move refuses to append past an already-ephemeral tail karta");

    const std::vector<KartaTileNode> solidGrid = {
        {.kartaId = 5, .tileX = 1, .tileY = 0, .ephemeral = false},
        {.kartaId = 2, .tileX = 0, .tileY = 0, .ephemeral = false},
    };
    const auto numberedAppend = planNumberedKartaMove(solidGrid, 2, 3);
    expect_eq(static_cast<int>(numberedAppend.action), static_cast<int>(KartaNavigationAction::CreateSynthetic),
              "numbered move at size+1 creates one synthetic page when tail and current are solid");
    expect_eq(numberedAppend.anchorKartaId, 5, "numbered creation anchors on the highest kartaId");

    const auto numberedSkip = planNumberedKartaMove(solidGrid, 2, 4);
    expect_eq(static_cast<int>(numberedSkip.action), static_cast<int>(KartaNavigationAction::None),
              "numbered move rejects skipping more than one page past the end");
}

void test_synthetic_preview_insertion_logic() {
    using namespace KartaLayoutState;

    const auto findTile = [](const std::vector<KartaTileNode>& tiles, int kartaId) -> KartaTileNode {
        for (const auto& tile : tiles) {
            if (tile.kartaId == kartaId)
                return tile;
        }
        return {.kartaId = -1, .tileX = -999, .tileY = -999};
    };

    // Simulate background compaction having shifted anchor karta 1 from (2, 0)
    // down to (1, 0), while the synthetic placement still carries stale frozen
    // fallback coords (3, 0). Live anchor + Direction::Right must place it at
    // (2, 0) and push the existing tile at (2, 0) to (3, 0).
    std::vector<KartaTileNode> compactedTiles = {
        {.kartaId = 0, .tileX = 0, .tileY = 0},
        {.kartaId = 1, .tileX = 1, .tileY = 0},
        {.kartaId = 2, .tileX = 2, .tileY = 0},
    };
    const auto [rightX, rightY] = applySyntheticTileInsertion(compactedTiles, {
        .kartaId = 9,
        .anchorKartaId = 1,
        .direction = Direction::Right,
        .fallbackTileX = 3,
        .fallbackTileY = 0,
    });
    expect_eq(rightX, 2, "synthetic right insertion derives X from live compacted anchor");
    expect_eq(rightY, 0, "synthetic right insertion keeps live anchor Y");
    expect_eq(findTile(compactedTiles, 9).tileX, 2, "inserted tile sits immediately right of live anchor");
    expect_eq(findTile(compactedTiles, 2).tileX, 3, "existing tile to the right shifts out of the way");
    expect_eq(findTile(compactedTiles, 0).tileX, 0, "tiles left of anchor stay fixed");

    // Direction::Left shifts tiles on the same row at or left of anchorX - 1.
    std::vector<KartaTileNode> leftTiles = {
        {.kartaId = 0, .tileX = 0, .tileY = 0},
        {.kartaId = 1, .tileX = 1, .tileY = 0},
    };
    const auto [leftX, leftY] = applySyntheticTileInsertion(leftTiles, {
        .kartaId = 8,
        .anchorKartaId = 1,
        .direction = Direction::Left,
        .fallbackTileX = 5,
        .fallbackTileY = 5,
    });
    expect_eq(leftX, 0, "synthetic left insertion derives anchorX - 1");
    expect_eq(leftY, 0, "synthetic left insertion preserves anchorY");
    expect_eq(findTile(leftTiles, 0).tileX, -1, "tile at target left slot shifts further left");

    // Direction::Up and Direction::Down shift column tiles along Y.
    std::vector<KartaTileNode> verticalTiles = {
        {.kartaId = 1, .tileX = 0, .tileY = 0},
        {.kartaId = 2, .tileX = 0, .tileY = 1},
    };
    const auto [downX, downY] = applySyntheticTileInsertion(verticalTiles, {
        .kartaId = 7,
        .anchorKartaId = 1,
        .direction = Direction::Down,
        .fallbackTileX = 9,
        .fallbackTileY = 9,
    });
    expect_eq(downX, 0, "synthetic down insertion derives live anchor X");
    expect_eq(downY, 1, "synthetic down insertion derives live anchor Y + 1");
    expect_eq(findTile(verticalTiles, 2).tileY, 2, "tile below anchor shifts down");

    // Missing anchor falls back to provided coordinates without shifting.
    std::vector<KartaTileNode> missingAnchorTiles = {
        {.kartaId = 1, .tileX = 0, .tileY = 0},
    };
    const auto [fbX, fbY] = applySyntheticTileInsertion(missingAnchorTiles, {
        .kartaId = 6,
        .anchorKartaId = 999,
        .direction = Direction::Up,
        .fallbackTileX = 4,
        .fallbackTileY = -2,
    });
    expect_eq(fbX, 4, "missing anchor falls back to stored X");
    expect_eq(fbY, -2, "missing anchor falls back to stored Y");
    expect_eq(findTile(missingAnchorTiles, 1).tileX, 0, "missing anchor does not shift unrelated tiles");
}

void test_pointer_focus_and_viewport_overflow_logic() {
    using KartaCore::stack_overflows_viewport_in_direction;
    using KartaLayoutInternal::focus_reason_preserves_viewport;

    // Pointer-driven Hyprland focus reasons preserve the current lane viewport.
    expect_true(focus_reason_preserves_viewport(Desktop::FOCUS_REASON_FFM),
                "FFM focus preserves the monitor viewport");
    expect_true(focus_reason_preserves_viewport(Desktop::FOCUS_REASON_CLICK),
                "click focus preserves the monitor viewport");
    expect_true(focus_reason_preserves_viewport(Desktop::FOCUS_REASON_CLICK_DOWN),
                "click-down focus preserves the monitor viewport");
    expect_true(focus_reason_preserves_viewport(Desktop::FOCUS_REASON_CLICK_UP),
                "click-up focus preserves the monitor viewport");

    // Non-pointer focus reasons keep normal viewport reveal semantics.
    for (const auto reason : {
             Desktop::FOCUS_REASON_UNKNOWN,
             Desktop::FOCUS_REASON_KEYBIND,
             Desktop::FOCUS_REASON_DISPATCH_FOCUSWINDOW,
             Desktop::FOCUS_REASON_DISPATCH_MOVEWINDOWINTOGROUP,
             Desktop::FOCUS_REASON_DESKTOP_STATE_CHANGE,
             Desktop::FOCUS_REASON_SWITCH_TO_WINDOW_SOFT,
             Desktop::FOCUS_REASON_SWITCH_TO_WINDOW_HARD,
             Desktop::FOCUS_REASON_GROUP_CURRENT_WINDOW_CHANGE,
             Desktop::FOCUS_REASON_WORKSPACE_CHANGE,
             Desktop::FOCUS_REASON_TOGGLE_SPECIAL_WORKSPACE,
             Desktop::FOCUS_REASON_UNMAP_WINDOW_TILING,
             Desktop::FOCUS_REASON_UNMAP_WINDOW_FLOATING,
             Desktop::FOCUS_REASON_UNMAP_GROUPED_WINDOW,
             Desktop::FOCUS_REASON_NEW_WINDOW,
             Desktop::FOCUS_REASON_GHOSTS,
             Desktop::FOCUS_REASON_OTHER,
         }) {
        expect_true(!focus_reason_preserves_viewport(reason),
                    "non-pointer focus reason reveals the active stack into the viewport");
    }

    // Row mode (landscape 1920px viewport [0, 1920]):
    // 1. Fullsize stack peeking on right [960, 2880] -> Right reveals, Left moves back.
    expect_true(stack_overflows_viewport_in_direction(960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row right-peeking fullsize stack overflows right");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row right-peeking fullsize stack does not overflow left");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Up),
                "row orthogonal Up direction never triggers horizontal overflow reveal");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Down),
                "row orthogonal Down direction never triggers horizontal overflow reveal");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Begin),
                "Begin does not trigger directional overflow reveal");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::End),
                "End does not trigger directional overflow reveal");

    // 2. Fullsize stack already revealed [0, 1920] -> neither Left nor Right overflows.
    expect_true(!stack_overflows_viewport_in_direction(0.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row revealed fullsize stack allows advancing right");
    expect_true(!stack_overflows_viewport_in_direction(0.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row revealed fullsize stack allows advancing left");

    // 3. Fullsize stack peeking on left [-960, 960] -> Left reveals, Right moves forward.
    expect_true(stack_overflows_viewport_in_direction(-960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row left-peeking fullsize stack overflows left");
    expect_true(!stack_overflows_viewport_in_direction(-960.0, 1920.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row left-peeking fullsize stack does not overflow right");

    // 4. Partially clipped half-screen stacks on either edge.
    expect_true(stack_overflows_viewport_in_direction(1200.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row right-clipped half-screen stack overflows right");
    expect_true(!stack_overflows_viewport_in_direction(1200.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row right-clipped half-screen stack does not overflow left");
    expect_true(stack_overflows_viewport_in_direction(-240.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row left-clipped half-screen stack overflows left");
    expect_true(!stack_overflows_viewport_in_direction(-240.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row left-clipped half-screen stack does not overflow right");

    // 5. Fully visible half-screen stacks (left half and right half).
    expect_true(!stack_overflows_viewport_in_direction(0.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row left-half visible stack does not overflow left");
    expect_true(!stack_overflows_viewport_in_direction(0.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row left-half visible stack does not overflow right");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "row right-half visible stack does not overflow left");
    expect_true(!stack_overflows_viewport_in_direction(960.0, 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "row right-half visible stack does not overflow right");

    // 6. Non-zero viewport origin (second monitor + reserved margin) and rounding boundaries.
    expect_true(stack_overflows_viewport_in_direction(2900.0, 1880.0, 1960.0, 1880.0, Mode::Row, Direction::Right),
                "offset viewport detects right-peeking fullsize stack");
    expect_true(!stack_overflows_viewport_in_direction(1960.0, 1880.0, 1960.0, 1880.0, Mode::Row, Direction::Right),
                "offset viewport clears overflow once aligned at viewport start");
    expect_true(!stack_overflows_viewport_in_direction(-0.4, 960.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "sub-half-pixel left rounding noise does not trigger overflow");
    expect_true(stack_overflows_viewport_in_direction(-0.6, 960.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "more than half-pixel left clip triggers overflow");
    expect_true(!stack_overflows_viewport_in_direction(960.4, 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "sub-half-pixel right rounding noise does not trigger overflow");
    expect_true(stack_overflows_viewport_in_direction(960.6, 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "more than half-pixel right clip triggers overflow");

    // 7. Oversized stack overflowing both sides reveals in either direction, then stops once pinned.
    expect_true(stack_overflows_viewport_in_direction(-100.0, 2120.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "unpinned oversized stack overflows left");
    expect_true(stack_overflows_viewport_in_direction(-100.0, 2120.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "unpinned oversized stack overflows right");
    expect_true(!stack_overflows_viewport_in_direction(0.0, 2120.0, 0.0, 1920.0, Mode::Row, Direction::Left),
                "oversized stack pinned at viewport start allows moving left");
    expect_true(!stack_overflows_viewport_in_direction(0.0, 2120.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "oversized stack pinned at viewport start does not trap forward focus");

    // 8. Column mode (portrait viewport [37, 1920], span 1883).
    expect_true(stack_overflows_viewport_in_direction(978.5, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Down),
                "column bottom-peeking fullsize stack overflows down");
    expect_true(!stack_overflows_viewport_in_direction(978.5, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Up),
                "column bottom-peeking fullsize stack does not overflow up");
    expect_true(!stack_overflows_viewport_in_direction(978.5, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Left),
                "column orthogonal Left direction never triggers vertical overflow reveal");
    expect_true(!stack_overflows_viewport_in_direction(978.5, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Right),
                "column orthogonal Right direction never triggers vertical overflow reveal");
    expect_true(stack_overflows_viewport_in_direction(-904.5, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Up),
                "column top-peeking fullsize stack overflows up");
    expect_true(!stack_overflows_viewport_in_direction(-904.5, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Down),
                "column top-peeking fullsize stack does not overflow down");
    expect_true(!stack_overflows_viewport_in_direction(37.0, 1883.0, 37.0, 1883.0, Mode::Column, Direction::Down),
                "column revealed fullsize stack allows moving down");
    expect_true(stack_overflows_viewport_in_direction(1200.0, 941.5, 37.0, 1883.0, Mode::Column, Direction::Down),
                "column bottom-clipped half-height stack overflows down");
    expect_true(stack_overflows_viewport_in_direction(-100.0, 941.5, 37.0, 1883.0, Mode::Column, Direction::Up),
                "column top-clipped half-height stack overflows up");

    // 9. Degenerate / non-finite spans never trigger reveal.
    expect_true(!stack_overflows_viewport_in_direction(0.0, 0.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "zero active span returns false");
    expect_true(!stack_overflows_viewport_in_direction(0.0, 960.0, 0.0, 0.0, Mode::Row, Direction::Right),
                "zero viewport span returns false");
    expect_true(!stack_overflows_viewport_in_direction(std::numeric_limits<double>::quiet_NaN(), 960.0, 0.0, 1920.0, Mode::Row, Direction::Right),
                "NaN active start returns false");
}

} // namespace

void run_layout_logic_tests() {
    test_handoff_state();
    test_repository_io();
    test_route_logic();
    test_dispatch_logic();
    test_focus_monitor_workspace_logic();
    test_switch_to_window_logic();
    test_workspace_controller_navigation_logic();
    test_synthetic_preview_insertion_logic();
    test_pointer_focus_and_viewport_overflow_logic();
}
