/**
 * @file logic.cpp
 * @brief Pure directional-target selection helpers for overview.
 *
 * This file is intentionally renderer-free and compositor-free. It answers
 * which target directional navigation should land on.
 */
#include "logic.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace OverviewLogic {
namespace {

// Overview navigation compares item centers rather than edges so targets of
// different sizes can still be ranked consistently.
double center_x(const KartaCore::Box& box) {
    return box.x + box.w / 2.0;
}

double center_y(const KartaCore::Box& box) {
    return box.y + box.h / 2.0;
}

double overlap_length(double a0, double a1, double b0, double b1) {
    return std::max(0.0, std::min(a1, b1) - std::max(a0, b0));
}

double beam_overlap(const KartaCore::Box& from, const KartaCore::Box& candidate, Direction direction) {
    switch (direction) {
        case Direction::Left:
        case Direction::Right:
            return overlap_length(from.y, from.y + from.h, candidate.y, candidate.y + candidate.h);
        case Direction::Up:
        case Direction::Down:
            return overlap_length(from.x, from.x + from.w, candidate.x, candidate.x + candidate.w);
        default:
            return 0.0;
    }
}

bool nearly_equal(double lhs, double rhs, double epsilon = 1e-6) {
    return std::abs(lhs - rhs) <= epsilon;
}

bool is_in_direction(const KartaCore::Box& from, const KartaCore::Box& candidate, Direction direction) {
    // Projection arithmetic can move an otherwise aligned center by a few
    // ulps. Do not classify a same-column sibling as left/right (or a same-row
    // sibling as up/down), which would outrank the real directional neighbor.
    const auto dx = center_x(candidate) - center_x(from);
    const auto dy = center_y(candidate) - center_y(from);
    switch (direction) {
        case Direction::Left:
            return dx < 0.0 && !nearly_equal(dx, 0.0);
        case Direction::Right:
            return dx > 0.0 && !nearly_equal(dx, 0.0);
        case Direction::Up:
            return dy < 0.0 && !nearly_equal(dy, 0.0);
        case Direction::Down:
            return dy > 0.0 && !nearly_equal(dy, 0.0);
        default:
            return false;
    }
}

// Primary distance measures "how far along the navigation axis" the candidate
// sits from the current target. Lower is always better.
double primary_distance(const KartaCore::Box& from, const KartaCore::Box& candidate, Direction direction) {
    switch (direction) {
        case Direction::Left:
            return center_x(from) - center_x(candidate);
        case Direction::Right:
            return center_x(candidate) - center_x(from);
        case Direction::Up:
            return center_y(from) - center_y(candidate);
        case Direction::Down:
            return center_y(candidate) - center_y(from);
        default:
            return std::numeric_limits<double>::infinity();
    }
}

// Secondary distance breaks ties using the perpendicular axis so horizontally
// aligned moves prefer targets that are also vertically aligned, and vice versa.
double secondary_distance(const KartaCore::Box& from, const KartaCore::Box& candidate, Direction direction) {
    switch (direction) {
        case Direction::Left:
        case Direction::Right:
            return std::abs(center_y(candidate) - center_y(from));
        case Direction::Up:
        case Direction::Down:
            return std::abs(center_x(candidate) - center_x(from));
        default:
            return std::numeric_limits<double>::infinity();
    }
}

} // namespace

std::optional<size_t> pickTargetIndex(const std::vector<TargetCandidate>& targets, size_t currentIndex, Direction direction) {
    if (currentIndex >= targets.size())
        return std::nullopt;

    const auto& current = targets[currentIndex];
    auto bestIndex = std::optional<size_t>{};
    auto bestBeamOverlap = 0.0;
    auto bestPrimary = std::numeric_limits<double>::infinity();
    auto bestMonitorPenalty = std::numeric_limits<int>::max();
    auto bestSecondary = std::numeric_limits<double>::infinity();

    // Ranking order:
    // 1. candidate must lie in the requested direction
    // 2. candidates that overlap the directional beam (same row/column) win
    // 3. nearest candidate on the primary axis wins
    // 4. same-monitor targets beat cross-monitor ones
    // 5. better perpendicular alignment breaks final ties
    for (size_t index = 0; index < targets.size(); ++index) {
        if (index == currentIndex)
            continue;

        const auto& candidate = targets[index];
        if (!is_in_direction(current.box, candidate.box, direction))
            continue;

        const auto beam = beam_overlap(current.box, candidate.box, direction);
        const auto primary = primary_distance(current.box, candidate.box, direction);
        const auto monitorPenalty = candidate.monitorId == current.monitorId ? 0 : 1;
        const auto secondary = secondary_distance(current.box, candidate.box, direction);
        const auto beamAligned = beam > 0.0;
        const auto bestBeamAligned = bestBeamOverlap > 0.0;

        if (!bestIndex ||
            (beamAligned && !bestBeamAligned) ||
            (beamAligned == bestBeamAligned && primary < bestPrimary && !nearly_equal(primary, bestPrimary)) ||
            (beamAligned == bestBeamAligned && nearly_equal(primary, bestPrimary) && monitorPenalty < bestMonitorPenalty) ||
            (beamAligned == bestBeamAligned && nearly_equal(primary, bestPrimary) && monitorPenalty == bestMonitorPenalty &&
             beamAligned && beam > bestBeamOverlap && !nearly_equal(beam, bestBeamOverlap)) ||
            (beamAligned == bestBeamAligned && nearly_equal(primary, bestPrimary) && monitorPenalty == bestMonitorPenalty &&
             (!beamAligned || nearly_equal(beam, bestBeamOverlap)) && secondary < bestSecondary)) {
            bestIndex = index;
            bestBeamOverlap = beam;
            bestPrimary = primary;
            bestMonitorPenalty = monitorPenalty;
            bestSecondary = secondary;
        }
    }

    return bestIndex;
}

std::optional<size_t> pickTargetIndexInKarta(const std::vector<KartaTargetCandidate>& targets, size_t currentIndex,
                                              Direction direction) {
    if (currentIndex >= targets.size())
        return std::nullopt;

    std::vector<TargetCandidate> kartaTargets;
    std::vector<size_t> originalIndexes;
    kartaTargets.reserve(targets.size());
    originalIndexes.reserve(targets.size());

    const auto currentKartaId = targets[currentIndex].kartaId;
    auto kartaCurrentIndex = std::optional<size_t>{};
    for (size_t index = 0; index < targets.size(); ++index) {
        const auto& target = targets[index];
        if (target.kartaId != currentKartaId)
            continue;

        auto groupIndex = kartaTargets.size();
        if (target.stackId != 0) {
            for (size_t group = 0; group < originalIndexes.size(); ++group) {
                if (targets[originalIndexes[group]].stackId == target.stackId) {
                    groupIndex = group;
                    break;
                }
            }
        }

        if (index == currentIndex)
            kartaCurrentIndex = groupIndex;

        if (groupIndex == kartaTargets.size()) {
            kartaTargets.push_back({.monitorId = target.monitorId, .box = target.box});
            originalIndexes.push_back(index);
        } else {
            // Route by the entire preview stack, independent of its active card.
            auto& box = kartaTargets[groupIndex].box;
            const auto right = std::max(box.x + box.w, target.box.x + target.box.w);
            const auto bottom = std::max(box.y + box.h, target.box.y + target.box.h);
            box.x = std::min(box.x, target.box.x);
            box.y = std::min(box.y, target.box.y);
            box.w = right - box.x;
            box.h = bottom - box.y;
        }
        if (target.stackActive)
            originalIndexes[groupIndex] = index;
    }

    if (!kartaCurrentIndex)
        return std::nullopt;

    const auto nextIndex = pickTargetIndex(kartaTargets, *kartaCurrentIndex, direction);
    if (!nextIndex)
        return std::nullopt;

    return originalIndexes[*nextIndex];
}

} // namespace OverviewLogic
