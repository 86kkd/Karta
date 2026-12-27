/**
 * @file style.h
 * @brief Shared overview layout and rendering constants.
 */
#pragma once

#include <algorithm>

#include <hyprland/src/helpers/Color.hpp>

namespace Overview::Style {

inline constexpr double kPreviewInset = 2.0;
inline constexpr double kTargetScaleBase = 0.97;
inline constexpr double kTargetScaleRange = 0.03;
inline constexpr double kTitleBackdropInset = 10.0;
inline constexpr double kTitleBackdropMinWidth = 80.0;
inline constexpr double kTitleBackdropMaxWidthRatio = 0.72;
inline constexpr double kTitleBackdropMinHeight = 20.0;
inline constexpr double kTitleBackdropMaxHeight = 28.0;
inline constexpr double kTitleBackdropHeightRatio = 0.12;
inline constexpr double kTitleTextInsetX = 8.0;
inline constexpr double kTitleTextInsetY = 3.0;
inline constexpr double kSelectionOutlineScale = 1.02;
inline constexpr double kOutlineBorderWidth = 2.0;
inline constexpr int    kDefaultRound = 12;
inline constexpr int    kTitleBackdropRound = 9;

inline CHyprColor lerpColor(const CHyprColor& a, const CHyprColor& b, float t) {
    const float s = std::clamp(t, 0.0F, 1.0F);
    return CHyprColor(
        a.r + (b.r - a.r) * s,
        a.g + (b.g - a.g) * s,
        a.b + (b.b - a.b) * s,
        a.a + (b.a - a.a) * s);
}

inline CHyprColor matteBackground() {
    return CHyprColor(0.02F, 0.03F, 0.05F, 1.0F);
}

inline CHyprColor previewBorder(bool selected, float alpha) {
    return selected ? CHyprColor(0.64F, 0.86F, 0.98F, alpha) : CHyprColor(0.28F, 0.31F, 0.38F, alpha);
}

inline CHyprColor previewFallbackFill(bool selected, float alpha) {
    return selected ? CHyprColor(0.16F, 0.22F, 0.29F, alpha) : CHyprColor(0.08F, 0.10F, 0.14F, alpha);
}

inline CHyprColor previewShadow(float alpha) {
    return CHyprColor(0.00F, 0.00F, 0.00F, alpha);
}

inline CHyprColor titleBackdrop(float alpha) {
    return CHyprColor(0.03F, 0.04F, 0.06F, alpha);
}

inline CHyprColor titleText(float alpha) {
    return CHyprColor(0.95F, 0.97F, 1.0F, alpha);
}

inline CHyprColor selectionOutline(float alpha) {
    return CHyprColor(0.91F, 0.76F, 0.27F, alpha);
}

inline CHyprColor minimapScrim(float alpha) {
    return CHyprColor(0.01F, 0.015F, 0.025F, alpha);
}

inline CHyprColor minimapPanelFill(float focusWeight, float alpha) {
    const auto docked = CHyprColor(0.055F, 0.075F, 0.115F, alpha);
    const auto focused = CHyprColor(0.070F, 0.095F, 0.145F, alpha);
    return lerpColor(docked, focused, focusWeight);
}

inline CHyprColor minimapPanelBorder(bool focusedMonitor, float focusWeight, float alpha) {
    const auto docked = focusedMonitor
        ? CHyprColor(0.42F, 0.58F, 0.76F, alpha)
        : CHyprColor(0.30F, 0.40F, 0.52F, alpha);
    const auto focused = CHyprColor(0.62F, 0.85F, 1.00F, alpha);
    return lerpColor(docked, focused, focusWeight);
}

inline CHyprColor minimapAccentBar(bool focusedMonitor, float focusWeight, float alpha) {
    const auto docked = focusedMonitor
        ? CHyprColor(0.48F, 0.72F, 0.92F, alpha)
        : CHyprColor(0.34F, 0.48F, 0.64F, alpha);
    const auto focused = CHyprColor(0.72F, 0.91F, 1.00F, alpha);
    return lerpColor(docked, focused, focusWeight);
}

inline CHyprColor minimapCardFill(bool current, bool selected, float alpha) {
    if (selected)
        return CHyprColor(0.18F, 0.23F, 0.31F, alpha);
    if (current)
        return CHyprColor(0.14F, 0.22F, 0.30F, alpha);
    return CHyprColor(0.10F, 0.13F, 0.18F, alpha);
}

inline CHyprColor minimapCardBorder(bool current, float alpha) {
    return current ? CHyprColor(0.64F, 0.86F, 0.98F, alpha) : CHyprColor(0.35F, 0.41F, 0.50F, alpha);
}

inline CHyprColor minimapSelectedBadgeFill(float alpha) {
    return CHyprColor(0.90F, 0.74F, 0.26F, alpha);
}

inline CHyprColor minimapSelectedBadgeText(float alpha) {
    return CHyprColor(0.05F, 0.07F, 0.10F, alpha);
}

} // namespace Overview::Style
