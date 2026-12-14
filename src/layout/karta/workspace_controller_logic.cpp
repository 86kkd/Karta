#include "layout/karta/workspace_controller_logic.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <vector>

namespace KartaLayoutState {
namespace {

bool is_cardinal(Direction direction) {
    return direction == Direction::Left || direction == Direction::Right ||
           direction == Direction::Up || direction == Direction::Down;
}

const KartaTileNode* find_node(const std::vector<KartaTileNode>& kartas, int kartaId) {
    const auto it = std::find_if(kartas.begin(), kartas.end(), [&](const auto& node) {
        return node.kartaId == kartaId;
    });
    return it == kartas.end() ? nullptr : &*it;
}

const KartaTileNode* pick_horizontal_neighbor(const std::vector<KartaTileNode>& kartas,
                                              const KartaTileNode& current,
                                              Direction direction) {
    const bool left = direction == Direction::Left;
    const KartaTileNode* best = nullptr;
    for (const auto& candidate : kartas) {
        if (candidate.kartaId == current.kartaId || candidate.tileY != current.tileY)
            continue;
        if (left ? candidate.tileX >= current.tileX : candidate.tileX <= current.tileX)
            continue;
        if (!best ||
            (left ? candidate.tileX > best->tileX : candidate.tileX < best->tileX) ||
            (candidate.tileX == best->tileX && candidate.kartaId < best->kartaId)) {
            best = &candidate;
        }
    }
    return best;
}

const KartaTileNode* pick_row_focus_node(const std::vector<KartaTileNode>& kartas,
                                         int targetRowY,
                                         const KartaTileNode& reference) {
    // Mirror lane switching: land on the target row's most recently active
    // karta when known, otherwise fall back to the horizontally closest karta.
    const KartaTileNode* best = nullptr;
    for (const auto& candidate : kartas) {
        if (candidate.tileY != targetRowY)
            continue;
        if (!best) {
            best = &candidate;
            continue;
        }
        if (candidate.lastActiveOrder != best->lastActiveOrder) {
            if (candidate.lastActiveOrder > best->lastActiveOrder)
                best = &candidate;
            continue;
        }
        const auto candDist = std::llabs(static_cast<int64_t>(candidate.tileX) - static_cast<int64_t>(reference.tileX));
        const auto bestDist = std::llabs(static_cast<int64_t>(best->tileX) - static_cast<int64_t>(reference.tileX));
        if (candDist < bestDist ||
            (candDist == bestDist && candidate.tileX < best->tileX) ||
            (candDist == bestDist && candidate.tileX == best->tileX && candidate.kartaId < best->kartaId)) {
            best = &candidate;
        }
    }
    return best;
}

const KartaTileNode* pick_vertical_lane_target(const std::vector<KartaTileNode>& kartas,
                                               const KartaTileNode& current,
                                               Direction direction) {
    const bool up = direction == Direction::Up;
    std::optional<int> targetRowY;
    for (const auto& candidate : kartas) {
        if (up ? candidate.tileY >= current.tileY : candidate.tileY <= current.tileY)
            continue;
        if (!targetRowY || (up ? candidate.tileY > *targetRowY : candidate.tileY < *targetRowY))
            targetRowY = candidate.tileY;
    }
    if (!targetRowY)
        return nullptr;

    return pick_row_focus_node(kartas, *targetRowY, current);
}

} // namespace

std::vector<KartaLanePosition> projectLanePositions(const std::vector<KartaTileNode>& kartas,
                                                    int anchorKartaId) {
    std::vector<KartaLanePosition> result;
    if (kartas.empty())
        return result;

    const auto* anchor = find_node(kartas, anchorKartaId);
    if (!anchor)
        anchor = &kartas.front();

    result.reserve(kartas.size());
    for (const auto& node : kartas) {
        const auto* rowFocus = node.tileY == anchor->tileY
            ? anchor
            : pick_row_focus_node(kartas, node.tileY, *anchor);
        const int64_t focusX = rowFocus ? static_cast<int64_t>(rowFocus->tileX) : static_cast<int64_t>(node.tileX);
        result.push_back({
            .kartaId = node.kartaId,
            .x = static_cast<int64_t>(node.tileX) - focusX,
            .y = static_cast<int64_t>(node.tileY),
        });
    }
    return result;
}

KartaNavigationPlan planDirectionalKartaMove(const std::vector<KartaTileNode>& kartas,
                                               int currentKartaId,
                                               Direction direction) {
    if (kartas.empty() || !is_cardinal(direction))
        return {};

    const auto* current = find_node(kartas, currentKartaId);
    if (!current)
        return {};

    const KartaTileNode* target = (direction == Direction::Left || direction == Direction::Right)
        ? pick_horizontal_neighbor(kartas, *current, direction)
        : pick_vertical_lane_target(kartas, *current, direction);
    if (target) {
        return {
            .action = KartaNavigationAction::SelectExisting,
            .targetKartaId = target->kartaId,
        };
    }

    // A blank provisional page is already the insertion point. Extending it
    // again would leave an empty hole when a later page receives a window.
    if (current->ephemeral || current->synthetic)
        return {};

    return {
        .action = KartaNavigationAction::CreateSynthetic,
        .anchorKartaId = currentKartaId,
        .createDirection = direction,
    };
}

KartaNavigationPlan planNumberedKartaMove(const std::vector<KartaTileNode>& kartas,
                                            int currentKartaId,
                                            int number) {
    if (kartas.empty() || number < 1 || number > 10)
        return {};

    auto ordered = kartas;
    std::sort(ordered.begin(), ordered.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.kartaId < rhs.kartaId;
    });

    if (number <= static_cast<int>(ordered.size())) {
        return {
            .action = KartaNavigationAction::SelectExisting,
            .targetKartaId = ordered[static_cast<size_t>(number - 1)].kartaId,
        };
    }

    // Numbered navigation cannot bypass the one-empty-page boundary.
    if (number != static_cast<int>(ordered.size()) + 1)
        return {};

    const auto& anchor = ordered.back();
    const auto* current = find_node(ordered, currentKartaId);
    if (!current || current->ephemeral || anchor.ephemeral)
        return {};

    return {
        .action = KartaNavigationAction::CreateSynthetic,
        .anchorKartaId = anchor.kartaId,
        .createDirection = Direction::Right,
    };
}

} // namespace KartaLayoutState
