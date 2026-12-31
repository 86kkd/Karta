#include <limits>
#include <string>

#include "core/karta_workspace_snapshot.h"
#include "core/layout_snapshot.h"

#include "test_suite.h"
#include "test_support.h"

namespace {

void expect_box_eq(const KartaCore::Box &actual, const KartaCore::Box &expected, std::string_view label) {
    expect_near(actual.x, expected.x, 1e-9, std::string(label) + " x");
    expect_near(actual.y, expected.y, 1e-9, std::string(label) + " y");
    expect_near(actual.w, expected.w, 1e-9, std::string(label) + " w");
    expect_near(actual.h, expected.h, 1e-9, std::string(label) + " h");
}

void test_snapshot_round_trip() {
    using namespace KartaLayoutSnapshot;

    RepositorySnapshot repository;
    KartaSnapshot karta;
    karta.workspaceId = 7;
    karta.activeLaneIndex = 1;

    LaneSnapshot firstLane;
    firstLane.mode = static_cast<int>(Mode::Row);
    firstLane.ephemeral = false;
    firstLane.activeStackIndex = 0;

    StackSnapshot firstStack;
    firstStack.width = 3;
    firstStack.fullscreened = true;
    firstStack.geom = {10.0, 20.0, 300.0, 400.0};
    firstStack.memGeom = {1.0, 2.0, 3.0, 4.0};
    firstStack.activeWindowKey = 0x22;
    firstStack.windows.push_back({.key = 0x11, .geomY = 50.0, .geomH = 150.0, .memY = 5.0, .memH = 15.0});
    firstStack.windows.push_back({.key = 0x22, .geomY = 200.0, .geomH = 125.0, .memY = 25.0, .memH = 35.0});
    firstLane.stacks.push_back(firstStack);

    LaneSnapshot secondLane;
    secondLane.mode = static_cast<int>(Mode::Column);
    secondLane.ephemeral = true;
    secondLane.activeStackIndex = 0;
    secondLane.stacks.push_back({
        .width = 1,
        .fullscreened = false,
        .geom = {100.0, 120.0, 800.0, 900.0},
        .memGeom = {101.0, 121.0, 700.0, 800.0},
        .activeWindowKey = 0x33,
        .windows = {{.key = 0x33, .geomY = 15.0, .geomH = 600.0, .memY = 10.0, .memH = 580.0}},
    });

    karta.lanes.push_back(firstLane);
    karta.lanes.push_back(secondLane);
    repository.emplace(karta.workspaceId, karta);

    const auto serialized = serialize_repository(repository);
    expect_true(serialized.rfind("VERSION 7\n", 0) == 0, "layout snapshot serializes using clean v7 header");
    const auto parsed = deserialize_repository(serialized);
    expect_true(parsed.has_value(), "layout snapshot round trip parses");
    if (!parsed)
        return;

    const auto it = parsed->find(7);
    expect_true(it != parsed->end(), "layout snapshot round trip keeps workspace");
    if (it == parsed->end())
        return;

    const auto &restored = it->second;
    expect_true(restored.stableWindowKeys, "layout snapshot keeps stable window keys flag");
    expect_eq(restored.workspaceId, 7, "layout snapshot keeps workspace id");
    expect_eq(restored.activeLaneIndex, static_cast<size_t>(1), "layout snapshot keeps active lane index");
    expect_eq(restored.lanes.size(), static_cast<size_t>(2), "layout snapshot keeps lane count");
    expect_eq(restored.lanes[0].stacks.size(), static_cast<size_t>(1), "layout snapshot keeps stack count");
    expect_eq(restored.lanes[0].stacks[0].windows.size(), static_cast<size_t>(2), "layout snapshot keeps window count");
    expect_true(restored.lanes[1].ephemeral, "layout snapshot keeps lane ephemeral flag");
    expect_true(restored.lanes[0].stacks[0].fullscreened, "layout snapshot keeps fullscreened flag");
    expect_eq(restored.lanes[0].stacks[0].activeWindowKey, static_cast<uintptr_t>(0x22), "layout snapshot keeps active window key");
    expect_near(restored.lanes[0].stacks[0].windows[1].geomH, 125.0, 1e-9, "layout snapshot keeps window geomH");
    expect_box_eq(restored.lanes[1].stacks[0].geom, {100.0, 120.0, 800.0, 900.0}, "layout snapshot keeps stack geom");
}

void test_snapshot_accepts_legacy_lane_format() {
    const std::string legacy =
        "VERSION 1\n"
        "WORKSPACE 4 0 1\n"
        "LANE 0 0 0 0 1\n"
        "STACK 1 0 0 0 10 20 300 400 1 2 3 4 11 1\n"
        "WINDOW 11 3 20 300 20 300\n";
    const auto parsed = KartaLayoutSnapshot::deserialize_repository(legacy);
    expect_true(parsed.has_value(), "layout snapshot accepts legacy v1 lane format");
    if (!parsed)
        return;

    const auto it = parsed->find(4);
    expect_true(it != parsed->end(), "legacy layout snapshot keeps workspace");
    if (it == parsed->end())
        return;

    expect_eq(it->second.lanes.size(), static_cast<size_t>(1), "legacy layout snapshot keeps lanes");
    expect_true(!it->second.stableWindowKeys, "legacy v1 snapshot preserves legacy window key mode");
    expect_eq(it->second.lanes[0].stacks[0].width, 2, "legacy one-half width becomes two visible stacks");
}

void test_snapshot_maps_legacy_width_presets() {
    const std::string v5 =
        "VERSION 5\n"
        "WORKSPACE 4 0 1 5\n"
        "LANE 0 0 0 0 4\n"
        "STACK 0 0 0 0 0 0 600 900 0 0 0 0 11 0\n"
        "STACK 1 0 0 0 0 0 900 900 0 0 0 0 12 0\n"
        "STACK 2 0 0 0 0 0 1200 900 0 0 0 0 13 0\n"
        "STACK 4 0 0 0 0 0 700 900 0 0 0 0 14 0\n";
    const auto parsed = KartaLayoutSnapshot::deserialize_repository(v5);
    expect_true(parsed.has_value(), "layout snapshot accepts v5 width presets");
    if (!parsed)
        return;

    const auto &stacks = parsed->at(4).lanes[0].stacks;
    expect_eq(stacks[0].width, 3, "legacy one-third width becomes three visible stacks");
    expect_eq(stacks[1].width, 2, "legacy one-half width becomes two visible stacks");
    expect_eq(stacks[2].width, 0, "legacy two-thirds width becomes a free stack");
    expect_eq(stacks[3].width, 0, "legacy free width stays free");
    expect_near(stacks[2].geom.w, 1200.0, 1e-9, "legacy two-thirds stack keeps its stored span");

    const auto reparsed = KartaLayoutSnapshot::deserialize_repository(KartaLayoutSnapshot::serialize_repository(*parsed));
    expect_true(reparsed.has_value() && reparsed->at(4).lanes[0].stacks[0].width == 3,
                "migrated widths survive a current-format round trip");
}

void test_snapshot_ignores_removed_grid_state() {
    const std::string v3 =
        "VERSION 3\n"
        "WORKSPACE 4 0 1\n"
        "LANE 0 0 0 0 1\n"
        "STACK 1 0 0 0 10 20 300 400 1 2 3 4 11 1\n"
        "WINDOW 11 3 20 300 20 300\n"
        "GRID 1 0 2 -1 1 0\n"
        "GRIDITEM 11 2 0 1 1\n";
    const auto parsed = KartaLayoutSnapshot::deserialize_repository(v3);
    expect_true(parsed.has_value(), "layout snapshot accepts files written with kartagrid state");
    if (!parsed)
        return;

    const auto it = parsed->find(4);
    expect_true(it != parsed->end(), "grid-era snapshot keeps workspace");
    if (it == parsed->end())
        return;

    expect_eq(it->second.lanes.size(), static_cast<size_t>(1), "grid-era snapshot keeps lane state");
    expect_eq(it->second.lanes[0].stacks.size(), static_cast<size_t>(1), "grid lines do not truncate lane stacks");
    expect_true(KartaLayoutSnapshot::serialize_repository(*parsed).find("GRID") == std::string::npos,
                "serialized snapshot no longer writes grid state");
}

void test_snapshot_preserves_mixed_window_key_versions() {
    const std::string mixed =
        "VERSION 5\n"
        "WORKSPACE 1 0 0 4\n"
        "WORKSPACE 2 0 0 5\n";
    const auto parsed = KartaLayoutSnapshot::deserialize_repository(mixed);
    expect_true(parsed.has_value(), "layout snapshot accepts mixed key versions during migration");
    if (!parsed)
        return;

    expect_true(!parsed->at(1).stableWindowKeys,
                "mixed snapshot keeps legacy pointer key mode for v4 workspace");
    expect_true(parsed->at(2).stableWindowKeys,
                "mixed snapshot keeps stable window key mode for v5 workspace");

    const auto reparsed = KartaLayoutSnapshot::deserialize_repository(KartaLayoutSnapshot::serialize_repository(*parsed));
    expect_true(reparsed.has_value() && !reparsed->at(1).stableWindowKeys && reparsed->at(2).stableWindowKeys,
                "v7 serialization preserves per-workspace stableWindowKeys flags");

    // Legacy v6 file with retired reorder/maximized/heightMode columns migrates cleanly to v7.
    const std::string v6 =
        "VERSION 6\n"
        "WORKSPACE 9 0 1 6\n"
        "LANE 1 0 0 0 1\n"
        "STACK 3 0 1 1 10 20 300 400 1 2 3 4 99 1\n"
        "WINDOW 99 5 20 400 10 380\n";
    const auto migratedV6 = KartaLayoutSnapshot::deserialize_repository(v6);
    expect_true(migratedV6.has_value(), "layout snapshot accepts legacy v6 files with retired columns");
    if (migratedV6) {
        const auto &ws = migratedV6->at(9);
        expect_true(ws.stableWindowKeys, "migrated v6 workspace uses stable window keys");
        expect_eq(ws.lanes[0].stacks[0].width, 3, "migrated v6 workspace keeps visible stack width");
        expect_true(ws.lanes[0].stacks[0].fullscreened, "migrated v6 workspace keeps fullscreened flag");
        expect_near(ws.lanes[0].stacks[0].windows[0].geomH, 400.0, 1e-9, "migrated v6 workspace keeps window geomH");
    }
}

void test_snapshot_rejects_invalid_version() {
    const auto parsed = KartaLayoutSnapshot::deserialize_repository("VERSION 99\n");
    expect_true(!parsed.has_value(), "layout snapshot rejects unsupported versions");
}

void test_snapshot_rejects_malformed_stack_line() {
    const std::string malformed =
        "VERSION 1\n"
        "WORKSPACE 4 0 1\n"
        "LANE 0 0 0 1\n"
        "STACK 1 0 0 0 1 2 3\n";
    const auto parsed = KartaLayoutSnapshot::deserialize_repository(malformed);
    expect_true(!parsed.has_value(), "layout snapshot rejects malformed stack lines");
}

void test_karta_workspace_snapshot_round_trip() {
    using namespace KartaRepoSnapshot;

    RepositorySnapshot repository;
    repository.activeKartaId = 4;
    repository.kartas.push_back({
        .kartaId = 4,
        .tileX = 1,
        .tileY = -1,
        .members = {
            {.monitorId = 1, .workspaceId = 7, .special = false},
            {.monitorId = 2, .workspaceId = 12, .special = true},
        },
    });

    const auto serialized = serialize_repository(repository);
    const auto parsed = deserialize_repository(serialized);
    expect_true(parsed.has_value(), "karta workspace snapshot round trip parses");
    if (!parsed)
        return;

    expect_eq(parsed->activeKartaId, 4, "karta workspace snapshot keeps active karta id");
    expect_eq(parsed->kartas.size(), static_cast<size_t>(1), "karta workspace snapshot keeps karta count");
    expect_eq(parsed->kartas[0].kartaId, 4, "karta workspace snapshot keeps karta id");
    expect_eq(parsed->kartas[0].tileX, 1, "karta workspace snapshot keeps tile x");
    expect_eq(parsed->kartas[0].tileY, -1, "karta workspace snapshot keeps tile y");
    expect_eq(parsed->kartas[0].members.size(), static_cast<size_t>(2), "karta workspace snapshot keeps member count");
    expect_true(parsed->kartas[0].members[1].special, "karta workspace snapshot keeps special member flag");
}

void test_legacy_karta_members_become_exclusive() {
    using namespace KartaRepoSnapshot;
    RepositorySnapshot repository;
    repository.activeKartaId = 1; // Stale ACTIVE must not trump visible karta 0.
    repository.kartas = {
        {0, 0, 0, {{0, 1, false}, {1, 2, false}}},
        {1, 1, 0, {{0, 1, false}, {1, 4, false}}},
        {2, 2, 0, {{0, 1, false}, {1, 3, false}}},
    };
    expect_true(make_members_exclusive(repository, 0, 21), "legacy shared monitor members are migrated");
    expect_eq(repository.kartas[0].members[0].workspaceId, 1, "visible left workspace stays intact");
    expect_eq(repository.kartas[0].members[1].workspaceId, 2, "visible right workspace stays intact");
    expect_eq(repository.kartas[1].members[0].workspaceId, 21, "second karta receives independent left workspace");
    expect_eq(repository.kartas[2].members[0].workspaceId, 22, "third karta receives another independent left workspace");
    expect_eq(repository.kartas[1].members[1].workspaceId, 4, "unique hidden workspace keeps its windows");
    expect_true(!make_members_exclusive(repository, 0, 23), "migration is idempotent");

    repository.kartas.push_back({3, 3, 0, {{0, 1, false}, {1, 2, false}}});
    expect_true(make_members_exclusive(repository, 3, 23), "new native combination claims its visible members");
    expect_eq(repository.kartas[3].members[0].workspaceId, 1, "new visible karta retains real windows");
    expect_eq(repository.kartas[0].members[0].workspaceId, 23, "older karta cannot retain shared member");
}

void test_karta_members_follow_monitors() {
    using namespace KartaRepoSnapshot;

    const auto visible = visible_members({{.monitorId = 2, .workspaceId = 12}, {.monitorId = 0, .workspaceId = 3}});
    expect_eq(visible.size(), static_cast<size_t>(2), "visible members hold one entry per monitor");
    expect_eq(visible[0].monitorId, 0, "visible members are ordered by monitor");
    expect_true(!visible[0].special && !visible[1].special, "visible members are never special workspaces");

    KartaWorkspaceSnapshot karta{
        .kartaId = 1,
        .members = {
            {.monitorId = 0, .workspaceId = 3, .special = false},
            {.monitorId = 0, .workspaceId = 4, .special = false},
            {.monitorId = 1, .workspaceId = -98, .special = true},
            {.monitorId = 5, .workspaceId = 9, .special = false},
        },
    };
    expect_true(fill_monitor_members(karta, {0, 1, 2}, 20), "monitor members are normalized");
    expect_eq(karta.members.size(), static_cast<size_t>(4), "each connected monitor gets one member, disconnected ones stay");
    expect_eq(karta.members[0].workspaceId, 3, "the first member of a monitor wins over duplicates");
    expect_true(karta.members[1].monitorId == 1 && !karta.members[1].special && karta.members[1].workspaceId == 20,
                "a special member is replaced by a fresh ordinary workspace");
    expect_true(karta.members[2].monitorId == 2 && karta.members[2].workspaceId == 21,
                "a missing monitor receives the next fresh workspace");
    expect_true(karta.members[3].monitorId == 5 && karta.members[3].workspaceId == 9,
                "a disconnected monitor keeps its member for later");
    expect_true(!fill_monitor_members(karta, {0, 1, 2}, 20), "monitor member normalization is idempotent");
}

void test_special_members_are_not_exclusive_pages() {
    using namespace KartaRepoSnapshot;
    RepositorySnapshot repository;
    repository.kartas = {
        {0, 0, 0, {{0, 1, false}, {1, -98, true}}},
        {1, 1, 0, {{0, 5, false}, {1, -98, true}}},
    };
    expect_true(!make_members_exclusive(repository, 0, 10), "legacy special members are not reassigned as pages");
    expect_eq(repository.kartas[1].members[1].workspaceId, -98, "a shared special member keeps its workspace");
}

void test_temporary_karta_lifecycle() {
    using namespace KartaRepoSnapshot;
    RepositorySnapshot repository;
    repository.activeKartaId = 1;
    repository.kartas = {
        {0, 0, 0, {{0, 1, false}, {1, 2, false}}},
        {1, 1, 0, {{0, 3, false}, {1, 4, false}}, true},
    };
    auto restored = deserialize_repository(serialize_repository(repository));
    expect_true(restored && restored->kartas[1].ephemeral, "temporary status survives plugin reload");
    if (!restored)
        return;
    expect_true(!reconcile_temporary_kartas(repository, {1}, true), "active blank insertion page remains visible");
    repository.activeKartaId = 0;
    expect_true(reconcile_temporary_kartas(repository, {1}, true), "leaving unused temporary karta removes it");
    expect_eq(repository.kartas.size(), size_t{1}, "no empty karta left between populated kartas");

    repository = *restored;
    expect_true(reconcile_temporary_kartas(repository, {1, 4}, false), "window on any member promotes whole karta");
    expect_true(!repository.kartas[1].ephemeral, "promoted karta is permanent while occupied");
    // Closing the last window on an active karta turns it empty/ephemeral; leaving recycles it.
    expect_true(reconcile_temporary_kartas(repository, {1}, true), "closing last window on active karta marks it empty");
    expect_eq(repository.kartas.size(), size_t{2}, "active emptied karta remains visible until departure");
    expect_true(repository.kartas[1].ephemeral, "emptied karta becomes recyclable");
    repository.activeKartaId = 0;
    expect_true(reconcile_temporary_kartas(repository, {1}, true), "leaving emptied karta recycles it");
    expect_eq(repository.kartas.size(), size_t{1}, "empty karta is removed on departure");

    // Closing the last window on an inactive karta recycles it immediately.
    repository = *restored;
    repository.kartas[1].ephemeral = false;
    repository.activeKartaId = 0;
    expect_true(reconcile_temporary_kartas(repository, {1}, true), "inactive karta with no windows is recycled immediately");
    expect_eq(repository.kartas.size(), size_t{1}, "only occupied karta remains");
    expect_eq(repository.kartas[0].kartaId, 0, "active karta is preserved");

    // Even when all kartas are empty, one karta always remains.
    repository = *restored;
    repository.activeKartaId = -1;
    expect_true(reconcile_temporary_kartas(repository, {}, true), "all-empty repository prunes extra empty kartas");
    expect_eq(repository.kartas.size(), size_t{1}, "at least one karta always remains");

    const auto legacy = deserialize_repository("VERSION 1\nACTIVE 0\nKARTA 0 0 0 1\nMEMBER 0 1 0\n");
    expect_true(legacy && !legacy->kartas[0].ephemeral, "legacy kartas deserialize cleanly");
    expect_true(!deserialize_repository("VERSION 1\nACTIVE 0\nKARTA 0 0 0 0 2\n"), "invalid temporary flag is rejected");
}

void test_temporary_karta_sync_visible_departure() {
    using namespace KartaRepoSnapshot;

    // 1. Staying on a member monitor of the temporary karta keeps it alive.
    RepositorySnapshot repo;
    repo.activeKartaId = 1;
    repo.kartas = {
        {0, 0, 0, {{0, 1, false}, {1, 2, false}}, false},
        {1, 1, 0, {{0, 3, false}, {1, 4, false}}, true},
    };
    expect_true(!sync_visible_karta(repo, {{0, 3, false}, {1, 4, false}}, 4, {1}),
                "focusing another monitor within an active temporary karta keeps it");
    expect_eq(repo.kartas.size(), size_t{2}, "temporary karta remains while active");

    // 2. Switching back to an existing karta via native workspace change removes the unused temporary karta.
    expect_true(sync_visible_karta(repo, {{0, 1, false}, {1, 2, false}}, 1, {1}),
                "returning to an existing karta via native workspace switch discards unused temporary karta");
    expect_eq(repo.activeKartaId, 0, "active karta updates to matched visible karta");
    expect_eq(repo.kartas.size(), size_t{1}, "unused temporary karta is removed on native return");

    // 3. Partial-monitor departure (e.g. marks_visit) discards unused temporary karta and refocuses owner karta.
    repo.activeKartaId = 1;
    repo.kartas = {
        {0, 0, 0, {{0, 1, false}, {1, 2, false}}, false},
        {1, 1, 0, {{0, 3, false}, {1, 4, false}}, true},
    };
    expect_true(sync_visible_karta(repo, {{0, 1, false}, {1, 4, false}}, 1, {1}),
                "leaving temporary karta via external window focus discards it when empty");
    expect_eq(repo.kartas.size(), size_t{1}, "unused temporary karta is deleted after partial-monitor departure");
    expect_eq(repo.activeKartaId, 0, "active karta tracks the karta owning the activated workspace");

    // 4. Leaving temporary karta to an unmapped native workspace also deletes the unused temporary karta.
    repo.activeKartaId = 1;
    repo.kartas = {
        {0, 0, 0, {{0, 1, false}}, false},
        {1, 1, 0, {{0, 2, false}}, true},
    };
    expect_true(sync_visible_karta(repo, {{0, 9, false}}, 9, {1}),
                "native jump to unmapped workspace deletes unused temporary karta");
    expect_eq(repo.kartas.size(), size_t{1}, "permanent karta stays while unused temporary karta is deleted");
    expect_eq(repo.activeKartaId, -1, "unmapped workspace clears active karta id");

    // 5. If a window exists in the temporary karta, departure promotes and preserves it.
    repo.activeKartaId = 1;
    repo.kartas = {
        {0, 0, 0, {{0, 1, false}}, false},
        {1, 1, 0, {{0, 2, false}}, true},
    };
    expect_true(sync_visible_karta(repo, {{0, 1, false}}, 1, {1, 2}),
                "occupied temporary karta is promoted before switching away");
    expect_eq(repo.kartas.size(), size_t{2}, "occupied temporary karta is retained after promotion");
    expect_true(!repo.kartas[1].ephemeral, "occupied temporary karta becomes permanent");

    // 6. Never delete the sole remaining karta.
    repo.activeKartaId = 0;
    repo.kartas = {{0, 0, 0, {{0, 1, false}}, true}};
    expect_true(!sync_visible_karta(repo, {{0, 9, false}}, 9, {}),
                "sole karta is never deleted even if marked temporary");
    expect_eq(repo.kartas.size(), size_t{1}, "sole karta remains in repository");
}

void test_karta_tile_compaction_on_removal() {
    using namespace KartaRepoSnapshot;

    const auto tileOf = [](const RepositorySnapshot& repo, int id) -> std::pair<int, int> {
        for (const auto& karta : repo.kartas) {
            if (karta.kartaId == id)
                return {karta.tileX, karta.tileY};
        }
        return {-999, -999};
    };

    // 1. Vertical column: deleting middle karta closes vertical gap, keeping active karta anchored.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 0;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 0, 1, {{0, 2, false}}, true},
            {2, 0, 2, {{0, 3, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {1, 3}, true),
                    "recycling middle vertical karta compacts column");
        expect_eq(repo.kartas.size(), size_t{2}, "middle vertical karta is removed");
        expect_eq(tileOf(repo, 0).first, 0, "upper anchor stays at x=0");
        expect_eq(tileOf(repo, 0).second, 0, "upper anchor stays at y=0");
        expect_eq(tileOf(repo, 2).first, 0, "lower karta stays in column x=0");
        expect_eq(tileOf(repo, 2).second, 1, "lower karta closes vertical gap to y=1");
        expect_true(!compact_karta_tiles(repo), "compacted vertical column is idempotent");
    }

    // 2. Vertical column with lower karta active: lower karta stays anchored and upper pulls down.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 2;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 0, 1, {{0, 2, false}}, true},
            {2, 0, 2, {{0, 3, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {1, 3}, true),
                    "recycling middle karta keeps lower active karta anchored");
        expect_eq(tileOf(repo, 2).second, 2, "active lower karta retains y=2");
        expect_eq(tileOf(repo, 0).second, 1, "upper karta shifts down to y=1 directly above active");
    }

    // 3. Horizontal row: deleting middle karta closes horizontal gap.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 0;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 1, 0, {{0, 2, false}}, true},
            {2, 2, 0, {{0, 3, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {1, 3}, true),
                    "recycling middle horizontal karta compacts row");
        expect_eq(tileOf(repo, 0).first, 0, "left anchor stays at x=0");
        expect_eq(tileOf(repo, 2).first, 1, "right karta shifts left to x=1");
        expect_eq(tileOf(repo, 2).second, 0, "right karta stays on y=0");
    }

    // 4. Multi-row removal preserves non-empty workspace lanes instead of merging rows vertically.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 0;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 1, 0, {{0, 2, false}}, false},
            {2, 0, 1, {{0, 3, false}}, true},
            {3, 1, 1, {{0, 4, false}}, false},
            {4, 0, 2, {{0, 5, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {1, 2, 4, 5}, true),
                    "deleting one cell from a multi-karta row keeps lower row separate and reconnects horizontally");
        expect_eq(tileOf(repo, 0).first, 0, "top-left stays at x=0");
        expect_eq(tileOf(repo, 0).second, 0, "top-left stays on row 0");
        expect_eq(tileOf(repo, 1).first, 1, "top-right stays at x=1");
        expect_eq(tileOf(repo, 1).second, 0, "top-right stays on row 0");
        expect_eq(tileOf(repo, 3).first, 1, "remaining middle-row karta stays at x=1");
        expect_eq(tileOf(repo, 3).second, 1, "remaining middle-row karta stays on row 1");
        expect_eq(tileOf(repo, 4).first, 1, "bottom-row karta shifts horizontally to stay connected under row 1");
        expect_eq(tileOf(repo, 4).second, 2, "bottom-row karta stays on row 2 instead of merging into row 1");
    }

    // 5. Multi-row interior horizontal gap (adjacent row still occupies that column).
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 0;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 1, 0, {{0, 2, false}}, true},
            {2, 2, 0, {{0, 3, false}}, false},
            {3, 1, 1, {{0, 4, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {1, 3, 4}, true),
                    "deleting middle cell of top row closes row gap while preserving lower alignment");
        expect_eq(tileOf(repo, 0).first, 0, "left cell stays at (0,0)");
        expect_eq(tileOf(repo, 2).first, 1, "right cell shifts left to (1,0)");
        expect_eq(tileOf(repo, 2).second, 0, "right cell stays on row 0");
        expect_eq(tileOf(repo, 3).first, 1, "lower cell stays aligned at (1,1)");
        expect_eq(tileOf(repo, 3).second, 1, "lower cell stays on row 1");
    }

    // 6. L-corner deletion leaving diagonal tiles reconnects them vertically around the active karta.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 1;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, true},
            {1, 1, 0, {{0, 2, false}}, false},
            {2, 0, 1, {{0, 3, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {2, 3}, true),
                    "deleting L-corner reconnects remaining diagonal kartas");
        expect_eq(tileOf(repo, 1).first, 1, "active karta 1 remains anchored at x=1");
        expect_eq(tileOf(repo, 1).second, 0, "active karta 1 remains anchored at y=0");
        expect_eq(tileOf(repo, 2).first, 1, "lower karta aligns under active karta at x=1");
        expect_eq(tileOf(repo, 2).second, 1, "lower karta stays below active karta at y=1");
    }

    // 7. L-corner deletion when navigating down to the lower karta keeps lower anchored and aligns upper above it.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 2;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, true},
            {1, 1, 0, {{0, 2, false}}, false},
            {2, 0, 1, {{0, 3, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {2, 3}, true),
                    "deleting L-corner reconnects upper karta above lower active karta");
        expect_eq(tileOf(repo, 2).first, 0, "active lower karta remains anchored at x=0");
        expect_eq(tileOf(repo, 2).second, 1, "active lower karta remains anchored at y=1");
        expect_eq(tileOf(repo, 1).first, 0, "upper karta shifts left to x=0 directly above lower karta");
        expect_eq(tileOf(repo, 1).second, 0, "upper karta stays on y=0");
    }

    // 8. Valid connected 2D L-shape with no holes is untouched (idempotent).
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 2;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 1, 0, {{0, 2, false}}, false},
            {2, 1, 1, {{0, 3, false}}, false},
        };
        expect_true(!compact_karta_tiles(repo),
                    "connected 2D L-shape with no holes is preserved unchanged");
        expect_eq(tileOf(repo, 0).first, 0, "karta 0 stays at x=0");
        expect_eq(tileOf(repo, 1).first, 1, "karta 1 stays at x=1");
        expect_eq(tileOf(repo, 2).first, 1, "karta 2 stays directly under karta 1");
        expect_eq(tileOf(repo, 2).second, 1, "karta 2 stays on row 1");
    }

    // 9. U-shape empty middle column collapses into a solid 2x2 grid.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 0;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}}, false},
            {1, 1, 0, {{0, 2, false}}, true},
            {2, 2, 0, {{0, 3, false}}, false},
            {3, 0, 1, {{0, 4, false}}, false},
            {4, 2, 1, {{0, 5, false}}, false},
        };
        expect_true(reconcile_temporary_kartas(repo, {1, 3, 4, 5}, true),
                    "removing bridge karta collapses empty middle column into 2x2 grid");
        expect_eq(tileOf(repo, 0).first, 0, "top-left stays at x=0");
        expect_eq(tileOf(repo, 3).first, 0, "bottom-left stays at x=0");
        expect_eq(tileOf(repo, 2).first, 1, "top-right shifts left to x=1");
        expect_eq(tileOf(repo, 4).first, 1, "bottom-right shifts left to x=1");
    }
}

void test_snapshot_prunes_stale_workspaces() {
    using namespace KartaLayoutSnapshot;

    RepositorySnapshot repository;
    KartaSnapshot ws1;
    ws1.workspaceId = 1;
    KartaSnapshot ws2;
    ws2.workspaceId = 2;
    KartaSnapshot ws9;
    ws9.workspaceId = 9;
    repository.emplace(1, std::move(ws1));
    repository.emplace(2, std::move(ws2));
    repository.emplace(9, std::move(ws9));

    expect_true(prune_repository(repository, {1, 9}), "pruning removes snapshots for unreferenced workspaces");
    expect_eq(repository.size(), size_t{2}, "pruning retains valid workspace snapshots");
    expect_true(repository.contains(1) && repository.contains(9), "valid workspace ids remain in repository");
    expect_true(!repository.contains(2), "stale workspace id is removed from repository");
    expect_true(!prune_repository(repository, {1, 9}), "pruning is idempotent when all snapshots are valid");
}

void test_karta_workspace_snapshot_rejects_missing_active_line() {
    const auto parsed = KartaRepoSnapshot::deserialize_repository(
        "VERSION 1\n"
        "KARTA 0 0 0 0\n");
    expect_true(!parsed.has_value(), "karta workspace snapshot rejects missing ACTIVE line");
}

void test_layout_snapshot_hardening() {
    using namespace KartaLayoutSnapshot;

    // Full double precision round-trip.
    {
        RepositorySnapshot repo;
        KartaSnapshot karta;
        karta.workspaceId = 1;
        LaneSnapshot lane;
        StackSnapshot stack;
        stack.width = 0;
        stack.geom = {12.345678901234567, -98.76543210987654, 1920.1234567890123, 1080.9876543210987};
        stack.memGeom = stack.geom;
        stack.activeWindowKey = 1;
        stack.windows.push_back({.key = 1, .geomY = 1.1234567890123456, .geomH = 500.55555555555554, .memY = 2.2222222222222223, .memH = 333.3333333333333});
        lane.stacks.push_back(stack);
        karta.lanes.push_back(lane);
        repo.emplace(1, karta);

        const auto parsed = deserialize_repository(serialize_repository(repo));
        expect_true(parsed.has_value(), "high-precision layout snapshot round trip parses");
        if (parsed) {
            const auto& restoredStack = parsed->at(1).lanes[0].stacks[0];
            expect_near(restoredStack.geom.x, 12.345678901234567, 1e-13, "double x preserves max_digits10 precision");
            expect_near(restoredStack.geom.w, 1920.1234567890123, 1e-12, "double w preserves max_digits10 precision");
            expect_near(restoredStack.windows[0].geomY, 1.1234567890123456, 1e-14, "window geomY preserves max_digits10 precision");
        }
    }

    // Reject NaN/Inf floats (both v7 and legacy v6).
    expect_true(!deserialize_repository(
                    "VERSION 7\n"
                    "WORKSPACE 1 0 1 1\n"
                    "LANE 0 0 0 1\n"
                    "STACK 2 0 nan 0 100 100 0 0 100 100 0 0\n")
                    .has_value(),
                "layout snapshot v7 rejects NaN coordinates");
    expect_true(!deserialize_repository(
                    "VERSION 7\n"
                    "WORKSPACE 1 0 1 1\n"
                    "LANE 0 0 0 1\n"
                    "STACK 2 0 0 0 inf 100 0 0 100 100 0 0\n")
                    .has_value(),
                "layout snapshot v7 rejects Inf coordinates");
    expect_true(!deserialize_repository(
                    "VERSION 7\n"
                    "WORKSPACE 1 0 1 1\n"
                    "LANE 0 0 0 1\n"
                    "STACK 2 0 0 0 100 100 0 0 100 100 1 1\n"
                    "WINDOW 1 0 -inf 0 100\n")
                    .has_value(),
                "layout snapshot v7 rejects -Inf window geometry");
    expect_true(!deserialize_repository(
                    "VERSION 7\n"
                    "WORKSPACE 1 0 1 1\n"
                    "LANE 0 0 0 0 1\n")
                    .has_value(),
                "layout snapshot v7 rejects retired reorder column on LANE");
    expect_true(!deserialize_repository(
                    "VERSION 7\n"
                    "WORKSPACE 1 0 1 1\n"
                    "LANE 0 0 0 1\n"
                    "STACK 2 0 0 0 0 0 100 100 0 0 100 100 0 0\n")
                    .has_value(),
                "layout snapshot v7 rejects retired columns on STACK");
    expect_true(!deserialize_repository(
                    "VERSION 7\n"
                    "WORKSPACE 1 0 1 1\n"
                    "LANE 0 0 0 1\n"
                    "STACK 2 0 0 0 100 100 0 0 100 100 1 1\n"
                    "WINDOW 1 0 0 100 0 100\n")
                    .has_value(),
                "layout snapshot v7 rejects retired heightMode column on WINDOW");
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "WORKSPACE 1 0 1 6\n"
                    "LANE 0 0 0 0 1\n"
                    "STACK 2 0 0 0 nan 0 100 100 0 0 100 100 0 0\n")
                    .has_value(),
                "layout snapshot v6 rejects NaN coordinates");

    // Reject absurd declared counts (must not OOM) and count mismatches.
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "WORKSPACE 1 0 999999999999 6\n")
                    .has_value(),
                "layout snapshot rejects untrusted huge lane count");
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "WORKSPACE 1 0 2 6\n"
                    "LANE 0 0 0 0 0\n")
                    .has_value(),
                "layout snapshot rejects fewer lanes than declared");
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "WORKSPACE 1 0 1 6\n"
                    "LANE 0 0 0 0 0\n"
                    "LANE 0 0 0 0 0\n")
                    .has_value(),
                "layout snapshot rejects more lanes than declared");
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "WORKSPACE 1 0 1 6\n"
                    "LANE 0 0 0 0 1\n"
                    "STACK 2 0 0 0 0 0 100 100 0 0 100 100 1 2\n"
                    "WINDOW 1 0 0 100 0 100\n")
                    .has_value(),
                "layout snapshot rejects fewer windows than declared");
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "VERSION 6\n")
                    .has_value(),
                "layout snapshot rejects duplicate VERSION");
    expect_true(!deserialize_repository(
                    "VERSION 6\n"
                    "WORKSPACE 1 0 0 6\n"
                    "WORKSPACE 1 0 0 6\n")
                    .has_value(),
                "layout snapshot rejects duplicate WORKSPACE id");
}

void test_karta_workspace_snapshot_hardening() {
    using namespace KartaRepoSnapshot;

    // Duplicate headers/IDs and count mismatches / huge counts.
    expect_true(!deserialize_repository(
                    "VERSION 1\n"
                    "VERSION 1\n"
                    "ACTIVE 0\n")
                    .has_value(),
                "karta workspace snapshot rejects duplicate VERSION");
    expect_true(!deserialize_repository(
                    "VERSION 1\n"
                    "ACTIVE 0\n"
                    "ACTIVE 1\n")
                    .has_value(),
                "karta workspace snapshot rejects duplicate ACTIVE");
    expect_true(!deserialize_repository(
                    "VERSION 1\n"
                    "ACTIVE 0\n"
                    "KARTA 0 0 0 0\n"
                    "KARTA 0 1 0 0\n")
                    .has_value(),
                "karta workspace snapshot rejects duplicate KARTA id");
    expect_true(!deserialize_repository(
                    "VERSION 1\n"
                    "ACTIVE 0\n"
                    "KARTA 0 0 0 999999999\n")
                    .has_value(),
                "karta workspace snapshot rejects untrusted huge member count");
    expect_true(!deserialize_repository(
                    "VERSION 1\n"
                    "ACTIVE 0\n"
                    "KARTA 0 0 0 2\n"
                    "MEMBER 0 1 0\n")
                    .has_value(),
                "karta workspace snapshot rejects fewer MEMBER lines than declared");
    expect_true(!deserialize_repository(
                    "VERSION 1\n"
                    "ACTIVE 0\n"
                    "KARTA 0 0 0 1\n"
                    "MEMBER 0 1 0\n"
                    "MEMBER 1 2 0\n")
                    .has_value(),
                "karta workspace snapshot rejects more MEMBER lines than declared");

    // sync_visible_karta matches a karta that retains disconnected monitor members.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 1;
        repo.kartas = {
            {0, 0, 0, {{0, 1, false}, {1, 2, false}}, false},
            {1, 1, 0, {{0, 3, false}, {1, 4, false}}, true},
        };
        expect_true(sync_visible_karta(repo, {{0, 1, false}}, 1, {1}),
                    "sync_visible_karta matches karta with retained disconnected monitor member");
        expect_eq(repo.activeKartaId, 0, "matched karta becomes active despite retained disconnected monitor");
        expect_eq(repo.kartas.size(), size_t{1}, "unused ephemeral karta is recycled after disconnected-monitor match");
    }

    // fill_monitor_members clamps nextWorkspaceId >= 1, handles INT_MAX, and cleans disconnected duplicates/specials.
    {
        KartaWorkspaceSnapshot karta{
            .kartaId = 1,
            .members = {
                {.monitorId = 5, .workspaceId = 9, .special = false},
                {.monitorId = 5, .workspaceId = 10, .special = false},
                {.monitorId = 6, .workspaceId = -99, .special = true},
            },
        };
        expect_true(fill_monitor_members(karta, {0}, -5),
                    "fill_monitor_members strips disconnected duplicates/specials and fills connected monitor");
        expect_eq(karta.members.size(), size_t{2}, "disconnected duplicate and special entries are removed");
        expect_eq(karta.members[0].monitorId, 0, "connected monitor is filled");
        expect_true(karta.members[0].workspaceId >= 1, "allocated workspace id is always >= 1");
        expect_eq(karta.members[1].monitorId, 5, "first ordinary disconnected member is retained");
        expect_eq(karta.members[1].workspaceId, 9, "first ordinary disconnected member workspace is retained");

        KartaWorkspaceSnapshot emptyKarta{.kartaId = 2, .members = {}};
        expect_true(fill_monitor_members(emptyKarta, {0}, 0), "nextWorkspaceId=0 clamps to >= 1");
        expect_eq(emptyKarta.members[0].workspaceId, 1, "clamped fresh workspace id starts at 1");

        KartaWorkspaceSnapshot maxKarta{
            .kartaId = 3,
            .members = {{.monitorId = 0, .workspaceId = std::numeric_limits<int>::max(), .special = false}},
        };
        expect_true(fill_monitor_members(maxKarta, {0, 1}, std::numeric_limits<int>::max()),
                    "INT_MAX workspaceId allocates without signed overflow");
        expect_eq(maxKarta.members.size(), size_t{2}, "second monitor gets valid fallback id");
        expect_true(maxKarta.members[1].workspaceId >= 1 && maxKarta.members[1].workspaceId < std::numeric_limits<int>::max(),
                    "INT_MAX fallback workspace id is valid positive non-colliding int");
    }

    // make_members_exclusive handles INT_MAX and non-positive nextWorkspaceId safely.
    {
        RepositorySnapshot repo;
        repo.kartas = {
            {0, 0, 0, {{0, std::numeric_limits<int>::max(), false}}},
            {1, 1, 0, {{0, std::numeric_limits<int>::max(), false}}},
        };
        expect_true(make_members_exclusive(repo, 0, 0), "make_members_exclusive handles INT_MAX without overflow");
        expect_eq(repo.kartas[0].members[0].workspaceId, std::numeric_limits<int>::max(), "preferred karta keeps INT_MAX workspace");
        expect_true(repo.kartas[1].members[0].workspaceId >= 1 && repo.kartas[1].members[0].workspaceId != std::numeric_limits<int>::max(),
                    "duplicate INT_MAX member gets valid positive replacement");
    }

    // compact_karta_tiles handles extreme INT_MIN/INT_MAX coordinates without overflow UB.
    {
        RepositorySnapshot repo;
        repo.activeKartaId = 0;
        repo.kartas = {
            {0, std::numeric_limits<int>::max(), 0, {{0, 1, false}}},
            {1, std::numeric_limits<int>::min(), 0, {{0, 2, false}}},
        };
        expect_true(compact_karta_tiles(repo), "extreme coordinate tiles compact safely without overflow");
        expect_eq(static_cast<int64_t>(std::llabs(static_cast<int64_t>(repo.kartas[0].tileX) - static_cast<int64_t>(repo.kartas[1].tileX))),
                  int64_t{1},
                  "extreme coordinate tiles become adjacent after compaction");
    }
}

void test_karta_workspace_snapshot_last_active_order_round_trip() {
    using namespace KartaRepoSnapshot;

    RepositorySnapshot repo;
    repo.activeKartaId = 2;
    repo.kartas = {
        {0, 0, 0, {{0, 1, false}, {1, 2, false}}, false, 12},
        {1, 1, 0, {{0, 3, false}, {1, 4, false}}, false, 47},
        {2, 0, 1, {{0, 5, false}, {1, 6, false}}, false, 48},
    };

    const auto serialized = serialize_repository(repo);
    const auto parsed = deserialize_repository(serialized);
    expect_true(parsed.has_value(), "karta workspace snapshot with lastActiveOrder round-trips cleanly");
    if (!parsed)
        return;

    expect_eq(parsed->activeKartaId, 2, "round-trip keeps activeKartaId");
    expect_eq(parsed->kartas.size(), size_t{3}, "round-trip keeps all kartas");
    expect_eq(parsed->kartas[0].lastActiveOrder, uint64_t{12}, "karta 0 keeps lastActiveOrder");
    expect_eq(parsed->kartas[1].lastActiveOrder, uint64_t{47}, "karta 1 keeps lastActiveOrder");
    expect_eq(parsed->kartas[2].lastActiveOrder, uint64_t{48}, "karta 2 keeps lastActiveOrder");

    // Backward compatibility: 5-token and 6-token KARTA lines default lastActiveOrder to 0.
    const auto legacy6 = deserialize_repository(
        "VERSION 1\n"
        "ACTIVE 0\n"
        "KARTA 0 0 0 1 0\n"
        "MEMBER 0 1 0\n"
        "KARTA 1 1 0 1 1\n"
        "MEMBER 0 2 0\n");
    expect_true(legacy6.has_value(), "6-token KARTA lines without lastActiveOrder parse cleanly");
    if (legacy6) {
        expect_eq(legacy6->kartas[0].lastActiveOrder, uint64_t{0}, "6-token KARTA defaults lastActiveOrder to 0");
        expect_true(legacy6->kartas[1].ephemeral, "6-token KARTA keeps ephemeral flag");
        expect_eq(legacy6->kartas[1].lastActiveOrder, uint64_t{0}, "6-token ephemeral KARTA defaults lastActiveOrder to 0");
    }

    // Reject negative, non-numeric, or extra tokens for lastActiveOrder.
    expect_true(!deserialize_repository("VERSION 1\nACTIVE 0\nKARTA 0 0 0 0 0 -1\n").has_value(),
                "negative lastActiveOrder is rejected");
    expect_true(!deserialize_repository("VERSION 1\nACTIVE 0\nKARTA 0 0 0 0 0 abc\n").has_value(),
                "non-numeric lastActiveOrder is rejected");
    expect_true(!deserialize_repository("VERSION 1\nACTIVE 0\nKARTA 0 0 0 0 0 1 2\n").has_value(),
                "extra tokens after lastActiveOrder are rejected");
}

} // namespace

void run_layout_snapshot_tests() {
    test_snapshot_round_trip();
    test_snapshot_accepts_legacy_lane_format();
    test_snapshot_maps_legacy_width_presets();
    test_snapshot_ignores_removed_grid_state();
    test_snapshot_preserves_mixed_window_key_versions();
    test_snapshot_rejects_invalid_version();
    test_snapshot_rejects_malformed_stack_line();
    test_snapshot_prunes_stale_workspaces();
    test_karta_workspace_snapshot_round_trip();
    test_temporary_karta_lifecycle();
    test_temporary_karta_sync_visible_departure();
    test_karta_tile_compaction_on_removal();
    test_legacy_karta_members_become_exclusive();
    test_karta_members_follow_monitors();
    test_special_members_are_not_exclusive_pages();
    test_karta_workspace_snapshot_rejects_missing_active_line();
    test_layout_snapshot_hardening();
    test_karta_workspace_snapshot_hardening();
    test_karta_workspace_snapshot_last_active_order_round_trip();
}
