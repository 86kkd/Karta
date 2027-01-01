#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/karta_workspace_snapshot.h"
#include "core/layout_snapshot.h"
#include "core/types.h"

namespace KartaSession {

constexpr int kFormatVersion = 1;

struct MonitorInfo {
    int         monitorId = -1;
    std::string name;
    std::string description;
    int         x = 0;
    int         y = 0;
    int         w = 0;
    int         h = 0;
    double      scale = 1.0;
};

struct KartaMemberEntry {
    int         monitorId = -1;
    std::string monitorName;
    int         workspaceId = -1;
    bool        special = false;
};

struct KartaEntry {
    int                           kartaId = -1;
    int                           tileX = 0;
    int                           tileY = 0;
    bool                          ephemeral = false;
    std::vector<KartaMemberEntry> members;
};

struct WindowSlot {
    std::string              slotId;
    uintptr_t                stableKey = 0;
    int64_t                  pid = -1;
    std::string              appId;
    std::string              initialAppId;
    std::string              title;
    std::string              initialTitle;
    int                      heightMode = 3; // KartaModel::WindowHeight::One
    double                   geomY = 0.0;
    double                   geomH = 0.0;
    double                   memY = 0.0;
    double                   memH = 0.0;
    std::vector<std::string> marks;
};

struct StackSlot {
    int                     width = 2;
    bool                    fullscreened = false;
    bool                    maximized = false;
    KartaCore::Box          geom;
    KartaCore::Box          memGeom;
    size_t                  activeWindowIndex = 0;
    std::vector<WindowSlot> windows;
};

struct LaneSlot {
    int                    mode = 0;
    bool                   ephemeral = false;
    size_t                 activeStackIndex = 0;
    std::vector<StackSlot> stacks;
};

struct WorkspaceLayoutPlan {
    int                   workspaceId = -1;
    size_t                activeLaneIndex = 0;
    std::vector<LaneSlot> lanes;
};

struct FloatingWindowSlot {
    std::string              slotId;
    uintptr_t                stableKey = 0;
    int64_t                  pid = -1;
    int                      workspaceId = -1;
    bool                     special = false;
    std::string              specialName;
    std::string              appId;
    std::string              initialAppId;
    std::string              title;
    std::string              initialTitle;
    KartaCore::Box           box;
    std::vector<std::string> marks;
};

struct SessionDocument {
    int                              version = kFormatVersion;
    int                              activeKartaId = -1;
    std::string                      focusedMonitorName;
    int                              focusedWorkspaceId = -1;
    std::vector<MonitorInfo>         monitors;
    std::vector<KartaEntry>          kartas;
    std::vector<WorkspaceLayoutPlan> workspaces;
    std::vector<FloatingWindowSlot>  floatingWindows;
};

struct MonitorRemapResult {
    KartaRepoSnapshot::RepositorySnapshot repository;
    std::unordered_map<int, int>          workspaceToMonitorId;
    int                                   focusedMonitorId = -1;
};

enum class MatchTier {
    None = 0,
    AppIdFallback = 1,
    TitleHint = 2,
    ExactTitle = 3,
    Token = 4,
};

struct WindowCandidate {
    uintptr_t   windowKey = 0;
    std::string restoreToken;
    std::string appId;
    std::string initialAppId;
    std::string title;
    std::string initialTitle;
    int         currentWorkspaceId = -1;
    bool        floating = false;
    bool        dialogLike = false;
};

struct SlotAssignment {
    std::string              slotId;
    int                      workspaceId = -1;
    int                      targetMonitorId = -1;
    bool                     floating = false;
    bool                     special = false;
    std::string              specialName;
    KartaCore::Box           floatingBox;
    std::vector<std::string> marks;
    MatchTier                tier = MatchTier::None;
};

struct TitleRematchEntry {
    uintptr_t      windowKey = 0;
    int            previousWorkspaceId = -1;
    SlotAssignment assignment;
};

struct RestoreProgress {
    bool   active = false;
    size_t matchedSlots = 0;
    size_t totalSlots = 0;
};

// Serialize a full session document to JSON for consumption by karta-session CLI.
std::string serialize_session_json(const SessionDocument& doc);

// Serialize/deserialize the compact line-oriented restore plan exchanged with
// the C++ plugin (escaped strings, lossless for Unicode and whitespace).
std::string                    serialize_restore_plan(const SessionDocument& doc);
std::optional<SessionDocument> deserialize_restore_plan(std::string_view text);

// Map saved Karta workspace members onto currently connected monitors by
// connector name first, then monitor ID, then available monitor fallback.
MonitorRemapResult remap_kartas_to_monitors(const SessionDocument&          plan,
                                            const std::vector<MonitorInfo>& liveMonitors);

// Pure state machine tracking asynchronous window arrivals during cross-reboot
// session restore.
class PendingRestoreState {
  public:
    void start(SessionDocument plan, std::unordered_map<int, int> workspaceToMonitorId);
    void clear();

    bool active() const { return active_; }
    const SessionDocument& plan() const { return plan_; }
    const std::unordered_map<int, int>& workspaceToMonitorMap() const { return workspaceToMonitorId_; }
    const std::unordered_set<int>& touchedWorkspaces() const { return touchedWorkspaces_; }
    RestoreProgress progress() const;
    std::vector<std::string> unmatched_slot_ids() const;

    std::optional<SlotAssignment> match_window(const WindowCandidate& candidate);
    std::vector<TitleRematchEntry> match_window_with_rehome(const WindowCandidate& candidate);
    std::optional<SlotAssignment> dialog_target_for_token(const std::string& restoreToken) const;
    std::vector<TitleRematchEntry> rematch_on_title_change(const WindowCandidate& candidate);
    void forget_window(uintptr_t windowKey);

    std::optional<KartaLayoutSnapshot::KartaSnapshot>
    project_workspace_snapshot(int workspaceId, const std::unordered_set<uintptr_t>& liveWindowKeys) const;

  private:
    struct FlatSlot {
        std::string              slotId;
        int                      workspaceId = -1;
        bool                     floating = false;
        bool                     special = false;
        std::string              specialName;
        std::string              appId;
        std::string              initialAppId;
        std::string              title;
        std::string              initialTitle;
        KartaCore::Box           floatingBox;
        std::vector<std::string> marks;
    };

    struct Claim {
        uintptr_t windowKey = 0;
        MatchTier tier = MatchTier::None;
    };

    SlotAssignment make_assignment(const FlatSlot& slot, MatchTier tier) const;
    int            target_monitor_for_workspace(int workspaceId) const;
    const FlatSlot* find_slot(const std::string& slotId) const;

    bool                                        active_ = false;
    SessionDocument                             plan_;
    std::unordered_map<int, int>                workspaceToMonitorId_;
    std::vector<FlatSlot>                       flatSlots_;
    std::unordered_map<std::string, size_t>     slotIndexById_;
    std::unordered_map<std::string, Claim>      claimBySlotId_;
    std::unordered_map<uintptr_t, std::string>  slotIdByWindowKey_;
    std::unordered_set<int>                     touchedWorkspaces_;
};

} // namespace KartaSession
