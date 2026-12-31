#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace KartaRepoSnapshot {

constexpr int kFormatVersion = 1;

// A Karta Workspace is one whole multi-monitor desktop: exactly one ordinary
// Hyprland workspace per monitor. Windows still belong to those workspaces;
// the karta only groups them so they can be switched together.
struct MonitorMemberSnapshot {
    int  monitorId = -1;
    int  workspaceId = -1;
    // Only older state files carry special members; new members never do.
    bool special = false;
};

struct KartaWorkspaceSnapshot {
    int                               kartaId = -1;
    int                               tileX = 0;
    int                               tileY = 0;
    std::vector<MonitorMemberSnapshot> members;
    bool                              ephemeral = false;
    uint64_t                          lastActiveOrder = 0;
};

struct RepositorySnapshot {
    int                                version = kFormatVersion;
    int                                activeKartaId = -1;
    std::vector<KartaWorkspaceSnapshot> kartas;
};

// Ordinary (non-special) workspace a monitor currently shows.
struct MonitorWorkspace {
    int monitorId = -1;
    int workspaceId = -1;
};

// Members for the desktop on screen right now. A special workspace opened on
// top of a monitor is an overlay, so callers pass the ordinary workspace under
// it and the result never contains special members.
std::vector<MonitorMemberSnapshot> visible_members(std::vector<MonitorWorkspace> monitors);

// Give a karta exactly one ordinary member per connected monitor: special and
// duplicate entries are dropped and missing monitors get fresh workspace IDs.
// Members of disconnected monitors are kept for when the monitor returns.
bool fill_monitor_members(KartaWorkspaceSnapshot& karta, const std::vector<int>& monitorIds, int nextWorkspaceId);

// Preserve the visible karta; replace other references to the same ordinary
// workspace with fresh IDs. No windows or compositor workspaces are mutated.
bool make_members_exclusive(RepositorySnapshot& snapshot, int preferredKartaId, int nextWorkspaceId);

// Compact relative (tileX, tileY) coordinates after removals so rows, columns,
// and connected components remain contiguous without holes while keeping the
// active karta anchored in place.
bool compact_karta_tiles(RepositorySnapshot& snapshot);

// Mark empty kartas as ephemeral, promote occupied ones, and recycle empty
// inactive kartas while always retaining at least one karta.
bool reconcile_temporary_kartas(RepositorySnapshot& snapshot, const std::vector<int>& occupiedWorkspaceIds, bool dropInactive);

// Synchronize active karta and discard an unused temporary karta when visible
// workspaces change outside a controlled karta switch (for example via native
// workspace commands, marks_visit, or external window focus).
bool sync_visible_karta(RepositorySnapshot& snapshot,
                        const std::vector<MonitorMemberSnapshot>& visibleMembers,
                        std::optional<int> activatedWorkspaceId,
                        const std::vector<int>& occupiedWorkspaceIds);

std::string                      serialize_repository(const RepositorySnapshot& snapshot);
std::optional<RepositorySnapshot> deserialize_repository(std::string_view data);

} // namespace KartaRepoSnapshot
