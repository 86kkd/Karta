#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <utility>

enum class ActiveLaneSyncPolicy { None, WorkspaceFocus };

struct HandoffState {
    class ScopedWorkspaceFocusSyncSuppression {
    public:
        explicit ScopedWorkspaceFocusSyncSuppression(HandoffState *owner = nullptr, uintptr_t expectedWindowKey = 0)
            : owner_(owner) {
            if (owner_) {
                previousExpectedWindowKey_ = owner_->expectedFocusWindowKey;
                owner_->expectedFocusWindowKey = expectedWindowKey;
                ++owner_->workspaceFocusSyncSuppressionDepth;
            }
        }

        ~ScopedWorkspaceFocusSyncSuppression() {
            release();
        }

        ScopedWorkspaceFocusSyncSuppression(const ScopedWorkspaceFocusSyncSuppression &) = delete;
        ScopedWorkspaceFocusSyncSuppression &operator=(const ScopedWorkspaceFocusSyncSuppression &) = delete;

        ScopedWorkspaceFocusSyncSuppression(ScopedWorkspaceFocusSyncSuppression &&other) noexcept
            : owner_(std::exchange(other.owner_, nullptr)),
              previousExpectedWindowKey_(std::exchange(other.previousExpectedWindowKey_, 0)) {}

        ScopedWorkspaceFocusSyncSuppression &operator=(ScopedWorkspaceFocusSyncSuppression &&other) noexcept {
            if (this != &other) {
                release();
                owner_ = std::exchange(other.owner_, nullptr);
                previousExpectedWindowKey_ = std::exchange(other.previousExpectedWindowKey_, 0);
            }
            return *this;
        }

        void release() {
            if (owner_) {
                if (owner_->workspaceFocusSyncSuppressionDepth > 0) {
                    --owner_->workspaceFocusSyncSuppressionDepth;
                    owner_->expectedFocusWindowKey =
                        owner_->workspaceFocusSyncSuppressionDepth > 0 ? previousExpectedWindowKey_ : 0;
                } else {
                    owner_->expectedFocusWindowKey = 0;
                }
                owner_ = nullptr;
                previousExpectedWindowKey_ = 0;
            }
        }

    private:
        HandoffState *owner_ = nullptr;
        uintptr_t previousExpectedWindowKey_ = 0;
    };

    size_t workspaceFocusSyncSuppressionDepth = 0;
    uintptr_t expectedFocusWindowKey = 0;
    std::unordered_set<uintptr_t> pendingManualCrossMonitorInsertions;

    [[nodiscard]] ScopedWorkspaceFocusSyncSuppression suppressWorkspaceFocusSync(uintptr_t expectedWindowKey = 0) {
        return ScopedWorkspaceFocusSyncSuppression(this, expectedWindowKey);
    }

    bool isWorkspaceFocusSyncSuppressed() const {
        return workspaceFocusSyncSuppressionDepth > 0;
    }

    bool shouldIgnoreFocusChange(uintptr_t windowKey) const {
        return workspaceFocusSyncSuppressionDepth > 0 &&
               (expectedFocusWindowKey == 0 || windowKey != expectedFocusWindowKey);
    }

    ActiveLaneSyncPolicy activeLaneSyncPolicy() const {
        return isWorkspaceFocusSyncSuppressed()
            ? ActiveLaneSyncPolicy::None
            : ActiveLaneSyncPolicy::WorkspaceFocus;
    }

    void rememberManualCrossMonitorInsertion(uintptr_t windowKey) {
        pendingManualCrossMonitorInsertions.insert(windowKey);
    }

    void forgetManualCrossMonitorInsertion(uintptr_t windowKey) {
        pendingManualCrossMonitorInsertions.erase(windowKey);
    }

    bool hasPendingManualCrossMonitorInsertion(uintptr_t windowKey) const {
        return pendingManualCrossMonitorInsertions.contains(windowKey);
    }

    void reset() {
        workspaceFocusSyncSuppressionDepth = 0;
        expectedFocusWindowKey = 0;
        pendingManualCrossMonitorInsertions.clear();
    }
};

namespace KartaLayoutInternal {

// Hidden special workspaces can temporarily leave the karta focused on a blank
// ephemeral lane. These predicates keep that hide/show restoration policy pure
// so focus code only needs to react to a yes/no answer.
inline bool should_mark_special_ephemeral_lane_for_restore(bool workspaceIsSpecial,
                                                           bool workspaceVisible,
                                                           bool activeLaneIsEphemeral,
                                                           bool activeLaneEmpty) {
    return workspaceIsSpecial && !workspaceVisible && activeLaneIsEphemeral && activeLaneEmpty;
}

inline bool should_restore_marked_special_ephemeral_lane(bool workspaceIsSpecial,
                                                         bool workspaceVisible,
                                                         bool restorePending,
                                                         bool activeLaneIsEphemeral,
                                                         bool activeLaneEmpty) {
    return workspaceIsSpecial && workspaceVisible && restorePending && activeLaneIsEphemeral && activeLaneEmpty;
}

} // namespace KartaLayoutInternal
