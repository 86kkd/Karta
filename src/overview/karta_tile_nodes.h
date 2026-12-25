/**
 * @file overview/karta_tile_nodes.h
 * @brief Shared KartaTileNode builder helpers for overview navigation and minimap layout.
 */
#pragma once

#include <cstdint>
#include <vector>

#include "layout/karta/workspace_controller_logic.h"

namespace Overview {

inline KartaLayoutState::KartaTileNode makeKartaTileNode(int kartaId,
                                                         int tileX,
                                                         int tileY,
                                                         bool ephemeral,
                                                         bool synthetic,
                                                         uint64_t lastActiveOrder) {
    return {
        .kartaId = kartaId,
        .tileX = tileX,
        .tileY = tileY,
        .ephemeral = ephemeral || synthetic,
        .synthetic = synthetic,
        .lastActiveOrder = lastActiveOrder,
    };
}

template <typename Range, typename ProjectFn>
inline std::vector<KartaLayoutState::KartaTileNode> buildKartaTileNodes(const Range& entries, ProjectFn&& project) {
    std::vector<KartaLayoutState::KartaTileNode> nodes;
    nodes.reserve(entries.size());
    for (const auto& entry : entries)
        nodes.push_back(project(entry));
    return nodes;
}

} // namespace Overview
