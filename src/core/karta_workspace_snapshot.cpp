#include "karta_workspace_snapshot.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <queue>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace KartaRepoSnapshot {

std::vector<MonitorMemberSnapshot> visible_members(std::vector<MonitorWorkspace> monitors) {
    std::sort(monitors.begin(), monitors.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.monitorId < rhs.monitorId;
    });
    std::vector<MonitorMemberSnapshot> members;
    members.reserve(monitors.size());
    for (const auto& monitor : monitors)
        members.push_back({.monitorId = monitor.monitorId, .workspaceId = monitor.workspaceId, .special = false});
    return members;
}

bool fill_monitor_members(KartaWorkspaceSnapshot& karta, const std::vector<int>& monitorIds, int nextWorkspaceId) {
    for (const auto& member : karta.members)
        nextWorkspaceId = std::max(nextWorkspaceId, member.workspaceId + 1);

    const auto connected = [&](int monitorId) {
        return std::find(monitorIds.begin(), monitorIds.end(), monitorId) != monitorIds.end();
    };
    std::unordered_set<int> covered;
    std::vector<MonitorMemberSnapshot> members;
    members.reserve(karta.members.size() + monitorIds.size());
    for (const auto& member : karta.members) {
        if (connected(member.monitorId) && (member.special || covered.contains(member.monitorId)))
            continue;
        covered.insert(member.monitorId);
        members.push_back(member);
    }
    for (const auto monitorId : monitorIds) {
        if (covered.insert(monitorId).second)
            members.push_back({.monitorId = monitorId, .workspaceId = nextWorkspaceId++, .special = false});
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
    for (const auto& karta : snapshot.kartas)
        for (const auto& member : karta.members)
            nextWorkspaceId = std::max(nextWorkspaceId, member.workspaceId + 1);

    std::unordered_set<int> owned;
    bool changed = false;
    const auto claim = [&](auto& karta) {
        for (auto& member : karta.members) {
            // Special workspaces are overlays, not ordinary karta pages.
            if (member.special)
                continue;
            if (!owned.insert(member.workspaceId).second) {
                member.workspaceId = nextWorkspaceId++;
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

bool close_line_gaps(std::vector<KartaWorkspaceSnapshot>& kartas, size_t anchorIndex, bool vertical) {
    bool changed = false;
    const auto primary = [&](size_t idx) -> int& {
        return vertical ? kartas[idx].tileY : kartas[idx].tileX;
    };
    const auto secondary = [&](size_t idx) -> int {
        return vertical ? kartas[idx].tileX : kartas[idx].tileY;
    };

    std::vector<int> lines;
    lines.reserve(kartas.size());
    for (size_t i = 0; i < kartas.size(); ++i)
        lines.push_back(secondary(i));
    std::sort(lines.begin(), lines.end());
    lines.erase(std::unique(lines.begin(), lines.end()), lines.end());

    for (const int lineCoord : lines) {
        std::vector<size_t> indices;
        for (size_t i = 0; i < kartas.size(); ++i) {
            if (secondary(i) == lineCoord)
                indices.push_back(i);
        }
        if (indices.size() <= 1)
            continue;

        std::sort(indices.begin(), indices.end(), [&](size_t lhs, size_t rhs) {
            if (primary(lhs) != primary(rhs))
                return primary(lhs) < primary(rhs);
            return kartas[lhs].kartaId < kartas[rhs].kartaId;
        });

        for (size_t i = 0; i + 1 < indices.size(); ++i) {
            const int64_t diff = static_cast<int64_t>(primary(indices[i + 1])) - static_cast<int64_t>(primary(indices[i]));
            if (diff <= 1)
                continue;

            const int gap = static_cast<int>(diff - 1);
            bool anchorAfterGap = false;
            for (size_t j = i + 1; j < indices.size(); ++j) {
                if (indices[j] == anchorIndex) {
                    anchorAfterGap = true;
                    break;
                }
            }

            if (anchorAfterGap) {
                for (size_t j = 0; j <= i; ++j)
                    primary(indices[j]) += gap;
            } else {
                for (size_t j = i + 1; j < indices.size(); ++j)
                    primary(indices[j]) -= gap;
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

    std::vector<int> component(count, -1);
    int componentCount = 0;
    for (size_t start = 0; start < count; ++start) {
        if (component[start] != -1)
            continue;
        std::queue<size_t> q;
        q.push(start);
        component[start] = componentCount;
        while (!q.empty()) {
            const size_t cur = q.front();
            q.pop();
            for (size_t next = 0; next < count; ++next) {
                if (component[next] != -1)
                    continue;
                const int64_t dist = std::llabs(static_cast<int64_t>(kartas[cur].tileX) - static_cast<int64_t>(kartas[next].tileX)) +
                                     std::llabs(static_cast<int64_t>(kartas[cur].tileY) - static_cast<int64_t>(kartas[next].tileY));
                if (dist <= 1) {
                    component[next] = componentCount;
                    q.push(next);
                }
            }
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
    for (size_t i = 0; i < count; ++i) {
        if (component[i] == otherComp)
            otherIndices.push_back(i);
    }

    const auto canShift = [&](int dx, int dy) {
        for (const size_t idx : otherIndices) {
            const int64_t nx = static_cast<int64_t>(kartas[idx].tileX) + dx;
            const int64_t ny = static_cast<int64_t>(kartas[idx].tileY) + dy;
            for (size_t other = 0; other < count; ++other) {
                if (component[other] == otherComp)
                    continue;
                if (kartas[other].tileX == nx && kartas[other].tileY == ny)
                    return false;
            }
        }
        return true;
    };

    const auto applyShift = [&](int dx, int dy) {
        for (const size_t idx : otherIndices) {
            kartas[idx].tileX += dx;
            kartas[idx].tileY += dy;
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
    const auto touchesMain = [&](int dx, int dy) {
        for (const size_t idx : otherIndices) {
            const int64_t nx = static_cast<int64_t>(kartas[idx].tileX) + dx;
            const int64_t ny = static_cast<int64_t>(kartas[idx].tileY) + dy;
            for (size_t m = 0; m < count; ++m) {
                if (component[m] != mainComp)
                    continue;
                const int64_t dist = std::llabs(nx - kartas[m].tileX) + std::llabs(ny - kartas[m].tileY);
                if (dist == 1)
                    return true;
            }
        }
        return false;
    };

    const int maxRadius = static_cast<int>(count) * 2 + 2;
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
        stepChanged = close_line_gaps(snapshot.kartas, anchorIndex, false) || stepChanged;
        stepChanged = reconnect_components(snapshot.kartas, anchorIndex) || stepChanged;
        if (!stepChanged)
            break;
    }

    const int shiftX = anchorX0 - snapshot.kartas[anchorIndex].tileX;
    const int shiftY = anchorY0 - snapshot.kartas[anchorIndex].tileY;
    if (shiftX != 0 || shiftY != 0) {
        for (auto& karta : snapshot.kartas) {
            karta.tileX += shiftX;
            karta.tileY += shiftY;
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

bool member_lists_match(std::vector<MonitorMemberSnapshot> lhs, std::vector<MonitorMemberSnapshot> rhs) {
    const auto sortMembers = [](auto& members) {
        std::sort(members.begin(), members.end(), [](const auto& a, const auto& b) {
            if (a.monitorId != b.monitorId)
                return a.monitorId < b.monitorId;
            if (a.workspaceId != b.workspaceId)
                return a.workspaceId < b.workspaceId;
            return a.special < b.special;
        });
    };
    sortMembers(lhs);
    sortMembers(rhs);
    if (lhs.size() != rhs.size())
        return false;
    for (size_t index = 0; index < lhs.size(); ++index) {
        if (lhs[index].monitorId != rhs[index].monitorId ||
            lhs[index].workspaceId != rhs[index].workspaceId ||
            lhs[index].special != rhs[index].special)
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
            if (member_lists_match(karta.members, visibleMembers)) {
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

namespace {

template <typename T>
bool parse_token(std::string_view token, T& out);

template <>
bool parse_token<int>(std::string_view token, int& out) {
    const auto* begin = token.data();
    const auto* end = token.data() + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, out);
    return ec == std::errc{} && ptr == end;
}

bool parse_bool_token(std::string_view token, bool& out) {
    int value = 0;
    if (!parse_token(token, value))
        return false;
    if (value != 0 && value != 1)
        return false;
    out = value != 0;
    return true;
}

std::vector<std::string_view> split_tokens(std::string_view line) {
    std::vector<std::string_view> tokens;
    size_t start = 0;
    while (start < line.size()) {
        const auto first = line.find_first_not_of(" \t\r", start);
        if (first == std::string_view::npos)
            break;
        const auto last = line.find_first_of(" \t\r", first);
        if (last == std::string_view::npos) {
            tokens.push_back(line.substr(first));
            break;
        }
        tokens.push_back(line.substr(first, last - first));
        start = last + 1;
    }
    return tokens;
}

} // namespace

std::string serialize_repository(const RepositorySnapshot& snapshot) {
    std::ostringstream out;
    out << "VERSION " << snapshot.version << '\n';
    out << "ACTIVE " << snapshot.activeKartaId << '\n';
    for (const auto& karta : snapshot.kartas) {
        out << "KARTA " << karta.kartaId << ' ' << karta.tileX << ' ' << karta.tileY << ' ' << karta.members.size() << ' ' << (karta.ephemeral ? 1 : 0) << '\n';
        for (const auto& member : karta.members)
            out << "MEMBER " << member.monitorId << ' ' << member.workspaceId << ' ' << (member.special ? 1 : 0) << '\n';
    }
    return out.str();
}

std::optional<RepositorySnapshot> deserialize_repository(std::string_view data) {
    RepositorySnapshot snapshot;
    std::istringstream input{std::string(data)};
    std::string line;
    auto* currentKarta = static_cast<KartaWorkspaceSnapshot*>(nullptr);
    bool sawVersion = false;
    bool sawActive = false;

    while (std::getline(input, line)) {
        const auto tokens = split_tokens(line);
        if (tokens.empty())
            continue;

        if (tokens[0] == "VERSION") {
            if (tokens.size() != 2 || !parse_token(tokens[1], snapshot.version) || snapshot.version != kFormatVersion)
                return std::nullopt;
            sawVersion = true;
            continue;
        }

        if (!sawVersion)
            return std::nullopt;

        if (tokens[0] == "ACTIVE") {
            if (tokens.size() != 2 || !parse_token(tokens[1], snapshot.activeKartaId))
                return std::nullopt;
            sawActive = true;
            continue;
        }

        if (tokens[0] == "KARTA") {
            KartaWorkspaceSnapshot karta;
            int memberCount = 0;
            if ((tokens.size() != 5 && tokens.size() != 6) ||
                (tokens.size() == 6 && !parse_bool_token(tokens[5], karta.ephemeral)) ||
                !parse_token(tokens[1], karta.kartaId) ||
                !parse_token(tokens[2], karta.tileX) ||
                !parse_token(tokens[3], karta.tileY) ||
                !parse_token(tokens[4], memberCount) ||
                memberCount < 0)
                return std::nullopt;
            karta.members.reserve(static_cast<size_t>(memberCount));
            snapshot.kartas.push_back(std::move(karta));
            currentKarta = &snapshot.kartas.back();
            continue;
        }

        if (tokens[0] == "MEMBER") {
            if (!currentKarta)
                return std::nullopt;

            MonitorMemberSnapshot member;
            if (tokens.size() != 4 ||
                !parse_token(tokens[1], member.monitorId) ||
                !parse_token(tokens[2], member.workspaceId) ||
                !parse_bool_token(tokens[3], member.special))
                return std::nullopt;
            currentKarta->members.push_back(std::move(member));
            continue;
        }

        return std::nullopt;
    }

    if (!sawVersion || !sawActive)
        return std::nullopt;

    return snapshot;
}

} // namespace KartaRepoSnapshot
