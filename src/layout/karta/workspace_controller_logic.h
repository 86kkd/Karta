/**
 * @file layout/karta/workspace_controller_logic.h
 * @brief Pure karta-grid navigation planning shared by desktop and overview.
 */
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "core/direction.h"

namespace KartaLayoutState {

struct KartaTileNode {
    int      kartaId = -1;
    int      tileX = 0;
    int      tileY = 0;
    bool     ephemeral = false;
    bool     synthetic = false;
    uint64_t lastActiveOrder = 0;
};

enum class KartaNavigationAction {
    None,
    SelectExisting,
    CreateSynthetic,
};

struct KartaNavigationPlan {
    KartaNavigationAction action = KartaNavigationAction::None;
    int                    targetKartaId = -1;
    int                    anchorKartaId = -1;
    Direction              createDirection = Direction::Right;
};

struct KartaLanePosition {
    int     kartaId = -1;
    int64_t x = 0;
    int64_t y = 0;
};

// Project karta coordinates into workspace-lane visual space anchored at
// `anchorKartaId`: every row shifts horizontally so its active/focused karta
// aligns on column 0 directly above/below the anchor.
std::vector<KartaLanePosition> projectLanePositions(const std::vector<KartaTileNode>& kartas,
                                                    int anchorKartaId);

// Plan moving from `currentKartaId` in a cardinal direction across the karta
// tile grid, respecting the one-empty-page boundary when creating at an edge.
KartaNavigationPlan planDirectionalKartaMove(const std::vector<KartaTileNode>& kartas,
                                               int currentKartaId,
                                               Direction direction);

// Plan selecting the 1-based karta number (1..10) in stable creation order.
// Allows extending by one synthetic page immediately past the last karta when
// neither the current karta nor the last karta is ephemeral.
KartaNavigationPlan planNumberedKartaMove(const std::vector<KartaTileNode>& kartas,
                                            int currentKartaId,
                                            int number);

struct SyntheticTilePlacement {
    int       kartaId = -1;
    int       anchorKartaId = -1;
    Direction direction = Direction::Right;
    int       fallbackTileX = 0;
    int       fallbackTileY = 0;
};

// Apply one synthetic karta preview insertion onto `tiles`, deriving target
// coordinates from the live anchor + direction when the anchor exists (so
// background tile compaction cannot leave stale frozen coordinates) and
// shifting existing tiles along the insertion axis. Returns the inserted
// `(tileX, tileY)` coordinates.
std::pair<int, int> applySyntheticTileInsertion(std::vector<KartaTileNode>& tiles,
                                                const SyntheticTilePlacement& placement);

} // namespace KartaLayoutState
