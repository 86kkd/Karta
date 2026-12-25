#include "layout_repository.h"

#include <fstream>
#include <string>

#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <spdlog/spdlog.h>

#include "repository_io.h"

namespace KartaLayoutState {

KartaCore::ServiceSlot<WorkspaceLayoutRepository> &repositorySlot() {
    static KartaCore::ServiceSlot<WorkspaceLayoutRepository> slot;
    return slot;
}

WorkspaceLayoutRepository &repository() {
    return repositorySlot().get();
}

WorkspaceLayoutRepository::~WorkspaceLayoutRepository() {
    cancelPendingFlush();
}

void WorkspaceLayoutRepository::initialize() {
    if (initialized_)
        return;

    initialized_ = true;
    loadFromDisk();
}

std::optional<KartaLayoutSnapshot::KartaSnapshot> WorkspaceLayoutRepository::find(int workspaceId) const {
    const auto it = snapshots_.find(workspaceId);
    if (it == snapshots_.end())
        return std::nullopt;
    return it->second;
}

void WorkspaceLayoutRepository::upsert(KartaLayoutSnapshot::KartaSnapshot snapshot) {
    initialize();
    snapshots_[snapshot.workspaceId] = std::move(snapshot);
    scheduleFlush();
}

void WorkspaceLayoutRepository::erase(int workspaceId) {
    initialize();
    if (snapshots_.erase(workspaceId) == 0)
        return;
    scheduleFlush();
}

void WorkspaceLayoutRepository::prune(const std::unordered_set<int> &validWorkspaceIds) {
    initialize();
    if (!KartaLayoutSnapshot::prune_repository(snapshots_, validWorkspaceIds))
        return;
    scheduleFlush();
}

void WorkspaceLayoutRepository::flush() const {
    cancelPendingFlush();
    if (!initialized_)
        return;
    flushToDisk();
}

std::string WorkspaceLayoutRepository::repositoryPath() const {
    return RepositoryIO::runtime_base_dir() + "/karta-layout-" + RepositoryIO::hyprland_instance_signature() + ".state";
}

void WorkspaceLayoutRepository::loadFromDisk() {
    snapshots_.clear();

    std::ifstream input(repositoryPath());
    if (!input.is_open())
        return;

    const std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    const auto parsed = KartaLayoutSnapshot::deserialize_repository(data);
    if (!parsed) {
        spdlog::warn("layout_repository: failed to parse snapshot file path={}", repositoryPath());
        return;
    }

    snapshots_ = *parsed;
    spdlog::info("layout_repository: loaded workspace_count={} path={}", snapshots_.size(), repositoryPath());
}

void WorkspaceLayoutRepository::scheduleFlush() {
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

void WorkspaceLayoutRepository::cancelPendingFlush() const {
    if (!pendingFlushSeq_.has_value())
        return;
    if (g_pEventLoopManager)
        g_pEventLoopManager->removeDoLater(*pendingFlushSeq_);
    pendingFlushSeq_.reset();
}

void WorkspaceLayoutRepository::flushToDisk() const {
    const auto serialized = KartaLayoutSnapshot::serialize_repository(snapshots_);
    if (RepositoryIO::atomic_write_file(repositoryPath(), serialized, "layout_repository"))
        dirty_ = false;
}

} // namespace KartaLayoutState
