/**
 * @file overview/ids.h
 * @brief Shared sentinel IDs and pure viewport-karta identity helpers for overview modules.
 */
#pragma once

#include "core/types.h"

namespace Overview {

inline constexpr WORKSPACEID INVALID_WORKSPACE_ID = WORKSPACE_INVALID;
inline constexpr int         INVALID_MONITOR_ID = -1;
inline constexpr int         INVALID_KARTA_ID = -1;

// Overview only renders and animates the karta currently anchored to the
// monitor viewport. Off-screen kartas stay in the model for navigation, but
// animating them from their monitor-local source boxes would fly them across
// the active screen.
inline bool isViewportKarta(int workspaceKartaId, int viewportKartaId) {
    return viewportKartaId >= 0 && workspaceKartaId == viewportKartaId;
}

} // namespace Overview
