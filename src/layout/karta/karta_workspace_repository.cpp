#include "karta_workspace_repository.h"

#include <algorithm>
#include <fstream>
#include <spdlog/spdlog.h>
#include <string>
#include <tuple>
#include <unordered_set>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/output/Monitor.hpp>

#include "core/core.h"
#include "core/hyprland_runtime.h"
#include "internal.h"
#include "layout_repository.h"
#include "repository_io.h"
#include "workspace_controller_logic.h"

namespace KartaLayoutState {
namespace {

using SnapshotKarta = KartaRepoSnapshot::KartaWorkspaceSnapshot;
using SnapshotMember = KartaRepoSnapshot::MonitorMemberSnapshot;

KartaWorkspaceRecord from_snapshot(const SnapshotKarta& karta) {
    KartaWorkspaceRecord record;
    record.kartaId = karta.kartaId;
    record.tileX = karta.tileX;
    record.tileY = karta.tileY;
    record.ephemeral = karta.ephemeral;
    record.lastActiveOrder = karta.lastActiveOrder;
    record.members.reserve(karta.members.size());
    for (const auto& member : karta.members) {
        record.members.push_back({
            .monitorId = member.monitorId,
            .workspaceId = static_cast<WORKSPACEID>(member.workspaceId),
            .special = member.special,
        });
    }
    std::sort(record.members.begin(), record.members.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.monitorId < rhs.monitorId;
    });
    return record;
}

SnapshotKarta to_snapshot(const KartaWorkspaceRecord& karta) {
    SnapshotKarta snapshot;
    snapshot.kartaId = karta.kartaId;
    snapshot.tileX = karta.tileX;
    snapshot.tileY = karta.tileY;
    snapshot.ephemeral = karta.ephemeral;
    snapshot.lastActiveOrder = karta.lastActiveOrder;
    snapshot.members.reserve(karta.members.size());
    for (const auto& member : karta.members)
        snapshot.members.push_back({
            .monitorId = member.monitorId,
            .workspaceId = static_cast<int>(member.workspaceId),
            .special = member.special,
        });
    std::sort(snapshot.members.begin(), snapshot.members.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.monitorId < rhs.monitorId;
    });
    return snapshot;
}

KartaWorkspaceRecord* find_karta(std::vector<KartaWorkspaceRecord>& kartas, int kartaId) {
    const auto it = std::find_if(kartas.begin(), kartas.end(), [&](const auto& karta) {
        return karta.kartaId == kartaId;
    });
    return it == kartas.end() ? nullptr : &*it;
}

bool snapshot_members_match(const std::vector<SnapshotMember>& lhs,
                            const std::vector<KartaWorkspaceMember>& rhs) {
    if (lhs.size() != rhs.size())
        return false;

    const auto sameElement = [](const SnapshotMember& a, const KartaWorkspaceMember& b) {
        return a.monitorId == b.monitorId &&
               static_cast<WORKSPACEID>(a.workspaceId) == b.workspaceId &&
               a.special == b.special;
    };
    if (std::equal(lhs.begin(), lhs.end(), rhs.begin(), sameElement))
        return true;

    auto sortedLhs = lhs;
    auto sortedRhs = rhs;
    const auto byKey = [](const auto& a, const auto& b) {
        return std::tie(a.monitorId, a.workspaceId, a.special) <
               std::tie(b.monitorId, b.workspaceId, b.special);
    };
    std::sort(sortedLhs.begin(), sortedLhs.end(), byKey);
    std::sort(sortedRhs.begin(), sortedRhs.end(), byKey);
    return std::equal(sortedLhs.begin(), sortedLhs.end(), sortedRhs.begin(), sameElement);
}

WORKSPACEID next_workspace_id(const KartaRepoSnapshot::RepositorySnapshot& snapshot,
                              const std::vector<SyntheticKartaWorkspace>& synthetics = {}) {
    WORKSPACEID maxWorkspaceId = 0;
    if (g_pCompositor) {
        for (const auto& workspaceRef : KartaCore::HyprlandRuntime::workspaces()) {
            const auto workspace = workspaceRef.lock();
            if (!workspace)
                continue;
            maxWorkspaceId = std::max(maxWorkspaceId, KartaCore::HyprlandRuntime::workspaceId(workspace));
        }
    }
    for (const auto& karta : snapshot.kartas) {
        for (const auto& member : karta.members)
            maxWorkspaceId = std::max(maxWorkspaceId, static_cast<WORKSPACEID>(member.workspaceId));
    }
    for (const auto& synthetic : synthetics) {
        for (const auto& member : synthetic.karta.members)
            maxWorkspaceId = std::max(maxWorkspaceId, member.workspaceId);
    }
    return maxWorkspaceId + 1;
}

int next_karta_id(const KartaRepoSnapshot::RepositorySnapshot& snapshot,
                   const std::vector<SyntheticKartaWorkspace>& synthetics = {}) {
    auto nextId = 0;
    for (const auto& karta : snapshot.kartas)
        nextId = std::max(nextId, karta.kartaId + 1);
    for (const auto& synthetic : synthetics)
        nextId = std::max(nextId, synthetic.karta.kartaId + 1);
    return nextId;
}

std::vector<KartaWorkspaceMember> blank_members_for_visible_monitors(const KartaRepoSnapshot::RepositorySnapshot& snapshot,
                                                                     const std::vector<SyntheticKartaWorkspace>& synthetics = {}) {
    std::vector<KartaWorkspaceMember> members;
    if (!g_pCompositor)
        return members;

    auto workspaceId = next_workspace_id(snapshot, synthetics);
    for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
        if (!monitor)
            continue;
        members.push_back({
            .monitorId = static_cast<int>(monitor->m_id),
            .workspaceId = workspaceId++,
            .special = false,
        });
    }
    std::sort(members.begin(), members.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.monitorId < rhs.monitorId;
    });
    return members;
}

void apply_preview_insertion(std::vector<KartaWorkspaceRecord>& kartas, const SyntheticKartaWorkspace& synthetic) {
    std::vector<KartaTileNode> tiles;
    tiles.reserve(kartas.size() + 1);
    for (const auto& karta : kartas) {
        tiles.push_back({
            .kartaId = karta.kartaId,
            .tileX = karta.tileX,
            .tileY = karta.tileY,
            .ephemeral = karta.ephemeral,
            .synthetic = false,
            .lastActiveOrder = karta.lastActiveOrder,
        });
    }

    const auto [targetX, targetY] = applySyntheticTileInsertion(tiles, {
        .kartaId = synthetic.karta.kartaId,
        .anchorKartaId = synthetic.anchorKartaId,
        .direction = synthetic.direction,
        .fallbackTileX = synthetic.karta.tileX,
        .fallbackTileY = synthetic.karta.tileY,
    });

    for (size_t i = 0; i < kartas.size(); ++i) {
        kartas[i].tileX = tiles[i].tileX;
        kartas[i].tileY = tiles[i].tileY;
    }

    auto inserted = synthetic.karta;
    inserted.tileX = targetX;
    inserted.tileY = targetY;
    kartas.push_back(std::move(inserted));
}

void apply_preview_insertions(std::vector<KartaWorkspaceRecord>& kartas, const std::vector<SyntheticKartaWorkspace>& synthetics) {
    for (const auto& synthetic : synthetics)
        apply_preview_insertion(kartas, synthetic);
}

void prune_stale_layout_snapshots(const KartaRepoSnapshot::RepositorySnapshot& snapshot) {
    if (!g_pCompositor || !repositorySlot().hasInstance())
        return;

    std::unordered_set<int> validWorkspaces;
    for (const auto& workspaceRef : KartaCore::HyprlandRuntime::workspaces()) {
        if (const auto workspace = workspaceRef.lock())
            validWorkspaces.insert(static_cast<int>(KartaCore::HyprlandRuntime::workspaceId(workspace)));
    }
    for (const auto& karta : snapshot.kartas) {
        for (const auto& member : karta.members)
            validWorkspaces.insert(member.workspaceId);
    }
    repository().prune(validWorkspaces);
}

} // namespace

KartaCore::ServiceSlot<KartaWorkspaceRepository>& kartaRepositorySlot() {
    static KartaCore::ServiceSlot<KartaWorkspaceRepository> slot;
    return slot;
}

KartaWorkspaceRepository& kartaRepository() {
    return kartaRepositorySlot().get();
}

KartaWorkspaceRepository::~KartaWorkspaceRepository() {
    cancelPendingFlush();
}

void KartaWorkspaceRepository::initialize() {
    if (initialized_)
        return;

    initialized_ = true;
    loadFromDisk();
    prune_stale_layout_snapshots(snapshot_);
    windowOpen_ = Event::bus()->m_events.window.openLate.listen([this](const PHLWINDOW& window) {
        if (window)
            promoteWorkspace(KartaCore::HyprlandRuntime::windowWorkspaceId(window));
    });
    windowClose_ = Event::bus()->m_events.window.close.listen([this](const PHLWINDOW& window) {
        if (window && KartaCore::marksSlot().hasInstance())
            KartaCore::marksRegistry().remove(window);
        reconcileEmptyKartas(transitionDepth_ == 0, window);
    });
    windowMove_ = Event::bus()->m_events.window.moveToWorkspace.listen([this](const PHLWINDOW& window, const PHLWORKSPACE& workspace) {
        std::optional<WORKSPACEID> targetWorkspaceId;
        if (workspace)
            targetWorkspaceId = KartaCore::HyprlandRuntime::workspaceId(workspace);
        else if (window)
            targetWorkspaceId = KartaCore::HyprlandRuntime::windowWorkspaceId(window);
        reconcileEmptyKartas(transitionDepth_ == 0, nullptr, targetWorkspaceId);
    });
    workspaceActive_ = Event::bus()->m_events.workspace.active.listen([this](const PHLWORKSPACE& workspace) {
        handleVisibleWorkspaceChange(workspace);
    });
    windowActive_ = Event::bus()->m_events.window.active.listen([this](const PHLWINDOW& window, Desktop::eFocusReason) {
        if (!window || !window->mapped())
            return;
        handleVisibleWorkspaceChange(window->m_workspace);
    });
}

void KartaWorkspaceRepository::shutdown() {
    windowOpen_.reset();
    windowClose_.reset();
    windowMove_.reset();
    workspaceActive_.reset();
    windowActive_.reset();
    flush();
    initialized_ = false;
}

KartaWorkspaceRepository::ScopedTransition KartaWorkspaceRepository::beginTransition() {
    return ScopedTransition(this);
}

std::vector<int> KartaWorkspaceRepository::occupiedWorkspaceIds(const PHLWINDOW& excludingWindow,
                                                                std::optional<WORKSPACEID> includingWorkspaceId) const {
    std::vector<int> occupied;
    if (g_pCompositor) {
        for (const auto& window : KartaCore::HyprlandRuntime::windows()) {
            if (!window || window == excludingWindow || !window->mapped())
                continue;
            const auto workspace = window->m_workspace;
            if (!workspace || KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace))
                continue;
            const auto workspaceId = KartaCore::HyprlandRuntime::workspaceId(workspace);
            if (workspaceId == WORKSPACE_INVALID)
                continue;
            occupied.push_back(static_cast<int>(workspaceId));
        }
    }
    if (includingWorkspaceId && *includingWorkspaceId != WORKSPACE_INVALID) {
        const auto workspace = KartaCore::HyprlandRuntime::workspaceById(*includingWorkspaceId);
        if (!workspace || !KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace))
            occupied.push_back(static_cast<int>(*includingWorkspaceId));
    }
    return occupied;
}

bool KartaWorkspaceRepository::reconcileEmptyKartas(bool dropInactive,
                                                    const PHLWINDOW& excludingWindow,
                                                    std::optional<WORKSPACEID> includingWorkspaceId,
                                                    bool persist) {
    const bool effectiveDropInactive = dropInactive && !restoreHold_;
    const auto occupied = occupiedWorkspaceIds(excludingWindow, includingWorkspaceId);
    if (!KartaRepoSnapshot::reconcile_temporary_kartas(snapshot_, occupied, effectiveDropInactive))
        return false;

    if (effectiveDropInactive)
        pruneActiveOrderHistory();
    if (persist)
        scheduleFlush();
    if (effectiveDropInactive)
        prune_stale_layout_snapshots(snapshot_);
    return true;
}

void KartaWorkspaceRepository::handleVisibleWorkspaceChange(const PHLWORKSPACE& workspace) {
    if (restoreHold_ || transitionDepth_ > 0 || !workspace || KartaCore::HyprlandRuntime::isSpecialWorkspace(workspace))
        return;

    const auto visible = currentVisibleMembers();
    std::vector<SnapshotMember> visibleSnapshot;
    visibleSnapshot.reserve(visible.size());
    for (const auto& member : visible) {
        visibleSnapshot.push_back({
            .monitorId = member.monitorId,
            .workspaceId = static_cast<int>(member.workspaceId),
            .special = member.special,
        });
    }

    const auto occupied = occupiedWorkspaceIds();
    const auto activatedId = static_cast<int>(KartaCore::HyprlandRuntime::workspaceId(workspace));
    if (KartaRepoSnapshot::sync_visible_karta(snapshot_, visibleSnapshot, activatedId, occupied)) {
        recordActiveKarta(snapshot_.activeKartaId);
        pruneActiveOrderHistory();
        scheduleFlush();
        prune_stale_layout_snapshots(snapshot_);
    }
}

bool KartaWorkspaceRepository::recordActiveKarta(int kartaId) {
    if (kartaId < 0)
        return false;
    if (activeOrderSeq_ > 0) {
        if (const auto it = lastActiveOrderByKarta_.find(kartaId);
            it != lastActiveOrderByKarta_.end() && it->second == activeOrderSeq_)
            return false;
    }
    const auto seq = ++activeOrderSeq_;
    lastActiveOrderByKarta_[kartaId] = seq;
    for (auto& karta : snapshot_.kartas) {
        if (karta.kartaId == kartaId) {
            karta.lastActiveOrder = seq;
            break;
        }
    }
    return true;
}

void KartaWorkspaceRepository::pruneActiveOrderHistory() {
    std::unordered_set<int> liveIds;
    liveIds.reserve(snapshot_.kartas.size());
    for (const auto& karta : snapshot_.kartas)
        liveIds.insert(karta.kartaId);
    std::erase_if(lastActiveOrderByKarta_, [&](const auto& entry) {
        return !liveIds.contains(entry.first);
    });
}

uint64_t KartaWorkspaceRepository::activeOrderFor(int kartaId) const {
    const auto it = lastActiveOrderByKarta_.find(kartaId);
    return it == lastActiveOrderByKarta_.end() ? 0 : it->second;
}

void KartaWorkspaceRepository::promoteWorkspace(WORKSPACEID workspaceId) {
    reconcileEmptyKartas(false, nullptr, workspaceId);
}

void KartaWorkspaceRepository::refreshTemporaryKartas(bool dropInactive) {
    reconcileEmptyKartas(dropInactive);
}

void KartaWorkspaceRepository::flush() const {
    cancelPendingFlush();
    if (!initialized_)
        return;
    flushToDisk();
}

int KartaWorkspaceRepository::activeKartaId() const {
    return snapshot_.activeKartaId;
}

std::vector<KartaWorkspaceRecord> KartaWorkspaceRepository::kartas() const {
    std::vector<KartaWorkspaceRecord> records;
    records.reserve(snapshot_.kartas.size());
    for (const auto& karta : snapshot_.kartas) {
        auto record = from_snapshot(karta);
        record.lastActiveOrder = activeOrderFor(record.kartaId);
        records.push_back(std::move(record));
    }
    return records;
}

std::optional<KartaWorkspaceRecord> KartaWorkspaceRepository::find(int kartaId) const {
    for (const auto& karta : snapshot_.kartas) {
        if (karta.kartaId == kartaId) {
            auto record = from_snapshot(karta);
            record.lastActiveOrder = activeOrderFor(record.kartaId);
            return record;
        }
    }
    return std::nullopt;
}

std::vector<KartaWorkspaceMember> KartaWorkspaceRepository::currentVisibleMembers() const {
    std::vector<KartaWorkspaceMember> members;
    if (!g_pCompositor)
        return members;

    std::vector<KartaRepoSnapshot::MonitorWorkspace> monitors;
    for (const auto& monitor : KartaCore::HyprlandRuntime::monitors()) {
        if (!monitor)
            continue;
        monitors.push_back({
            .monitorId = static_cast<int>(monitor->m_id),
            .workspaceId = static_cast<int>(KartaCore::HyprlandRuntime::activeWorkspaceId(monitor)),
        });
    }

    for (const auto& member : KartaRepoSnapshot::visible_members(std::move(monitors)))
        members.push_back({
            .monitorId = member.monitorId,
            .workspaceId = member.workspaceId,
            .special = member.special,
        });
    return members;
}

int KartaWorkspaceRepository::ensureCurrentVisibleKarta() {
    initialize();
    const auto visible = currentVisibleMembers();
    if (visible.empty())
        return -1;

    for (const auto& karta : snapshot_.kartas) {
        if (snapshot_members_match(karta.members, visible)) {
            const auto id = karta.kartaId;
            const bool activeChanged = snapshot_.activeKartaId != id;
            snapshot_.activeKartaId = id;
            const bool orderChanged = recordActiveKarta(id);
            // Imported native workspace combinations may share an entire
            // monitor. Preserve what is visible and give older groups their
            // own empty backing workspaces before exposing the karta graph.
            const bool exclusiveChanged = KartaRepoSnapshot::make_members_exclusive(
                snapshot_, id, static_cast<int>(next_workspace_id(snapshot_)));
            const bool reconciled = reconcileEmptyKartas(true, nullptr, std::nullopt, false);
            if (activeChanged || orderChanged || exclusiveChanged || reconciled)
                scheduleFlush();
            return id;
        }
    }

    auto records = kartas();
    const auto* active = find_karta(records, snapshot_.activeKartaId);
    const auto nextId = next_karta_id(snapshot_);
    const auto tileY = active ? active->tileY : 0;
    int tileX = 0;
    if (!records.empty()) {
        bool foundOnRow = false;
        int maxRowX = 0;
        for (const auto& record : records) {
            if (record.tileY != tileY)
                continue;
            if (!foundOnRow || record.tileX > maxRowX) {
                maxRowX = record.tileX;
                foundOnRow = true;
            }
        }
        if (foundOnRow) {
            tileX = maxRowX + 1;
        } else {
            tileX = std::max_element(records.begin(), records.end(),
                [](const auto& lhs, const auto& rhs) {
                    return lhs.tileX < rhs.tileX;
                })->tileX + 1;
        }
    }

    const bool hasWindows = std::any_of(visible.begin(), visible.end(), [](const auto& member) {
        const auto workspace = KartaCore::HyprlandRuntime::workspaceById(member.workspaceId);
        return workspace && workspace->getWindowCount() > 0;
    });

    snapshot_.kartas.push_back(to_snapshot({
        .kartaId = nextId,
        .tileX = tileX,
        .tileY = tileY,
        .members = visible,
        .ephemeral = !records.empty() && !hasWindows,
    }));
    snapshot_.activeKartaId = nextId;
    recordActiveKarta(nextId);
    KartaRepoSnapshot::make_members_exclusive(snapshot_, nextId,
                                                   static_cast<int>(next_workspace_id(snapshot_)));
    (void)reconcileEmptyKartas(true, nullptr, std::nullopt, false);
    scheduleFlush();
    return nextId;
}

SyntheticKartaWorkspace KartaWorkspaceRepository::buildSyntheticKarta(Direction direction,
                                                                         int anchorKartaId,
                                                                         const std::vector<SyntheticKartaWorkspace>& existingSynthetics) const {
    auto records = previewKartas(existingSynthetics);
    const auto* anchor = find_karta(records, anchorKartaId);
    if (!anchor)
        anchor = find_karta(records, snapshot_.activeKartaId);
    if (!anchor && !records.empty())
        anchor = &records.front();

    auto synthetic = SyntheticKartaWorkspace{};
    synthetic.anchorKartaId = anchor ? anchor->kartaId : -1;
    synthetic.direction = direction;
    synthetic.karta.ephemeral = true;
    synthetic.karta.kartaId = next_karta_id(snapshot_, existingSynthetics);
    synthetic.karta.members = blank_members_for_visible_monitors(snapshot_, existingSynthetics);
    synthetic.karta.tileX = anchor ? anchor->tileX : 0;
    synthetic.karta.tileY = anchor ? anchor->tileY : 0;
    switch (direction) {
        case Direction::Left:
            synthetic.karta.tileX -= 1;
            break;
        case Direction::Right:
            synthetic.karta.tileX += 1;
            break;
        case Direction::Up:
            synthetic.karta.tileY -= 1;
            break;
        case Direction::Down:
            synthetic.karta.tileY += 1;
            break;
        default:
            break;
    }
    return synthetic;
}

std::vector<KartaWorkspaceRecord> KartaWorkspaceRepository::previewKartas(const std::vector<SyntheticKartaWorkspace>& synthetics) const {
    auto records = kartas();
    apply_preview_insertions(records, synthetics);
    return records;
}

void KartaWorkspaceRepository::commitSyntheticKartas(const std::vector<SyntheticKartaWorkspace>& synthetics, int activeKartaId) {
    initialize();
    auto records = previewKartas(synthetics);
    snapshot_.kartas.clear();
    snapshot_.kartas.reserve(records.size());
    for (const auto& karta : records)
        snapshot_.kartas.push_back(to_snapshot(karta));
    snapshot_.activeKartaId = activeKartaId;
    recordActiveKarta(activeKartaId);
    (void)reconcileEmptyKartas(true, nullptr, std::nullopt, false);
    scheduleFlush();
}

void KartaWorkspaceRepository::markActive(int kartaId) {
    initialize();
    const bool activeChanged = snapshot_.activeKartaId != kartaId;
    snapshot_.activeKartaId = kartaId;
    const bool orderChanged = recordActiveKarta(kartaId);
    const bool reconciled = reconcileEmptyKartas(true, nullptr, std::nullopt, false);
    if (activeChanged || orderChanged || reconciled)
        scheduleFlush();
}

void KartaWorkspaceRepository::ensureKartaHasVisibleMembers(int kartaId) {
    initialize();
    const auto karta = std::find_if(snapshot_.kartas.begin(), snapshot_.kartas.end(), [&](const auto& candidate) {
        return candidate.kartaId == kartaId;
    });
    if (karta == snapshot_.kartas.end())
        return;

    std::vector<int> monitorIds;
    for (const auto& member : currentVisibleMembers())
        monitorIds.push_back(member.monitorId);
    if (!KartaRepoSnapshot::fill_monitor_members(*karta, monitorIds, static_cast<int>(next_workspace_id(snapshot_))))
        return;
    scheduleFlush();
}

void KartaWorkspaceRepository::setRestoreHold(bool hold) {
    initialize();
    restoreHold_ = hold;
}

bool KartaWorkspaceRepository::applyRestoredRepository(KartaRepoSnapshot::RepositorySnapshot snapshot) {
    initialize();
    if (snapshot.kartas.empty())
        return false;

    snapshot_ = std::move(snapshot);
    activeOrderSeq_ = 0;
    lastActiveOrderByKarta_.clear();
    for (const auto& karta : snapshot_.kartas) {
        if (karta.lastActiveOrder > 0) {
            lastActiveOrderByKarta_[karta.kartaId] = karta.lastActiveOrder;
            activeOrderSeq_ = std::max(activeOrderSeq_, karta.lastActiveOrder);
        }
    }
    if (snapshot_.activeKartaId >= 0 && activeOrderFor(snapshot_.activeKartaId) == 0)
        recordActiveKarta(snapshot_.activeKartaId);
    cancelPendingFlush();
    dirty_ = true;
    flushToDisk();
    spdlog::info("karta_repository: applied restored repository karta_count={} active_karta={}",
                 snapshot_.kartas.size(), snapshot_.activeKartaId);
    return true;
}

void KartaWorkspaceRepository::finishRestoreHold() {
    initialize();
    restoreHold_ = false;
    (void)reconcileEmptyKartas(true, nullptr, std::nullopt, false);
    cancelPendingFlush();
    dirty_ = true;
    flushToDisk();
}

std::string KartaWorkspaceRepository::repositoryPath() const {
    return RepositoryIO::runtime_base_dir() + "/karta-" + RepositoryIO::hyprland_instance_signature() + ".state";
}

void KartaWorkspaceRepository::loadFromDisk() {
    snapshot_ = {};

    std::ifstream input(repositoryPath());
    if (!input.is_open())
        return;

    const std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    const auto parsed = KartaRepoSnapshot::deserialize_repository(data);
    if (!parsed) {
        spdlog::warn("karta_repository: failed to parse snapshot file path={}", repositoryPath());
        return;
    }

    snapshot_ = *parsed;
    activeOrderSeq_ = 0;
    lastActiveOrderByKarta_.clear();
    for (const auto& karta : snapshot_.kartas) {
        if (karta.lastActiveOrder > 0) {
            lastActiveOrderByKarta_[karta.kartaId] = karta.lastActiveOrder;
            activeOrderSeq_ = std::max(activeOrderSeq_, karta.lastActiveOrder);
        }
    }
    if (snapshot_.activeKartaId >= 0 && activeOrderFor(snapshot_.activeKartaId) == 0)
        recordActiveKarta(snapshot_.activeKartaId);
    if (KartaRepoSnapshot::compact_karta_tiles(snapshot_))
        scheduleFlush();
    spdlog::info("karta_repository: loaded karta_count={} path={}", snapshot_.kartas.size(), repositoryPath());
}

void KartaWorkspaceRepository::scheduleFlush() {
    dirty_ = true;
    if (!g_pEventLoopManager) {
        flushToDisk();
        return;
    }
    if (pendingFlushSeq_.has_value())
        return;

    pendingFlushSeq_ = g_pEventLoopManager->doLater([this] {
        pendingFlushSeq_.reset();
        if (!initialized_ || !dirty_)
            return;
        flushToDisk();
    });
}

void KartaWorkspaceRepository::cancelPendingFlush() const {
    if (!pendingFlushSeq_.has_value())
        return;
    if (g_pEventLoopManager)
        g_pEventLoopManager->removeDoLater(*pendingFlushSeq_);
    pendingFlushSeq_.reset();
}

void KartaWorkspaceRepository::flushToDisk() const {
    const auto serialized = KartaRepoSnapshot::serialize_repository(snapshot_);
    if (RepositoryIO::atomic_write_file(repositoryPath(), serialized, "karta_repository"))
        dirty_ = false;
}

} // namespace KartaLayoutState
