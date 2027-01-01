#include <string>
#include <unordered_set>

#include "core/session_snapshot.h"

#include "test_suite.h"
#include "test_support.h"

namespace {

KartaSession::WindowCandidate make_candidate(uintptr_t   windowKey,
                                             std::string appId,
                                             std::string title = {},
                                             std::string restoreToken = {},
                                             bool        floating = false) {
    KartaSession::WindowCandidate cand;
    cand.windowKey = windowKey;
    cand.appId = std::move(appId);
    cand.title = std::move(title);
    cand.restoreToken = std::move(restoreToken);
    cand.floating = floating;
    return cand;
}

KartaSession::MonitorInfo make_monitor(int id, std::string name, int w = 1920, int h = 1080) {
    KartaSession::MonitorInfo info;
    info.monitorId = id;
    info.name = std::move(name);
    info.w = w;
    info.h = h;
    return info;
}

KartaSession::SessionDocument make_sample_session() {
    using namespace KartaSession;

    SessionDocument doc;
    doc.activeKartaId = 1;
    doc.focusedMonitorName = "DP-3";
    doc.focusedWorkspaceId = 4;

    doc.monitors = {
        {.monitorId = 0, .name = "DP-2", .description = "Vertical 2K", .x = 0, .y = 0, .w = 1440, .h = 2560, .scale = 1.0},
        {.monitorId = 1, .name = "DP-3", .description = "Main 4K", .x = 1440, .y = 0, .w = 3840, .h = 2160, .scale = 1.0},
    };

    doc.kartas = {
        {
            .kartaId = 0,
            .tileX = 0,
            .tileY = 0,
            .ephemeral = false,
            .members = {
                {.monitorId = 0, .monitorName = "DP-2", .workspaceId = 1, .special = false},
                {.monitorId = 1, .monitorName = "DP-3", .workspaceId = 2, .special = false},
            },
        },
        {
            .kartaId = 1,
            .tileX = 0,
            .tileY = -1,
            .ephemeral = false,
            .members = {
                {.monitorId = 0, .monitorName = "DP-2", .workspaceId = 3, .special = false},
                {.monitorId = 1, .monitorName = "DP-3", .workspaceId = 4, .special = false},
            },
        },
    };

    WorkspaceLayoutPlan ws2;
    ws2.workspaceId = 2;
    ws2.activeLaneIndex = 0;

    LaneSlot lane0;
    lane0.mode = static_cast<int>(Mode::Row);
    lane0.activeStackIndex = 0;

    StackSlot deckStack;
    deckStack.width = 2;
    deckStack.fullscreened = false;
    deckStack.maximized = false;
    deckStack.geom = {1444.0, 336.0, 1916.0, 2102.0};
    deckStack.memGeom = {1444.0, 336.0, 1916.0, 2102.0};
    deckStack.activeWindowIndex = 1;
    WindowSlot slot0;
    slot0.slotId = "t0";
    slot0.stableKey = 101;
    slot0.pid = 1001;
    slot0.appId = "kitty";
    slot0.initialAppId = "kitty";
    slot0.title = "agy ~/D/Karta";
    slot0.initialTitle = "kitty";
    slot0.heightMode = 3;
    slot0.geomY = 336.0;
    slot0.geomH = 2102.0;
    slot0.marks = {"code"};

    WindowSlot slot1;
    slot1.slotId = "t1";
    slot1.stableKey = 102;
    slot1.pid = 1002;
    slot1.appId = "firefox";
    slot1.initialAppId = "firefox";
    slot1.title = "Wet Lab · 模型对比 — Mozilla Firefox";
    slot1.initialTitle = "Mozilla Firefox";
    slot1.heightMode = 3;
    slot1.geomY = 336.0;
    slot1.geomH = 2102.0;

    WindowSlot slot2;
    slot2.slotId = "t2";
    slot2.stableKey = 103;
    slot2.pid = 1003;
    slot2.appId = "kitty";
    slot2.initialAppId = "kitty";
    slot2.title = "100% done - \"quoted\"\\slash";
    slot2.initialTitle = "kitty";
    slot2.heightMode = 5;
    slot2.geomY = 336.0;
    slot2.geomH = 2102.0;

    deckStack.windows = {std::move(slot0), std::move(slot1), std::move(slot2)};

    StackSlot fullStack;
    fullStack.width = 3;
    fullStack.fullscreened = true;
    fullStack.maximized = false;
    fullStack.geom = {1444.0, 336.0, 3832.0, 2102.0};
    fullStack.memGeom = {1444.0, 336.0, 1277.0, 2102.0};
    fullStack.activeWindowIndex = 0;
    WindowSlot slot3;
    slot3.slotId = "t3";
    slot3.stableKey = 104;
    slot3.pid = 1004;
    slot3.appId = "org.kicad.kicad";
    slot3.initialAppId = "org.kicad.kicad";
    slot3.title = "bms_v2 — Schematic Editor";
    slot3.initialTitle = "KiCad";
    slot3.heightMode = 3;
    fullStack.windows = {std::move(slot3)};

    lane0.stacks.push_back(std::move(deckStack));
    lane0.stacks.push_back(std::move(fullStack));
    ws2.lanes.push_back(std::move(lane0));
    doc.workspaces.push_back(std::move(ws2));

    doc.floatingWindows.push_back({
        .slotId = "f0",
        .stableKey = 201,
        .pid = 2001,
        .workspaceId = 4,
        .special = false,
        .specialName = "",
        .appId = "org.gnome.eog",
        .initialAppId = "org.gnome.eog",
        .title = "loft_layout_plan_v2.png",
        .initialTitle = "-",
        .box = {200.0, 150.0, 900.0, 700.0},
        .marks = {"preview"},
    });

    return doc;
}

void test_session_json_serialization() {
    const auto doc = make_sample_session();
    const auto json = KartaSession::serialize_session_json(doc);

    expect_true(json.find("\"activeKartaId\": 1") != std::string::npos, "session json includes activeKartaId");
    expect_true(json.find("\"focusedMonitorName\": \"DP-3\"") != std::string::npos, "session json includes focusedMonitorName");
    expect_true(json.find("Wet Lab · 模型对比 — Mozilla Firefox") != std::string::npos, "session json keeps UTF-8 titles");
    expect_true(json.find("100% done - \\\"quoted\\\"\\\\slash") != std::string::npos, "session json escapes quotes and backslashes");
    expect_true(json.find("\"marks\": [\"code\"]") != std::string::npos, "session json preserves marks");
    expect_true(json.find("\"floatingWindows\": [") != std::string::npos, "session json includes floating windows");
}

void test_restore_plan_round_trip() {
    const auto doc = make_sample_session();
    const auto planText = KartaSession::serialize_restore_plan(doc);
    const auto parsed = KartaSession::deserialize_restore_plan(planText);
    expect_true(parsed.has_value(), "restore plan round trip parses cleanly");
    if (!parsed)
        return;

    expect_eq(parsed->activeKartaId, 1, "restore plan keeps activeKartaId");
    expect_eq(parsed->focusedMonitorName, std::string("DP-3"), "restore plan keeps focusedMonitorName");
    expect_eq(parsed->focusedWorkspaceId, 4, "restore plan keeps focusedWorkspaceId");
    expect_eq(parsed->kartas.size(), size_t{2}, "restore plan keeps karta count");
    expect_eq(parsed->kartas[1].tileY, -1, "restore plan keeps negative tileY");
    expect_eq(parsed->kartas[0].members[1].monitorName, std::string("DP-3"), "restore plan keeps monitor connector name");
    expect_eq(parsed->workspaces.size(), size_t{1}, "restore plan keeps workspace count");

    const auto& stack0 = parsed->workspaces[0].lanes[0].stacks[0];
    expect_eq(stack0.windows.size(), size_t{3}, "restore plan keeps 3-window card stack");
    expect_eq(stack0.activeWindowIndex, size_t{1}, "restore plan keeps active window index");
    expect_eq(stack0.windows[1].title, std::string("Wet Lab · 模型对比 — Mozilla Firefox"), "restore plan keeps UTF-8 title");
    expect_eq(stack0.windows[2].title, std::string("100% done - \"quoted\"\\slash"), "restore plan keeps percent/quotes/backslashes");
    expect_eq(stack0.windows[0].marks.size(), size_t{1}, "restore plan keeps window marks");
    expect_eq(stack0.windows[0].marks[0], std::string("code"), "restore plan keeps mark name");
    expect_true(parsed->workspaces[0].lanes[0].stacks[1].fullscreened, "restore plan keeps fullsize flag");

    expect_eq(parsed->floatingWindows.size(), size_t{1}, "restore plan keeps floating windows");
    expect_eq(parsed->floatingWindows[0].initialTitle, std::string("-"), "restore plan preserves literal dash string");
    expect_eq(parsed->floatingWindows[0].marks.size(), size_t{1}, "restore plan keeps floating window marks");

    expect_true(!KartaSession::deserialize_restore_plan("GARBAGE 1\n").has_value(), "restore plan rejects invalid header");
    expect_true(!KartaSession::deserialize_restore_plan("KARTA_SESSION_PLAN 99\n").has_value(), "restore plan rejects unknown version");
}

void test_monitor_remap_by_connector_name() {
    using namespace KartaSession;
    const auto plan = make_sample_session();

    // After reboot, kernel DRM enumerated DP-3 as monitorId=0 and DP-2 as monitorId=1 (swapped!).
    const std::vector<MonitorInfo> swappedMonitors = {
        make_monitor(0, "DP-3", 3840, 2160),
        make_monitor(1, "DP-2", 1440, 2560),
    };

    const auto remapped = remap_kartas_to_monitors(plan, swappedMonitors);
    expect_eq(remapped.focusedMonitorId, 0, "focused monitor follows DP-3 across monitorId swap");
    expect_eq(remapped.repository.activeKartaId, 1, "remapped repo keeps activeKartaId");
    expect_eq(remapped.workspaceToMonitorId.at(1), 1, "ws1 (saved on DP-2) remaps to new monitorId=1");
    expect_eq(remapped.workspaceToMonitorId.at(2), 0, "ws2 (saved on DP-3) remaps to new monitorId=0");
    expect_eq(remapped.workspaceToMonitorId.at(3), 1, "ws3 (saved on DP-2) remaps to new monitorId=1");
    expect_eq(remapped.workspaceToMonitorId.at(4), 0, "ws4 (saved on DP-3) remaps to new monitorId=0");

    // Disconnected external monitor fallback: only DP-2 connected after reboot.
    const std::vector<MonitorInfo> singleMonitor = {
        make_monitor(5, "DP-2", 1440, 2560),
    };
    const auto singleRemap = remap_kartas_to_monitors(plan, singleMonitor);
    expect_eq(singleRemap.workspaceToMonitorId.at(1), 5, "connected DP-2 workspace binds to live monitor 5");
    expect_eq(singleRemap.workspaceToMonitorId.at(2), 5, "disconnected DP-3 workspace falls back to live monitor 5");
}

void test_pending_restore_out_of_order_projection() {
    using namespace KartaSession;
    const auto plan = make_sample_session();
    const auto remapped = remap_kartas_to_monitors(plan, plan.monitors);

    PendingRestoreState state;
    state.start(plan, remapped.workspaceToMonitorId);
    expect_true(state.active(), "pending restore starts active");
    expect_eq(state.progress().totalSlots, size_t{5}, "counts all 4 tiled + 1 floating slots");

    // Windows arrive completely out of order: t2, t3, t0, t1!
    const auto m2 = state.match_window(make_candidate(502, "kitty", "", "t2"));
    const auto m3 = state.match_window(make_candidate(503, "org.kicad.kicad", "", "t3"));
    const auto m0 = state.match_window(make_candidate(500, "kitty", "", "t0"));
    const auto m1 = state.match_window(make_candidate(501, "firefox", "Wet Lab · 模型对比 — Mozilla Firefox"));

    expect_true(m2 && m2->slotId == "t2" && m2->tier == MatchTier::Token, "t2 matches by restore token");
    expect_true(m3 && m3->slotId == "t3" && m3->workspaceId == 2, "t3 matches by restore token");
    expect_true(m0 && m0->slotId == "t0" && m0->marks.size() == 1 && m0->marks[0] == "code", "t0 restores mark metadata");
    expect_true(m1 && m1->slotId == "t1" && m1->tier == MatchTier::ExactTitle, "firefox matches by exact title");

    const auto missingBeforeFloat = state.unmatched_slot_ids();
    expect_eq(missingBeforeFloat.size(), size_t{1}, "unmatched_slot_ids reports remaining floating slot");
    expect_eq(missingBeforeFloat[0], std::string("f0"), "unmatched_slot_ids identifies f0");

    const std::unordered_set<uintptr_t> liveKeys = {500, 501, 502, 503};
    const auto projected = state.project_workspace_snapshot(2, liveKeys);
    expect_true(projected.has_value(), "workspace 2 projects restored snapshot");
    if (!projected)
        return;

    expect_eq(projected->lanes.size(), size_t{1}, "projected lane count matches");
    expect_eq(projected->lanes[0].stacks.size(), size_t{2}, "projected stack count matches");

    const auto& s0 = projected->lanes[0].stacks[0];
    expect_eq(s0.windows.size(), size_t{3}, "3-window card stack reconstructed");
    expect_eq(s0.windows[0].key, static_cast<uintptr_t>(500), "slot 0 is t0 regardless of arrival order");
    expect_eq(s0.windows[1].key, static_cast<uintptr_t>(501), "slot 1 is t1 regardless of arrival order");
    expect_eq(s0.windows[2].key, static_cast<uintptr_t>(502), "slot 2 is t2 regardless of arrival order");
    expect_eq(s0.activeWindowKey, static_cast<uintptr_t>(501), "activeWindowIndex=1 maps to t1 key");

    const auto& s1 = projected->lanes[0].stacks[1];
    expect_eq(s1.width, 3, "second stack preserves width=3");
    expect_true(s1.fullscreened, "second stack preserves fullsize flag");
    expect_eq(s1.windows[0].key, static_cast<uintptr_t>(503), "second stack holds t3");

    // Closing a window removes it cleanly from future projections.
    state.forget_window(501);
    const std::unordered_set<uintptr_t> remainingKeys = {500, 502, 503};
    const auto afterClose = state.project_workspace_snapshot(2, remainingKeys);
    expect_true(afterClose.has_value() && afterClose->lanes[0].stacks[0].windows.size() == 2,
                "closing a restored window updates projection cleanly");
}

void test_pending_restore_firefox_title_rematch_and_swap() {
    using namespace KartaSession;

    SessionDocument plan;
    plan.activeKartaId = 0;
    plan.monitors = {make_monitor(0, "DP-2")};
    auto makeKarta = [](int id, int x, int wsId) {
        KartaEntry entry;
        entry.kartaId = id;
        entry.tileX = x;
        entry.tileY = 0;
        KartaMemberEntry member;
        member.monitorId = 0;
        member.monitorName = "DP-2";
        member.workspaceId = wsId;
        entry.members.push_back(std::move(member));
        return entry;
    };
    plan.kartas = {makeKarta(0, 0, 1), makeKarta(1, 1, 3), makeKarta(2, 2, 5)};

    auto makeFfWs = [](int wsId, std::string slotId, std::string title) {
        WorkspaceLayoutPlan ws;
        ws.workspaceId = wsId;
        LaneSlot lane;
        StackSlot st;
        WindowSlot slot;
        slot.slotId = std::move(slotId);
        slot.appId = "firefox";
        slot.initialAppId = "firefox";
        slot.title = std::move(title);
        slot.initialTitle = "Mozilla Firefox";
        st.windows.push_back(std::move(slot));
        lane.stacks.push_back(std::move(st));
        ws.lanes.push_back(std::move(lane));
        return ws;
    };

    plan.workspaces = {
        makeFfWs(1, "ff1", "FiftyOne — Mozilla Firefox"),
        makeFfWs(3, "ff2", "网易云音乐 — Mozilla Firefox"),
        makeFfWs(5, "ff3", "OpenRouter — Mozilla Firefox"),
    };

    const auto remapped = remap_kartas_to_monitors(plan, plan.monitors);
    PendingRestoreState state;
    state.start(plan, remapped.workspaceToMonitorId);

    // Firefox opens all 3 windows with generic placeholder title "Mozilla Firefox".
    // Suppose window 901 is actually OpenRouter, 902 is FiftyOne, 903 is NetEase Music!
    const auto a1 = state.match_window(make_candidate(901, "firefox", "Mozilla Firefox"));
    const auto a2 = state.match_window(make_candidate(902, "firefox", "Mozilla Firefox"));
    const auto a3 = state.match_window(make_candidate(903, "firefox", "Mozilla Firefox"));
    expect_true(a1 && a1->slotId == "ff1" && a1->tier == MatchTier::AppIdFallback, "ff window 901 tentatively assigned ff1");
    expect_true(a2 && a2->slotId == "ff2" && a2->tier == MatchTier::AppIdFallback, "ff window 902 tentatively assigned ff2");
    expect_true(a3 && a3->slotId == "ff3" && a3->tier == MatchTier::AppIdFallback, "ff window 903 tentatively assigned ff3");

    // Now real page titles arrive asynchronously!
    const auto r1 = state.rematch_on_title_change(make_candidate(901, "firefox", "OpenRouter — Mozilla Firefox"));
    expect_eq(r1.size(), size_t{2}, "901 swaps with tentative occupant of ff3");
    expect_true(r1[0].windowKey == 901 && r1[0].assignment.workspaceId == 5 && r1[0].assignment.slotId == "ff3",
                "901 moves to OpenRouter workspace 5");
    expect_true(r1[1].windowKey == 903 && r1[1].assignment.workspaceId == 1 && r1[1].assignment.slotId == "ff1",
                "displaced 903 tentatively takes ff1");

    const auto r2 = state.rematch_on_title_change(make_candidate(902, "firefox", "FiftyOne — Mozilla Firefox"));
    expect_eq(r2.size(), size_t{2}, "902 swaps into ff1 while 903 moves to ff2");
    expect_true(r2[0].windowKey == 902 && r2[0].assignment.workspaceId == 1 && r2[0].assignment.slotId == "ff1",
                "902 moves to FiftyOne workspace 1");
    expect_true(r2[1].windowKey == 903 && r2[1].assignment.workspaceId == 3 && r2[1].assignment.slotId == "ff2",
                "903 lands in workspace 3 (NetEase Music)");

    // When 903's real title arrives, it already sits in ff2 -> locks in place with no extra moves!
    const auto r3 = state.rematch_on_title_change(make_candidate(903, "firefox", "网易云音乐 — Mozilla Firefox"));
    expect_eq(r3.size(), size_t{0}, "903 already in correct slot locks cleanly without moving");

    // Subsequent tab title changes on a title-locked window do not disturb its slot.
    const auto r4 = state.rematch_on_title_change(make_candidate(901, "firefox", "FiftyOne — Mozilla Firefox"));
    expect_eq(r4.size(), size_t{0}, "exact-title-locked window does not bounce on later title updates");
}

void test_pending_restore_dialog_does_not_steal_tiled_slot() {
    using namespace KartaSession;

    SessionDocument plan;
    plan.activeKartaId = 0;
    plan.monitors = {make_monitor(0, "DP-2"), make_monitor(1, "DP-3")};
    KartaEntry k0;
    k0.kartaId = 0;
    k0.members = {
        {.monitorId = 0, .monitorName = "DP-2", .workspaceId = 1, .special = false},
        {.monitorId = 1, .monitorName = "DP-3", .workspaceId = 26, .special = false},
    };
    plan.kartas = {k0};

    WorkspaceLayoutPlan ws26;
    ws26.workspaceId = 26;
    LaneSlot lane;
    StackSlot s0;
    WindowSlot w1;
    w1.slotId = "t1";
    w1.appId = "org.kicad.kicad";
    w1.initialAppId = "org.kicad.kicad";
    w1.title = "analog_ic_learning — KiCad 10.0";
    w1.initialTitle = "analog_ic_learning — KiCad 10.0";
    s0.windows.push_back(std::move(w1));

    WindowSlot w2;
    w2.slotId = "t2";
    w2.appId = "org.kicad.eeschema";
    w2.initialAppId = "org.kicad.eeschema";
    w2.title = "analog_ic_learning — Schematic Editor";
    w2.initialTitle = "untitled [Unsaved] — Schematic Editor";
    s0.windows.push_back(std::move(w2));
    lane.stacks.push_back(std::move(s0));
    ws26.lanes.push_back(std::move(lane));
    plan.workspaces = {ws26};

    FloatingWindowSlot f0;
    f0.slotId = "f0";
    f0.workspaceId = 1;
    f0.appId = "pavucontrol";
    f0.initialAppId = "pavucontrol";
    f0.title = "Volume Control";
    f0.box = {100, 100, 500, 400};
    plan.floatingWindows = {f0};

    const auto remapped = remap_kartas_to_monitors(plan, plan.monitors);
    PendingRestoreState state;
    state.start(plan, remapped.workspaceToMonitorId);

    // 1. Modal dialog opening BEFORE main window with KARTA_RESTORE_TOKEN="t1" must NOT steal tiled slot t1.
    WindowCandidate warningDialog = make_candidate(7001, "kicad", "File Open Warning", "t1", true);
    warningDialog.dialogLike = true;
    expect_true(!state.match_window(warningDialog).has_value(),
                "modal dialog with tiled token must not claim tiled main-window slot");

    const auto dialogTarget = state.dialog_target_for_token("t1");
    expect_true(dialogTarget.has_value() && dialogTarget->workspaceId == 26 && dialogTarget->floating,
                "dialog_target_for_token co-locates dialog on target workspace while keeping it floating");

    // Real main window arriving later still cleanly claims t1.
    WindowCandidate mainWin = make_candidate(7002, "org.kicad.kicad", "analog_ic_learning — KiCad 10.0", "t1", false);
    const auto mainAssigned = state.match_window(mainWin);
    expect_true(mainAssigned.has_value() && mainAssigned->slotId == "t1" && mainAssigned->workspaceId == 26 &&
                !mainAssigned->floating && mainAssigned->tier == MatchTier::Token,
                "main KiCad window claims its tiled slot after warning dialog is skipped");

    // 2. Unrelated modal dialog with matching appId must not steal unclaimed tiled slot t2 via fallback.
    WindowCandidate modalFallback = make_candidate(7003, "org.kicad.eeschema", "Auto-Save Recovery", "", true);
    modalFallback.dialogLike = true;
    expect_true(!state.match_window(modalFallback).has_value(),
                "modal dialog must not steal unclaimed tiled slot via appId fallback");

    // 3. Genuine saved floating window slot f0 still matches a floating candidate.
    WindowCandidate floatCand = make_candidate(7004, "pavucontrol", "Volume Control", "f0", true);
    floatCand.dialogLike = true;
    const auto floatAssigned = state.match_window(floatCand);
    expect_true(floatAssigned.has_value() && floatAssigned->slotId == "f0" && floatAssigned->floating,
                "saved floating window slot still matches its floating candidate");
}

void test_generic_initial_title_and_immediate_rehome_on_open() {
    using namespace KartaSession;

    SessionDocument plan;
    plan.activeKartaId = 0;
    plan.monitors = {make_monitor(0, "DP-3", 3840, 2160)};
    KartaEntry k0{.kartaId = 0, .tileX = 0, .tileY = 0, .ephemeral = false,
                  .members = {{.monitorId = 0, .monitorName = "DP-3", .workspaceId = 4, .special = false}}};
    KartaEntry k1{.kartaId = 1, .tileX = 1, .tileY = 0, .ephemeral = false,
                  .members = {{.monitorId = 0, .monitorName = "DP-3", .workspaceId = 10, .special = false}}};
    plan.kartas = {k0, k1};

    auto makeWs = [](int wsId, std::string slotId, std::string appId, std::string title, std::string initTitle) {
        WorkspaceLayoutPlan ws;
        ws.workspaceId = wsId;
        LaneSlot lane;
        StackSlot st;
        WindowSlot slot;
        slot.slotId = std::move(slotId);
        slot.appId = std::move(appId);
        slot.initialAppId = slot.appId;
        slot.title = std::move(title);
        slot.initialTitle = std::move(initTitle);
        st.windows.push_back(std::move(slot));
        lane.stacks.push_back(std::move(st));
        ws.lanes.push_back(std::move(lane));
        return ws;
    };

    plan.workspaces = {
        makeWs(4, "ag1", "antigravity", "湿片模型优化 - Outside of Proje...", "Antigravity"),
        makeWs(10, "ag2", "antigravity", "Karta Plugin - Antigravity", "Antigravity"),
    };

    const auto remapped = remap_kartas_to_monitors(plan, plan.monitors);
    PendingRestoreState state;
    state.start(plan, remapped.workspaceToMonitorId);

    // Window 1 opens with generic startup title == appId ("Antigravity"):
    // MUST stay tentative (AppIdFallback), NEVER lock at ExactTitle via initialTitle == initialTitle!
    WindowCandidate w1 = make_candidate(8001, "antigravity", "Antigravity");
    w1.initialAppId = "antigravity";
    w1.initialTitle = "Antigravity";
    w1.currentWorkspaceId = 1;
    const auto r1 = state.match_window_with_rehome(w1);
    expect_eq(r1.size(), size_t{1}, "generic Antigravity window claims one tentative slot");
    expect_true(r1[0].assignment.slotId == "ag1" && r1[0].assignment.tier == MatchTier::AppIdFallback,
                "generic Antigravity startup title stays AppIdFallback instead of ExactTitle lock");

    // Window 2 opens ALREADY carrying its real project title for ag1 (and never emits another title event).
    // match_window_with_rehome must immediately place Window 2 into ag1 (ws 4) and displace Window 1 into ag2 (ws 10)!
    WindowCandidate w2 = make_candidate(8002, "antigravity", "湿片模型优化 - Outside of Proje...");
    w2.initialAppId = "antigravity";
    w2.initialTitle = "Antigravity";
    w2.currentWorkspaceId = 1;
    const auto r2 = state.match_window_with_rehome(w2);
    expect_eq(r2.size(), size_t{2}, "exact-title arrival immediately swaps with tentative occupant");
    expect_true(r2[0].windowKey == 8002 && r2[0].assignment.slotId == "ag1" &&
                    r2[0].assignment.workspaceId == 4 && r2[0].assignment.tier == MatchTier::ExactTitle &&
                    r2[0].previousWorkspaceId == 1,
                "Window 2 moves directly from ws 1 to ag1 (ws 4) at ExactTitle");
    expect_true(r2[1].windowKey == 8001 && r2[1].assignment.slotId == "ag2" &&
                    r2[1].assignment.workspaceId == 10 && r2[1].assignment.tier == MatchTier::AppIdFallback &&
                    r2[1].previousWorkspaceId == 4,
                "Window 1 is displaced cleanly from ws 4 to ag2 (ws 10) at AppIdFallback");

    // "Problem loading page" must be treated as a generic placeholder title (never locks or rematches).
    WindowCandidate ffErr = make_candidate(8001, "antigravity", "Problem loading page — Mozilla Firefox");
    expect_eq(state.rematch_on_title_change(ffErr).size(), size_t{0},
              "Problem loading page placeholder does not disturb placement");
}

void test_token_reclaim_tier_upgrade_and_kicad_family_match() {
    using namespace KartaSession;

    SessionDocument plan;
    plan.activeKartaId = 0;
    plan.monitors = {make_monitor(0, "DP-3", 3840, 2160)};
    plan.kartas = {{
        .kartaId = 0,
        .tileX = 0,
        .tileY = 0,
        .ephemeral = false,
        .members = {{.monitorId = 0, .monitorName = "DP-3", .workspaceId = 10, .special = false}},
    }};

    WorkspaceLayoutPlan ws10;
    ws10.workspaceId = 10;
    LaneSlot lane;
    StackSlot s0;
    WindowSlot kicadSch;
    kicadSch.slotId = "k1";
    kicadSch.appId = "org.kicad.kicad";
    kicadSch.initialAppId = "org.kicad.kicad";
    kicadSch.title = "foc_power — Schematic Editor";
    kicadSch.initialTitle = "KiCad";
    s0.windows.push_back(std::move(kicadSch));

    WindowSlot kicadPcb;
    kicadPcb.slotId = "k2";
    kicadPcb.appId = "org.kicad.kicad";
    kicadPcb.initialAppId = "org.kicad.kicad";
    kicadPcb.title = "foc_power — PCB Editor";
    kicadPcb.initialTitle = "KiCad";
    s0.windows.push_back(std::move(kicadPcb));

    WindowSlot hintSlot;
    hintSlot.slotId = "ff_hint";
    hintSlot.appId = "firefox";
    hintSlot.initialAppId = "firefox";
    hintSlot.title = "Karta Session Restore Guide — Mozilla Firefox";
    hintSlot.initialTitle = "Mozilla Firefox";
    s0.windows.push_back(std::move(hintSlot));

    WindowSlot otherFf;
    otherFf.slotId = "ff_other";
    otherFf.appId = "firefox";
    otherFf.initialAppId = "firefox";
    otherFf.title = "ArchWiki — Mozilla Firefox";
    otherFf.initialTitle = "Mozilla Firefox";
    s0.windows.push_back(std::move(otherFf));

    lane.stacks.push_back(std::move(s0));
    ws10.lanes.push_back(std::move(lane));
    plan.workspaces = {ws10};

    const auto remapped = remap_kartas_to_monitors(plan, plan.monitors);
    PendingRestoreState state;
    state.start(plan, remapped.workspaceToMonitorId);

    // 1. Standalone eeschema without token matches saved org.kicad.kicad schematic slot by family + title.
    WindowCandidate schNoToken = make_candidate(9101, "org.kicad.eeschema", "foc_power — Schematic Editor");
    schNoToken.initialAppId = "org.kicad.eeschema";
    const auto rSch = state.match_window_with_rehome(schNoToken);
    expect_eq(rSch.size(), size_t{1}, "standalone org.kicad.eeschema matches saved org.kicad.kicad slot");
    expect_true(rSch[0].assignment.slotId == "k1" && rSch[0].assignment.tier == MatchTier::ExactTitle,
                "KiCad family equivalence matches exact schematic slot");

    // 2. Token-bearing window reclaims its exact slot if a tentative fallback window previously took it.
    WindowCandidate strayKicad = make_candidate(9102, "org.kicad.kicad", "KiCad");
    const auto rStray = state.match_window_with_rehome(strayKicad);
    expect_true(rStray.size() == 1 && rStray[0].assignment.slotId == "k2" &&
                    rStray[0].assignment.tier == MatchTier::AppIdFallback,
                "stray KiCad takes unclaimed k2 at AppIdFallback");

    WindowCandidate realK2 = make_candidate(9103, "org.kicad.pcbnew", "foc_power — PCB Editor", "k2");
    const auto rToken = state.match_window_with_rehome(realK2);
    expect_true(!rToken.empty() && rToken[0].windowKey == 9103 &&
                    rToken[0].assignment.slotId == "k2" && rToken[0].assignment.tier == MatchTier::Token,
                "token-bearing window reclaims k2 from tentative fallback occupant");

    // 3. ExactTitle displaces a weaker TitleHint occupant cleanly.
    WindowCandidate weakHint = make_candidate(9201, "firefox", "Karta — Mozilla Firefox");
    const auto rWeak = state.match_window_with_rehome(weakHint);
    expect_true(rWeak.size() == 1 && rWeak[0].assignment.slotId == "ff_hint" &&
                    rWeak[0].assignment.tier == MatchTier::TitleHint,
                "substring title claims ff_hint at TitleHint");

    WindowCandidate exactFf = make_candidate(9202, "firefox", "Karta Session Restore Guide — Mozilla Firefox");
    const auto rExact = state.match_window_with_rehome(exactFf);
    expect_eq(rExact.size(), size_t{2}, "ExactTitle displaces weaker TitleHint occupant");
    expect_true(rExact[0].windowKey == 9202 && rExact[0].assignment.slotId == "ff_hint" &&
                    rExact[0].assignment.tier == MatchTier::ExactTitle,
                "ExactTitle window takes ff_hint");
    expect_true(rExact[1].windowKey == 9201 && rExact[1].assignment.slotId == "ff_other" &&
                    rExact[1].assignment.tier == MatchTier::AppIdFallback,
                "displaced TitleHint window demotes to AppIdFallback on ff_other");
}

} // namespace

void run_session_snapshot_tests() {
    test_session_json_serialization();
    test_restore_plan_round_trip();
    test_monitor_remap_by_connector_name();
    test_pending_restore_out_of_order_projection();
    test_pending_restore_firefox_title_rematch_and_swap();
    test_pending_restore_dialog_does_not_steal_tiled_slot();
    test_generic_initial_title_and_immediate_rehome_on_open();
    test_token_reclaim_tier_upgrade_and_kicad_family_match();
}
