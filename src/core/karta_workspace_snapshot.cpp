#include "karta_workspace_snapshot.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <locale>
#include <queue>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "snapshot_parse.h"

namespace KartaRepoSnapshot {
namespace {

using namespace KartaCore::SnapshotParse;

constexpr int64_t kIntMin = std::numeric_limits<int>::min();
constexpr int64_t kIntMax = std::numeric_limits<int>::max();

bool fits_in_int(int64_t value) {
    return value >= kIntMin && value <= kIntMax;
}

uint64_t pack_tile_coord(int x, int y) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32U) |
           static_cast<uint64_t>(static_cast<uint32_t>(y));
}

int allocate_workspace_id(int64_t& nextId, std::unordered_set<int>& usedWorkspaceIds) {
    if (nextId < 1)
        nextId = 1;
    while (nextId <= kIntMax) {
        const int candidate = static_cast<int>(nextId++);
        if (usedWorkspaceIds.insert(candidate).second)
            return candidate;
    }
    for (int candidate = 1; candidate < std::numeric_limits<int>::max(); ++candidate) {
        if (usedWorkspaceIds.insert(candidate).second)
            return candidate;
    }
    return std::numeric_limits<int>::max();
}

} // namespace

std::vector<MonitorMemberSnapshot> visible_members(std::vector<MonitorWorkspace> monitors) {
    std::sort(monitors.begin(), monitors.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.monitorId < rhs.monitorId;
    });
    std::vector<MonitorMemberSnapshot> members;
    members.reserve(monitors.size());
    for (const auto& monitor : monitors) {
        if (!members.empty() && members.back().monitorId == monitor.monitorId)
            continue;
        members.push_back({.monitorId = monitor.monitorId, .workspaceId = monitor.workspaceId, .special = false});
    }
    return members;
}

bool fill_monitor_members(KartaWorkspaceSnapshot& karta, const std::vector<int>& monitorIds, int nextWorkspaceId) {
    int64_t nextId = std::max<int64_t>(1, nextWorkspaceId);
    std::unordered_set<int> usedWorkspaceIds;
    usedWorkspaceIds.reserve(karta.members.size() + monitorIds.size());
    for (const auto& member : karta.members) {
        nextId = std::max(nextId, static_cast<int64_t>(member.workspaceId) + 1);
        if (!member.special)
            usedWorkspaceIds.insert(member.workspaceId);
    }

    std::unordered_set<int> covered;
    covered.reserve(karta.members.size() + monitorIds.size());
    std::vector<MonitorMemberSnapshot> members;
    members.reserve(karta.members.size() + monitorIds.size());
    for (const auto& member : karta.members) {
        if (member.special || !covered.insert(member.monitorId).second)
            continue;
        members.push_back(member);
    }
    for (const auto monitorId : monitorIds) {
        if (covered.insert(monitorId).second) {
            const int freshWorkspaceId = allocate_workspace_id(nextId, usedWorkspaceIds);
            members.push_back({.monitorId = monitorId, .workspaceId = freshWorkspaceId, .special = false});
        }
    }

    std::sort(members.begin(), members.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.monitorId < rhs.monitorId;
    });
    const bool changed = members.size() != karta.members.size() ||
        !std::equal(members.begin(), members.end(), karta.members.begin(), [](const auto& lhs, const auto& rhs) {
            return lhs.monitorId == rhs.monitorId && lhs.workspaceId == rhs.workspaceId && lhs.special == rhs.special;
        });
    karta.members = std::move(members);
    return changed;
}

bool make_members_exclusive(RepositorySnapshot& snapshot, int preferredKartaId, int nextWorkspaceId) {
    int64_t nextId = std::max<int64_t>(1, nextWorkspaceId);
    std::unordered_set<int> usedWorkspaceIds;
    for (const auto& karta : snapshot.kartas) {
        for (const auto& member : karta.members) {
            nextId = std::max(nextId, static_cast<int64_t>(member.workspaceId) + 1);
            if (!member.special)
                usedWorkspaceIds.insert(member.workspaceId);
        }
    }

    std::unordered_set<int> owned;
    bool changed = false;
    const auto claim = [&](auto& karta) {
        for (auto& member : karta.members) {
            // Special workspaces are overlays, not ordinary karta pages.
            if (member.special)
                continue;
            if (!owned.insert(member.workspaceId).second) {
                member.workspaceId = allocate_workspace_id(nextId, usedWorkspaceIds);
                owned.insert(member.workspaceId);
                changed = true;
            }
        }
    };
    for (auto& karta : snapshot.kartas)
        if (karta.kartaId == preferredKartaId)
            claim(karta);
    for (auto& karta : snapshot.kartas)
        if (karta.kartaId != preferredKartaId)
            claim(karta);
    return changed;
}

namespace {

bool compress_empty_axes(std::vector<KartaWorkspaceSnapshot>& kartas) {
    bool changed = false;

    std::vector<int> xs;
    std::vector<int> ys;
    xs.reserve(kartas.size());
    ys.reserve(kartas.size());
    for (const auto& karta : kartas) {
        xs.push_back(karta.tileX);
        ys.push_back(karta.tileY);
    }

    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    if (!xs.empty() && static_cast<int64_t>(xs.back()) - static_cast<int64_t>(xs.front()) + 1 != static_cast<int64_t>(xs.size())) {
        for (auto& karta : kartas) {
            const auto idx = static_cast<int>(std::lower_bound(xs.begin(), xs.end(), karta.tileX) - xs.begin());
            if (karta.tileX != idx) {
                karta.tileX = idx;
                changed = true;
            }
        }
    }

    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
    if (!ys.empty() && static_cast<int64_t>(ys.back()) - static_cast<int64_t>(ys.front()) + 1 != static_cast<int64_t>(ys.size())) {
        for (auto& karta : kartas) {
            const auto idx = static_cast<int>(std::lower_bound(ys.begin(), ys.end(), karta.tileY) - ys.begin());
            if (karta.tileY != idx) {
                karta.tileY = idx;
                changed = true;
            }
        }
    }

    return changed;
}

bool close_line_gaps(std::vector<KartaWorkspaceSnapshot>& kartas, size_t anchorIndex) {
    bool changed = false;

    std::vector<int> rows;
    rows.reserve(kartas.size());
    for (const auto& karta : kartas)
        rows.push_back(karta.tileY);
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());

    for (const int rowCoord : rows) {
        std::vector<size_t> indices;
        for (size_t i = 0; i < kartas.size(); ++i) {
            if (kartas[i].tileY == rowCoord)
                indices.push_back(i);
        }
        if (indices.size() <= 1)
            continue;

        std::sort(indices.begin(), indices.end(), [&](size_t lhs, size_t rhs) {
            if (kartas[lhs].tileX != kartas[rhs].tileX)
                return kartas[lhs].tileX < kartas[rhs].tileX;
            return kartas[lhs].kartaId < kartas[rhs].kartaId;
        });

        for (size_t i = 0; i + 1 < indices.size(); ++i) {
            const int64_t diff = static_cast<int64_t>(kartas[indices[i + 1]].tileX) -
                                 static_cast<int64_t>(kartas[indices[i]].tileX);
            if (diff <= 1)
                continue;

            const int64_t gap = diff - 1;
            bool anchorAfterGap = false;
            for (size_t j = i + 1; j < indices.size(); ++j) {
                if (indices[j] == anchorIndex) {
                    anchorAfterGap = true;
                    break;
                }
            }

            if (anchorAfterGap) {
                for (size_t j = 0; j <= i; ++j)
                    kartas[indices[j]].tileX = static_cast<int>(static_cast<int64_t>(kartas[indices[j]].tileX) + gap);
            } else {
                for (size_t j = i + 1; j < indices.size(); ++j)
                    kartas[indices[j]].tileX = static_cast<int>(static_cast<int64_t>(kartas[indices[j]].tileX) - gap);
            }
            changed = true;
        }
    }

    return changed;
}

bool reconnect_components(std::vector<KartaWorkspaceSnapshot>& kartas, size_t anchorIndex) {
    const size_t count = kartas.size();
    if (count <= 1)
        return false;

    std::unordered_map<uint64_t, std::vector<size_t>> coordToIndices;
    coordToIndices.reserve(count);
    for (size_t i = 0; i < count; ++i)
        coordToIndices[pack_tile_coord(kartas[i].tileX, kartas[i].tileY)].push_back(i);

    std::vector<int> component(count, -1);
    int componentCount = 0;
    const auto visitCoord = [&](int64_t x, int64_t y, int compId, std::queue<size_t>& q) {
        if (!fits_in_int(x) || !fits_in_int(y))
            return;
        const auto it = coordToIndices.find(pack_tile_coord(static_cast<int>(x), static_cast<int>(y)));
        if (it == coordToIndices.end())
            return;
        for (const size_t next : it->second) {
            if (component[next] == -1) {
                component[next] = compId;
                q.push(next);
            }
        }
    };

    for (size_t start = 0; start < count; ++start) {
        if (component[start] != -1)
            continue;
        std::queue<size_t> q;
        q.push(start);
        component[start] = componentCount;
        while (!q.empty()) {
            const size_t cur = q.front();
            q.pop();
            const int64_t cx = kartas[cur].tileX;
            const int64_t cy = kartas[cur].tileY;
            visitCoord(cx, cy, componentCount, q);
            visitCoord(cx + 1, cy, componentCount, q);
            visitCoord(cx - 1, cy, componentCount, q);
            visitCoord(cx, cy + 1, componentCount, q);
            visitCoord(cx, cy - 1, componentCount, q);
        }
        ++componentCount;
    }

    if (componentCount <= 1)
        return false;

    const int mainComp = component[anchorIndex];
    size_t bestMain = count;
    size_t bestOther = count;
    int64_t bestDist = std::numeric_limits<int64_t>::max();
    int64_t bestAbsDy = std::numeric_limits<int64_t>::max();

    for (size_t m = 0; m < count; ++m) {
        if (component[m] != mainComp)
            continue;
        for (size_t o = 0; o < count; ++o) {
            if (component[o] == mainComp)
                continue;
            const int64_t absDx = std::llabs(static_cast<int64_t>(kartas[m].tileX) - static_cast<int64_t>(kartas[o].tileX));
            const int64_t absDy = std::llabs(static_cast<int64_t>(kartas[m].tileY) - static_cast<int64_t>(kartas[o].tileY));
            const int64_t dist = absDx + absDy;
            const bool better = dist < bestDist ||
                (dist == bestDist && absDy < bestAbsDy) ||
                (dist == bestDist && absDy == bestAbsDy && bestOther < count &&
                 (kartas[o].kartaId < kartas[bestOther].kartaId ||
                  (kartas[o].kartaId == kartas[bestOther].kartaId && kartas[m].kartaId < kartas[bestMain].kartaId)));
            if (better) {
                bestDist = dist;
                bestAbsDy = absDy;
                bestMain = m;
                bestOther = o;
            }
        }
    }

    if (bestMain >= count || bestOther >= count)
        return false;

    const int otherComp = component[bestOther];
    std::vector<size_t> otherIndices;
    std::unordered_set<uint64_t> nonOtherCoords;
    std::unordered_set<uint64_t> mainCoords;
    nonOtherCoords.reserve(count);
    mainCoords.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto packed = pack_tile_coord(kartas[i].tileX, kartas[i].tileY);
        if (component[i] == otherComp) {
            otherIndices.push_back(i);
        } else {
            nonOtherCoords.insert(packed);
            if (component[i] == mainComp)
                mainCoords.insert(packed);
        }
    }

    const auto canShift = [&](int dx, int dy) {
        for (const size_t idx : otherIndices) {
            const int64_t nx = static_cast<int64_t>(kartas[idx].tileX) + dx;
            const int64_t ny = static_cast<int64_t>(kartas[idx].tileY) + dy;
            if (!fits_in_int(nx) || !fits_in_int(ny))
                return false;
            if (nonOtherCoords.contains(pack_tile_coord(static_cast<int>(nx), static_cast<int>(ny))))
                return false;
        }
        return true;
    };

    const auto applyShift = [&](int dx, int dy) {
        for (const size_t idx : otherIndices) {
            kartas[idx].tileX = static_cast<int>(static_cast<int64_t>(kartas[idx].tileX) + dx);
            kartas[idx].tileY = static_cast<int>(static_cast<int64_t>(kartas[idx].tileY) + dy);
        }
    };

    const int64_t deltaX = static_cast<int64_t>(kartas[bestMain].tileX) - static_cast<int64_t>(kartas[bestOther].tileX);
    const int64_t deltaY = static_cast<int64_t>(kartas[bestMain].tileY) - static_cast<int64_t>(kartas[bestOther].tileY);
    const int stepX = deltaX > 0 ? 1 : (deltaX < 0 ? -1 : 0);
    const int stepY = deltaY > 0 ? 1 : (deltaY < 0 ? -1 : 0);

    // Prefer horizontal shifts first so vertical row relationships stay intact
    // when reconnecting diagonally separated tiles after a corner removal.
    if (stepX != 0 && canShift(stepX, 0)) {
        applyShift(stepX, 0);
        return true;
    }
    if (stepY != 0 && canShift(0, stepY)) {
        applyShift(0, stepY);
        return true;
    }

    // Fallback for blocked multi-tile components: find the nearest valid shift
    // that makes otherComp orthogonally adjacent to mainComp without overlap.
    const auto hasMainAt = [&](int64_t x, int64_t y) {
        return fits_in_int(x) && fits_in_int(y) &&
               mainCoords.contains(pack_tile_coord(static_cast<int>(x), static_cast<int>(y)));
    };
    const auto touchesMain = [&](int dx, int dy) {
        for (const size_t idx : otherIndices) {
            const int64_t nx = static_cast<int64_t>(kartas[idx].tileX) + dx;
            const int64_t ny = static_cast<int64_t>(kartas[idx].tileY) + dy;
            if (hasMainAt(nx + 1, ny) || hasMainAt(nx - 1, ny) ||
                hasMainAt(nx, ny + 1) || hasMainAt(nx, ny - 1))
                return true;
        }
        return false;
    };

    const int maxRadius = static_cast<int>(std::min<size_t>(count * 2 + 2, static_cast<size_t>(kIntMax / 2)));
    for (int radius = 1; radius <= maxRadius; ++radius) {
        for (int absTy = 0; absTy <= radius; ++absTy) {
            const int absTx = radius - absTy;
            const int sxCandidates[2] = {absTx, -absTx};
            const int syCandidates[2] = {absTy, -absTy};
            for (int si = 0; si < (absTx == 0 ? 1 : 2); ++si) {
                for (int sj = 0; sj < (absTy == 0 ? 1 : 2); ++sj) {
                    const int tx = sxCandidates[si];
                    const int ty = syCandidates[sj];
                    if (canShift(tx, ty) && touchesMain(tx, ty)) {
                        applyShift(tx, ty);
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

} // namespace

bool compact_karta_tiles(RepositorySnapshot& snapshot) {
    if (snapshot.kartas.size() <= 1)
        return false;

    std::vector<std::pair<int, int>> original;
    original.reserve(snapshot.kartas.size());
    size_t anchorIndex = 0;
    for (size_t i = 0; i < snapshot.kartas.size(); ++i) {
        original.emplace_back(snapshot.kartas[i].tileX, snapshot.kartas[i].tileY);
        if (snapshot.kartas[i].kartaId == snapshot.activeKartaId)
            anchorIndex = i;
    }

    const int anchorX0 = snapshot.kartas[anchorIndex].tileX;
    const int anchorY0 = snapshot.kartas[anchorIndex].tileY;

    const size_t maxIterations = snapshot.kartas.size() * 4 + 4;
    for (size_t iter = 0; iter < maxIterations; ++iter) {
        bool stepChanged = false;
        stepChanged = compress_empty_axes(snapshot.kartas) || stepChanged;
        // Preserve each row as an independent workspace lane: only close
        // intra-row horizontal gaps; empty rows are already collapsed above.
        stepChanged = close_line_gaps(snapshot.kartas, anchorIndex) || stepChanged;
        stepChanged = reconnect_components(snapshot.kartas, anchorIndex) || stepChanged;
        if (!stepChanged)
            break;
    }

    int64_t minX = snapshot.kartas.front().tileX;
    int64_t maxX = snapshot.kartas.front().tileX;
    int64_t minY = snapshot.kartas.front().tileY;
    int64_t maxY = snapshot.kartas.front().tileY;
    for (const auto& karta : snapshot.kartas) {
        minX = std::min<int64_t>(minX, karta.tileX);
        maxX = std::max<int64_t>(maxX, karta.tileX);
        minY = std::min<int64_t>(minY, karta.tileY);
        maxY = std::max<int64_t>(maxY, karta.tileY);
    }

    const int64_t desiredShiftX = static_cast<int64_t>(anchorX0) - static_cast<int64_t>(snapshot.kartas[anchorIndex].tileX);
    const int64_t desiredShiftY = static_cast<int64_t>(anchorY0) - static_cast<int64_t>(snapshot.kartas[anchorIndex].tileY);
    const int64_t shiftX = std::clamp(desiredShiftX, kIntMin - minX, kIntMax - maxX);
    const int64_t shiftY = std::clamp(desiredShiftY, kIntMin - minY, kIntMax - maxY);
    if (shiftX != 0 || shiftY != 0) {
        for (auto& karta : snapshot.kartas) {
            karta.tileX = static_cast<int>(static_cast<int64_t>(karta.tileX) + shiftX);
            karta.tileY = static_cast<int>(static_cast<int64_t>(karta.tileY) + shiftY);
        }
    }

    for (size_t i = 0; i < snapshot.kartas.size(); ++i) {
        if (snapshot.kartas[i].tileX != original[i].first || snapshot.kartas[i].tileY != original[i].second)
            return true;
    }
    return false;
}

bool reconcile_temporary_kartas(RepositorySnapshot& snapshot, const std::vector<int>& occupiedWorkspaceIds, bool dropInactive) {
    bool changed = false;
    for (auto& karta : snapshot.kartas) {
        const bool occupied = std::any_of(karta.members.begin(), karta.members.end(), [&](const auto& member) {
            return !member.special && std::find(occupiedWorkspaceIds.begin(), occupiedWorkspaceIds.end(), member.workspaceId) != occupiedWorkspaceIds.end();
        });
        const bool shouldBeEphemeral = !occupied;
        if (karta.ephemeral != shouldBeEphemeral) {
            karta.ephemeral = shouldBeEphemeral;
            changed = true;
        }
    }
    if (dropInactive) {
        for (auto it = snapshot.kartas.begin(); it != snapshot.kartas.end() && snapshot.kartas.size() > 1;) {
            if (it->ephemeral && it->kartaId != snapshot.activeKartaId) {
                it = snapshot.kartas.erase(it);
                changed = true;
            } else {
                ++it;
            }
        }
        if (compact_karta_tiles(snapshot))
            changed = true;
    }
    return changed;
}

namespace {

bool member_lists_match_visible(const std::vector<MonitorMemberSnapshot>& kartaMembers,
                                const std::vector<MonitorMemberSnapshot>& visibleMembers) {
    std::unordered_set<int> visibleMonitorIds;
    visibleMonitorIds.reserve(visibleMembers.size());
    for (const auto& member : visibleMembers)
        visibleMonitorIds.insert(member.monitorId);

    std::vector<MonitorMemberSnapshot> filteredKarta;
    filteredKarta.reserve(visibleMembers.size());
    for (const auto& member : kartaMembers) {
        if (visibleMonitorIds.contains(member.monitorId))
            filteredKarta.push_back(member);
    }

    std::vector<MonitorMemberSnapshot> sortedVisible = visibleMembers;
    const auto sortMembers = [](auto& members) {
        std::sort(members.begin(), members.end(), [](const auto& a, const auto& b) {
            if (a.monitorId != b.monitorId)
                return a.monitorId < b.monitorId;
            if (a.workspaceId != b.workspaceId)
                return a.workspaceId < b.workspaceId;
            return a.special < b.special;
        });
    };
    sortMembers(filteredKarta);
    sortMembers(sortedVisible);
    if (filteredKarta.size() != sortedVisible.size())
        return false;
    for (size_t index = 0; index < filteredKarta.size(); ++index) {
        if (filteredKarta[index].monitorId != sortedVisible[index].monitorId ||
            filteredKarta[index].workspaceId != sortedVisible[index].workspaceId ||
            filteredKarta[index].special != sortedVisible[index].special)
            return false;
    }
    return true;
}

bool karta_contains_workspace(const KartaWorkspaceSnapshot& karta, int workspaceId) {
    return std::any_of(karta.members.begin(), karta.members.end(), [&](const auto& member) {
        return !member.special && member.workspaceId == workspaceId;
    });
}

} // namespace

bool sync_visible_karta(RepositorySnapshot& snapshot,
                        const std::vector<MonitorMemberSnapshot>& visibleMembers,
                        std::optional<int> activatedWorkspaceId,
                        const std::vector<int>& occupiedWorkspaceIds) {
    bool changed = reconcile_temporary_kartas(snapshot, occupiedWorkspaceIds, false);

    if (!visibleMembers.empty()) {
        for (const auto& karta : snapshot.kartas) {
            if (member_lists_match_visible(karta.members, visibleMembers)) {
                if (snapshot.activeKartaId != karta.kartaId) {
                    snapshot.activeKartaId = karta.kartaId;
                    changed = true;
                }
                return reconcile_temporary_kartas(snapshot, occupiedWorkspaceIds, true) || changed;
            }
        }
    }

    const auto activeIt = std::find_if(snapshot.kartas.begin(), snapshot.kartas.end(), [&](const auto& karta) {
        return karta.kartaId == snapshot.activeKartaId;
    });
    if (activeIt == snapshot.kartas.end() || !activeIt->ephemeral)
        return changed;

    if (activatedWorkspaceId && karta_contains_workspace(*activeIt, *activatedWorkspaceId))
        return changed;

    if (snapshot.kartas.size() <= 1)
        return changed;

    snapshot.kartas.erase(activeIt);
    changed = true;

    int nextActiveId = -1;
    if (activatedWorkspaceId) {
        for (const auto& karta : snapshot.kartas) {
            if (karta_contains_workspace(karta, *activatedWorkspaceId)) {
                nextActiveId = karta.kartaId;
                break;
            }
        }
    }
    snapshot.activeKartaId = nextActiveId;
    return reconcile_temporary_kartas(snapshot, occupiedWorkspaceIds, true) || changed;
}

std::string serialize_repository(const RepositorySnapshot& snapshot) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "VERSION " << snapshot.version << '\n';
    out << "ACTIVE " << snapshot.activeKartaId << '\n';
    for (const auto& karta : snapshot.kartas) {
        out << "KARTA " << karta.kartaId << ' ' << karta.tileX << ' ' << karta.tileY << ' '
            << karta.members.size() << ' ' << (karta.ephemeral ? 1 : 0) << ' ' << karta.lastActiveOrder << '\n';
        for (const auto& member : karta.members)
            out << "MEMBER " << member.monitorId << ' ' << member.workspaceId << ' ' << (member.special ? 1 : 0) << '\n';
    }
    return out.str();
}

std::optional<RepositorySnapshot> deserialize_repository(std::string_view data) {
    RepositorySnapshot snapshot;
    std::istringstream input{std::string(data)};
    std::string line;
    size_t remainingLines = count_lines(data);
    auto* currentKarta = static_cast<KartaWorkspaceSnapshot*>(nullptr);
    size_t expectedMembers = 0;
    std::unordered_set<int> seenKartaIds;
    bool sawVersion = false;
    bool sawActive = false;

    const auto finish_karta = [&]() -> bool {
        if (currentKarta && currentKarta->members.size() != expectedMembers)
            return false;
        currentKarta = nullptr;
        expectedMembers = 0;
        return true;
    };

    while (std::getline(input, line)) {
        if (remainingLines > 0)
            --remainingLines;

        const auto tokens = split_tokens(line);
        if (tokens.empty())
            continue;

        if (tokens[0] == "VERSION") {
            if (sawVersion || tokens.size() != 2 || !parse_token(tokens[1], snapshot.version) || snapshot.version != kFormatVersion)
                return std::nullopt;
            sawVersion = true;
            continue;
        }

        if (!sawVersion)
            return std::nullopt;

        if (tokens[0] == "ACTIVE") {
            if (sawActive || !finish_karta() || tokens.size() != 2 || !parse_token(tokens[1], snapshot.activeKartaId))
                return std::nullopt;
            sawActive = true;
            continue;
        }

        if (tokens[0] == "KARTA") {
            if (!finish_karta())
                return std::nullopt;

            KartaWorkspaceSnapshot karta;
            int memberCount = 0;
            if ((tokens.size() != 5 && tokens.size() != 6 && tokens.size() != 7) ||
                (tokens.size() >= 6 && !parse_bool_token(tokens[5], karta.ephemeral)) ||
                (tokens.size() == 7 && !parse_u64_token(tokens[6], karta.lastActiveOrder)) ||
                !parse_token(tokens[1], karta.kartaId) ||
                !parse_token(tokens[2], karta.tileX) ||
                !parse_token(tokens[3], karta.tileY) ||
                !parse_token(tokens[4], memberCount) ||
                memberCount < 0 ||
                static_cast<size_t>(memberCount) > remainingLines ||
                !seenKartaIds.insert(karta.kartaId).second)
                return std::nullopt;
            karta.members.reserve(std::min(static_cast<size_t>(memberCount), kMaxReserveHint));
            snapshot.kartas.push_back(std::move(karta));
            currentKarta = &snapshot.kartas.back();
            expectedMembers = static_cast<size_t>(memberCount);
            continue;
        }

        if (tokens[0] == "MEMBER") {
            if (!currentKarta || currentKarta->members.size() >= expectedMembers)
                return std::nullopt;

            MonitorMemberSnapshot member;
            if (tokens.size() != 4 ||
                !parse_token(tokens[1], member.monitorId) ||
                !parse_token(tokens[2], member.workspaceId) ||
                !parse_bool_token(tokens[3], member.special))
                return std::nullopt;
            currentKarta->members.push_back(member);
            continue;
        }

        return std::nullopt;
    }

    if (!sawVersion || !sawActive || !finish_karta())
        return std::nullopt;

    return snapshot;
}

} // namespace KartaRepoSnapshot
