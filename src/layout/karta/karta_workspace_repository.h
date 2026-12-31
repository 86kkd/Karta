#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <hyprland/src/SharedDefs.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/helpers/signal/Signal.hpp>

#include "core/karta_workspace_snapshot.h"
#include "core/direction.h"
#include "core/service_slot.h"
#include "core/types.h"

namespace KartaLayoutState {

struct KartaWorkspaceMember {
    int         monitorId = -1;
    WORKSPACEID workspaceId = static_cast<WORKSPACEID>(-1);
    bool        special = false;
};

struct KartaWorkspaceRecord {
    int                                kartaId = -1;
    int                                tileX = 0;
    int                                tileY = 0;
    std::vector<KartaWorkspaceMember> members;
    bool                               ephemeral = false;
    uint64_t                           lastActiveOrder = 0;
};

struct SyntheticKartaWorkspace {
    KartaWorkspaceRecord karta;
    int                   anchorKartaId = -1;
    Direction             direction = Direction::Right;
};

class KartaWorkspaceRepository {
  public:
    class ScopedTransition {
      public:
        explicit ScopedTransition(KartaWorkspaceRepository* owner) : owner_(owner) {
            if (owner_)
                ++owner_->transitionDepth_;
        }
        ~ScopedTransition() {
            if (owner_ && owner_->transitionDepth_ > 0)
                --owner_->transitionDepth_;
        }
        ScopedTransition(const ScopedTransition&) = delete;
        ScopedTransition& operator=(const ScopedTransition&) = delete;
        ScopedTransition(ScopedTransition&& other) noexcept : owner_(other.owner_) {
            other.owner_ = nullptr;
        }
        ScopedTransition& operator=(ScopedTransition&& other) noexcept {
            if (this != &other) {
                if (owner_ && owner_->transitionDepth_ > 0)
                    --owner_->transitionDepth_;
                owner_ = other.owner_;
                other.owner_ = nullptr;
            }
            return *this;
        }

      private:
        KartaWorkspaceRepository* owner_ = nullptr;
    };

    ~KartaWorkspaceRepository();

    void initialize();
    void flush() const;
    void shutdown();
    [[nodiscard]] ScopedTransition beginTransition();
    void refreshTemporaryKartas(bool dropInactive = false);
    void promoteWorkspace(WORKSPACEID workspaceId);

    int activeKartaId() const;
    std::vector<KartaWorkspaceRecord> kartas() const;
    std::optional<KartaWorkspaceRecord> find(int kartaId) const;

    std::vector<KartaWorkspaceMember> currentVisibleMembers() const;
    int ensureCurrentVisibleKarta();

    SyntheticKartaWorkspace buildSyntheticKarta(Direction direction,
                                                 int anchorKartaId,
                                                 const std::vector<SyntheticKartaWorkspace>& existingSynthetics = {}) const;
    std::vector<KartaWorkspaceRecord> previewKartas(const std::vector<SyntheticKartaWorkspace>& synthetics = {}) const;
    void commitSyntheticKartas(const std::vector<SyntheticKartaWorkspace>& synthetics, int activeKartaId);

    void markActive(int kartaId);
    void ensureKartaHasVisibleMembers(int kartaId);

    // Cross-reboot session restore helpers. While `restoreHold` is active,
    // empty kartas awaiting restored windows are never pruned or collapsed.
    void setRestoreHold(bool hold);
    bool restoreHold() const { return restoreHold_; }
    bool applyRestoredRepository(KartaRepoSnapshot::RepositorySnapshot snapshot);
    void finishRestoreHold();

  private:
    std::string repositoryPath() const;
    std::vector<int> occupiedWorkspaceIds(const PHLWINDOW& excludingWindow = nullptr,
                                          std::optional<WORKSPACEID> includingWorkspaceId = std::nullopt) const;
    bool reconcileEmptyKartas(bool dropInactive,
                              const PHLWINDOW& excludingWindow = nullptr,
                              std::optional<WORKSPACEID> includingWorkspaceId = std::nullopt,
                              bool persist = true);
    void handleVisibleWorkspaceChange(const PHLWORKSPACE& workspace);
    bool recordActiveKarta(int kartaId);
    void pruneActiveOrderHistory();
    uint64_t activeOrderFor(int kartaId) const;
    void loadFromDisk();
    void scheduleFlush();
    void cancelPendingFlush() const;
    void flushToDisk() const;

    CHyprSignalListener windowOpen_;
    CHyprSignalListener windowClose_;
    CHyprSignalListener windowMove_;
    CHyprSignalListener workspaceActive_;
    CHyprSignalListener windowActive_;
    int transitionDepth_ = 0;
    bool initialized_ = false;
    bool restoreHold_ = false;
    mutable bool dirty_ = false;
    mutable std::optional<uint64_t> pendingFlushSeq_;
    uint64_t activeOrderSeq_ = 0;
    std::unordered_map<int, uint64_t> lastActiveOrderByKarta_;
    KartaRepoSnapshot::RepositorySnapshot snapshot_;
};

KartaCore::ServiceSlot<KartaWorkspaceRepository>& kartaRepositorySlot();
KartaWorkspaceRepository& kartaRepository();

} // namespace KartaLayoutState
