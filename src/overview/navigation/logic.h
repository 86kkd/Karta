/**
 * @file logic.h
 * @brief Pure overview navigation helpers shared by session code and tests.
 */
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "core/direction.h"
#include "core/types.h"
#include "overview/ids.h"

namespace OverviewLogic {

struct TargetCandidate {
    int            monitorId = Overview::INVALID_MONITOR_ID;
    KartaCore::Box box;
};

struct KartaTargetCandidate {
    int            kartaId = Overview::INVALID_KARTA_ID;
    int            monitorId = Overview::INVALID_MONITOR_ID;
    KartaCore::Box box;
    // Nonzero keys group windows belonging to the same stack.
    uintptr_t      stackId = 0;
    bool           stackActive = false;
};

std::optional<size_t> pickTargetIndex(const std::vector<TargetCandidate>& targets, size_t currentIndex, Direction direction);
std::optional<size_t> pickTargetIndexInKarta(const std::vector<KartaTargetCandidate>& targets, size_t currentIndex,
                                              Direction direction);

} // namespace OverviewLogic
