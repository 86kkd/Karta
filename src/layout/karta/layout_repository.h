#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>

#include "core/layout_snapshot.h"
#include "core/service_slot.h"

namespace KartaLayoutState {

class WorkspaceLayoutRepository {
public:
    ~WorkspaceLayoutRepository();

    void initialize();
    void flush() const;

    std::optional<KartaLayoutSnapshot::KartaSnapshot> find(int workspaceId) const;
    void upsert(KartaLayoutSnapshot::KartaSnapshot snapshot);
    void erase(int workspaceId);
    void prune(const std::unordered_set<int> &validWorkspaceIds);

private:
    std::string repositoryPath() const;
    void loadFromDisk();
    void scheduleFlush();
    void cancelPendingFlush() const;
    void flushToDisk() const;

    bool initialized_ = false;
    mutable bool dirty_ = false;
    mutable std::optional<uint64_t> pendingFlushSeq_;
    KartaLayoutSnapshot::RepositorySnapshot snapshots_;
};

KartaCore::ServiceSlot<WorkspaceLayoutRepository> &repositorySlot();
WorkspaceLayoutRepository &repository();

} // namespace KartaLayoutState
