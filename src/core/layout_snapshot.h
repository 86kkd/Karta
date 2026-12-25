#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "types.h"

namespace KartaLayoutSnapshot {

constexpr int kLegacyFormatVersion = 1;
constexpr int kGridFormatVersion = 2;
constexpr int kGridModeFormatVersion = 3;
constexpr int kFullscreenFormatVersion = 4;
constexpr int kStableWindowKeyFormatVersion = 5;
constexpr int kVisibleStackWidthFormatVersion = 6;
constexpr int kCleanV7FormatVersion = 7;
constexpr int kFormatVersion = kCleanV7FormatVersion;

struct WindowSnapshot {
    uintptr_t key = 0;
    double    geomY = 0.0;
    double    geomH = 0.0;
    double    memY = 0.0;
    double    memH = 0.0;
};

struct StackSnapshot {
    // Visible-stack count (`workarea / n`), or 0 for a free-width stack.
    int                          width = 0;
    bool                         fullscreened = false;
    KartaCore::Box               geom;
    KartaCore::Box               memGeom;
    uintptr_t                    activeWindowKey = 0;
    std::vector<WindowSnapshot>  windows;
};

struct LaneSnapshot {
    int                         mode = 0;
    bool                        ephemeral = false;
    size_t                      activeStackIndex = 0;
    std::vector<StackSnapshot>  stacks;
};

struct KartaSnapshot {
    bool                       stableWindowKeys = true;
    int                        workspaceId = -1;
    size_t                     activeLaneIndex = 0;
    std::vector<LaneSnapshot>  lanes;
};

using RepositorySnapshot = std::unordered_map<int, KartaSnapshot>;

std::string serialize_repository(const RepositorySnapshot &snapshots);
std::optional<RepositorySnapshot> deserialize_repository(std::string_view data);
bool prune_repository(RepositorySnapshot &snapshots, const std::unordered_set<int> &validWorkspaceIds);

} // namespace KartaLayoutSnapshot
