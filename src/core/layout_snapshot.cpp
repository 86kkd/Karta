#include "layout_snapshot.h"

#include <algorithm>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "snapshot_parse.h"

namespace KartaLayoutSnapshot {
namespace {

using namespace KartaCore::SnapshotParse;

// Before v6 the STACK width column held the OneThird/OneHalf/TwoThirds/Free
// enum. Two thirds has no whole visible-stack count, so it becomes a free
// stack that keeps its stored span.
int visible_stack_width_from_legacy(int legacyWidth) {
    switch (legacyWidth) {
    case 0:
        return 3;
    case 1:
        return 2;
    case 2:
    case 4:
        return 0;
    default:
        return 2;
    }
}

void append_box(std::ostringstream &out, const KartaCore::Box &box) {
    out << box.x << ' ' << box.y << ' ' << box.w << ' ' << box.h;
}

bool parse_box(const std::vector<std::string_view> &tokens, size_t index, KartaCore::Box &box) {
    return index + 3 < tokens.size() &&
           parse_token(tokens[index + 0], box.x) &&
           parse_token(tokens[index + 1], box.y) &&
           parse_token(tokens[index + 2], box.w) &&
           parse_token(tokens[index + 3], box.h);
}

} // namespace

std::string serialize_repository(const RepositorySnapshot &snapshots) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "VERSION " << kFormatVersion << '\n';

    std::vector<int> workspaceIds;
    workspaceIds.reserve(snapshots.size());
    for (const auto &[workspaceId, _] : snapshots)
        workspaceIds.push_back(workspaceId);
    std::sort(workspaceIds.begin(), workspaceIds.end());

    for (const auto workspaceId : workspaceIds) {
        const auto it = snapshots.find(workspaceId);
        if (it == snapshots.end())
            continue;

        const auto &karta = it->second;
        out << "WORKSPACE " << karta.workspaceId << ' ' << karta.activeLaneIndex << ' '
            << karta.lanes.size() << ' ' << (karta.stableWindowKeys ? 1 : 0) << '\n';
        for (const auto &lane : karta.lanes) {
            out << "LANE " << lane.mode << ' ' << (lane.ephemeral ? 1 : 0) << ' '
                << lane.activeStackIndex << ' ' << lane.stacks.size() << '\n';
            for (const auto &stack : lane.stacks) {
                out << "STACK " << stack.width << ' ' << (stack.fullscreened ? 1 : 0) << ' ';
                append_box(out, stack.geom);
                out << ' ';
                append_box(out, stack.memGeom);
                out << ' ' << stack.activeWindowKey << ' ' << stack.windows.size() << '\n';
                for (const auto &window : stack.windows) {
                    out << "WINDOW " << window.key << ' '
                        << window.geomY << ' ' << window.geomH << ' '
                        << window.memY << ' ' << window.memH << '\n';
                }
            }
        }
    }

    return out.str();
}

std::optional<RepositorySnapshot> deserialize_repository(std::string_view data) {
    RepositorySnapshot snapshots;
    std::istringstream input{std::string(data)};
    std::string line;

    size_t remainingLines = count_lines(data);
    bool sawVersion = false;
    int formatVersion = 0;
    KartaSnapshot *currentKarta = nullptr;
    LaneSnapshot *currentLane = nullptr;
    StackSnapshot *currentStack = nullptr;
    size_t expectedLanes = 0;
    size_t expectedStacks = 0;
    size_t expectedWindows = 0;
    int retiredReorder = 0;

    const auto finish_stack = [&]() -> bool {
        if (currentStack && currentStack->windows.size() != expectedWindows)
            return false;
        currentStack = nullptr;
        expectedWindows = 0;
        return true;
    };

    const auto finish_lane = [&]() -> bool {
        if (!finish_stack())
            return false;
        if (currentLane && currentLane->stacks.size() != expectedStacks)
            return false;
        currentLane = nullptr;
        expectedStacks = 0;
        return true;
    };

    const auto finish_karta = [&]() -> bool {
        if (!finish_lane())
            return false;
        if (currentKarta && currentKarta->lanes.size() != expectedLanes)
            return false;
        currentKarta = nullptr;
        expectedLanes = 0;
        return true;
    };

    while (std::getline(input, line)) {
        if (remainingLines > 0)
            --remainingLines;

        const auto tokens = split_tokens(line);
        if (tokens.empty())
            continue;

        if (tokens[0] == "VERSION") {
            int version = 0;
            if (sawVersion ||
                tokens.size() != 2 ||
                !parse_token(tokens[1], version) ||
                version < kLegacyFormatVersion ||
                version > kFormatVersion)
                return std::nullopt;
            formatVersion = version;
            sawVersion = true;
            continue;
        }

        if (!sawVersion)
            return std::nullopt;

        const bool legacyFormat = formatVersion < kCleanV7FormatVersion;

        if (tokens[0] == "WORKSPACE") {
            if (!finish_karta())
                return std::nullopt;

            KartaSnapshot karta;
            size_t laneCount = 0;
            if ((tokens.size() != 4 && tokens.size() != 5) ||
                !parse_token(tokens[1], karta.workspaceId) ||
                !parse_size_token(tokens[2], karta.activeLaneIndex) ||
                !parse_size_token(tokens[3], laneCount) ||
                laneCount > remainingLines ||
                snapshots.contains(karta.workspaceId))
                return std::nullopt;
            if (!legacyFormat) {
                if (tokens.size() == 5) {
                    if (!parse_bool_token(tokens[4], karta.stableWindowKeys))
                        return std::nullopt;
                } else {
                    karta.stableWindowKeys = true;
                }
            } else if (tokens.size() == 5) {
                int kartaVersion = 0;
                if (formatVersion < kStableWindowKeyFormatVersion ||
                    !parse_token(tokens[4], kartaVersion) ||
                    kartaVersion < kLegacyFormatVersion ||
                    kartaVersion > kVisibleStackWidthFormatVersion)
                    return std::nullopt;
                karta.stableWindowKeys = kartaVersion >= kStableWindowKeyFormatVersion;
            } else {
                karta.stableWindowKeys = formatVersion >= kStableWindowKeyFormatVersion;
            }
            karta.lanes.reserve(std::min(laneCount, kMaxReserveHint));
            const auto [it, inserted] = snapshots.emplace(karta.workspaceId, std::move(karta));
            if (!inserted)
                return std::nullopt;
            currentKarta = &it->second;
            expectedLanes = laneCount;
            continue;
        }

        if (tokens[0] == "LANE") {
            if (!currentKarta || !finish_lane())
                return std::nullopt;
            if (currentKarta->lanes.size() >= expectedLanes)
                return std::nullopt;

            LaneSnapshot lane;
            size_t stackCount = 0;
            bool ok = false;
            if (!legacyFormat) {
                ok = tokens.size() == 5 &&
                     parse_token(tokens[1], lane.mode) &&
                     parse_bool_token(tokens[2], lane.ephemeral) &&
                     parse_size_token(tokens[3], lane.activeStackIndex) &&
                     parse_size_token(tokens[4], stackCount);
            } else {
                ok = tokens.size() == 6 &&
                     parse_token(tokens[1], lane.mode) &&
                     parse_token(tokens[2], retiredReorder) &&
                     parse_bool_token(tokens[3], lane.ephemeral) &&
                     parse_size_token(tokens[4], lane.activeStackIndex) &&
                     parse_size_token(tokens[5], stackCount);
            }
            if (!ok || stackCount > remainingLines)
                return std::nullopt;
            lane.stacks.reserve(std::min(stackCount, kMaxReserveHint));
            currentKarta->lanes.push_back(std::move(lane));
            currentLane = &currentKarta->lanes.back();
            expectedStacks = stackCount;
            continue;
        }

        if (tokens[0] == "STACK") {
            if (!currentLane || !finish_stack())
                return std::nullopt;
            if (currentLane->stacks.size() >= expectedStacks)
                return std::nullopt;

            StackSnapshot stack;
            size_t windowCount = 0;
            bool ok = false;
            if (!legacyFormat) {
                ok = tokens.size() == 13 &&
                     parse_token(tokens[1], stack.width) &&
                     parse_bool_token(tokens[2], stack.fullscreened) &&
                     parse_box(tokens, 3, stack.geom) &&
                     parse_box(tokens, 7, stack.memGeom) &&
                     parse_key_token(tokens[11], stack.activeWindowKey) &&
                     parse_size_token(tokens[12], windowCount);
            } else {
                bool retiredMaximized = false;
                ok = tokens.size() == 15 &&
                     parse_token(tokens[1], stack.width) &&
                     parse_token(tokens[2], retiredReorder) &&
                     parse_bool_token(tokens[3], stack.fullscreened) &&
                     parse_bool_token(tokens[4], retiredMaximized) &&
                     parse_box(tokens, 5, stack.geom) &&
                     parse_box(tokens, 9, stack.memGeom) &&
                     parse_key_token(tokens[13], stack.activeWindowKey) &&
                     parse_size_token(tokens[14], windowCount);
            }
            if (!ok || windowCount > remainingLines)
                return std::nullopt;
            if (formatVersion < kVisibleStackWidthFormatVersion)
                stack.width = visible_stack_width_from_legacy(stack.width);
            stack.windows.reserve(std::min(windowCount, kMaxReserveHint));
            currentLane->stacks.push_back(std::move(stack));
            currentStack = &currentLane->stacks.back();
            expectedWindows = windowCount;
            continue;
        }

        if (tokens[0] == "WINDOW") {
            if (!currentStack || currentStack->windows.size() >= expectedWindows)
                return std::nullopt;

            WindowSnapshot window;
            bool ok = false;
            if (!legacyFormat) {
                ok = tokens.size() == 6 &&
                     parse_key_token(tokens[1], window.key) &&
                     parse_token(tokens[2], window.geomY) &&
                     parse_token(tokens[3], window.geomH) &&
                     parse_token(tokens[4], window.memY) &&
                     parse_token(tokens[5], window.memH);
            } else {
                int retiredHeightMode = 0;
                ok = tokens.size() == 7 &&
                     parse_key_token(tokens[1], window.key) &&
                     parse_token(tokens[2], retiredHeightMode) &&
                     parse_token(tokens[3], window.geomY) &&
                     parse_token(tokens[4], window.geomH) &&
                     parse_token(tokens[5], window.memY) &&
                     parse_token(tokens[6], window.memH);
            }
            if (!ok)
                return std::nullopt;
            currentStack->windows.push_back(window);
            continue;
        }

        // Older files (v2..v6) may still carry state from the removed kartagrid
        // layout. Accept those lines so lane state from the same file restores.
        if (tokens[0] == "GRID" || tokens[0] == "GRIDITEM") {
            if (!currentKarta || !legacyFormat || formatVersion < kGridFormatVersion || !finish_lane())
                return std::nullopt;
            continue;
        }

        return std::nullopt;
    }

    if (!sawVersion || !finish_karta())
        return std::nullopt;

    return snapshots;
}

bool prune_repository(RepositorySnapshot &snapshots, const std::unordered_set<int> &validWorkspaceIds) {
    bool changed = false;
    for (auto it = snapshots.begin(); it != snapshots.end();) {
        if (!validWorkspaceIds.contains(it->first)) {
            it = snapshots.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    return changed;
}

} // namespace KartaLayoutSnapshot
