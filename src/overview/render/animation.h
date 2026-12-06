/**
 * @file animation.h
 * @brief Shared animation timing and easing helpers for overview rendering.
 */
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <tuple>

#include "core/types.h"

namespace Overview {

// One window can occur in multiple legacy karta combinations. Its previews
// must never share animation coordinates across karta tiles or monitors.
using PreviewKey = std::tuple<int, int, std::uintptr_t>;
inline PreviewKey previewKey(int kartaId, int monitorId, std::uintptr_t window) {
    return {kartaId, monitorId, window};
}

// Overview only renders and animates the karta currently anchored to the
// monitor viewport. Off-screen kartas stay in the model for navigation, but
// animating them from their monitor-local source boxes would fly them across
// the active screen.
inline bool isViewportKarta(int workspaceKartaId, int viewportKartaId) {
    return viewportKartaId >= 0 && workspaceKartaId == viewportKartaId;
}

using steady_tp = std::chrono::steady_clock::time_point;

inline constexpr auto kOpenDuration = std::chrono::milliseconds(180);
inline constexpr auto kSelectionDuration = std::chrono::milliseconds(160);
inline constexpr auto kMapSelectionDuration = std::chrono::milliseconds(200);

inline double clamp01(double value) {
    return std::clamp(value, 0.0, 1.0);
}

inline double easeOutCubic(double t) {
    const auto clamped = clamp01(t);
    const auto inverse = 1.0 - clamped;
    return 1.0 - inverse * inverse * inverse;
}

inline KartaCore::Box lerpBox(const KartaCore::Box& from, const KartaCore::Box& to, double t) {
    const auto s = clamp01(t);
    return {
        from.x + (to.x - from.x) * s,
        from.y + (to.y - from.y) * s,
        from.w + (to.w - from.w) * s,
        from.h + (to.h - from.h) * s,
    };
}

struct BoxTransition {
    KartaCore::Box from;
    KartaCore::Box to;
    steady_tp      startedAt{};
};

inline bool boxTransitionActive(const BoxTransition& transition, steady_tp now, std::chrono::milliseconds duration) {
    return now >= transition.startedAt && now - transition.startedAt < duration;
}

inline KartaCore::Box evaluateBoxTransition(const BoxTransition& transition, steady_tp now, std::chrono::milliseconds duration) {
    if (duration.count() <= 0)
        return transition.to;
    const auto elapsed = std::chrono::duration<double>(now - transition.startedAt).count();
    const auto total = std::chrono::duration<double>(duration).count();
    return lerpBox(transition.from, transition.to, easeOutCubic(elapsed / total));
}

} // namespace Overview
