/**
 * @file geometry_utils.h
 * @brief Shared box math helpers used across overview model, scene, and render code.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/types.h"
#include "overview/ids.h"

namespace Overview {

inline bool approximatelyEqual(double a, double b, double epsilon = 0.5) {
    return std::abs(a - b) <= epsilon;
}

inline bool boxesMatch(const KartaCore::Box& a, const KartaCore::Box& b, double epsilon = 0.5) {
    return approximatelyEqual(a.x, b.x, epsilon) && approximatelyEqual(a.y, b.y, epsilon)
        && approximatelyEqual(a.w, b.w, epsilon) && approximatelyEqual(a.h, b.h, epsilon);
}

inline bool finiteBox(const KartaCore::Box& box) {
    return std::isfinite(box.x) && std::isfinite(box.y) && std::isfinite(box.w) && std::isfinite(box.h);
}

inline KartaCore::Box translateBox(const KartaCore::Box& box, double dx, double dy) {
    return {
        box.x + dx,
        box.y + dy,
        box.w,
        box.h,
    };
}

inline KartaCore::Box insetBox(const KartaCore::Box& box, double insetX, double insetY, double minimumSize = 1.0) {
    return {
        box.x + insetX,
        box.y + insetY,
        std::max(minimumSize, box.w - insetX * 2.0),
        std::max(minimumSize, box.h - insetY * 2.0),
    };
}

inline KartaCore::Box centerScaleBox(const KartaCore::Box& box, double scale) {
    const auto scaledWidth = box.w * scale;
    const auto scaledHeight = box.h * scale;
    return {
        box.x + (box.w - scaledWidth) * 0.5,
        box.y + (box.h - scaledHeight) * 0.5,
        scaledWidth,
        scaledHeight,
    };
}

inline KartaCore::Box unionBox(const KartaCore::Box& a, const KartaCore::Box& b) {
    const auto x = std::min(a.x, b.x);
    const auto y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.w, b.x + b.w) - x,
            std::max(a.y + a.h, b.y + b.h) - y};
}

inline std::optional<KartaCore::Box> intersectBox(const KartaCore::Box& box, const KartaCore::Box& bounds) {
    if (!finiteBox(box) || !finiteBox(bounds))
        return std::nullopt;

    const auto x0 = std::max(box.x, bounds.x);
    const auto y0 = std::max(box.y, bounds.y);
    const auto x1 = std::min(box.x + box.w, bounds.x + bounds.w);
    const auto y1 = std::min(box.y + box.h, bounds.y + bounds.h);
    if (x1 <= x0 || y1 <= y0)
        return std::nullopt;

    return KartaCore::Box{x0, y0, x1 - x0, y1 - y0};
}

struct ClippedTextureQuad {
    KartaCore::Box box;
    double         uvTopLeftX = -1.0;
    double         uvTopLeftY = -1.0;
    double         uvBottomRightX = -1.0;
    double         uvBottomRightY = -1.0;
    bool           useCustomUV = false;
};

// Clip a textured destination box against `bounds` while proportionally
// cropping texture UVs so partial clipping never squishes the image.
inline std::optional<ClippedTextureQuad> clipTextureQuad(const KartaCore::Box& drawBox,
                                                         const KartaCore::Box& bounds,
                                                         double baseUVTLX = -1.0,
                                                         double baseUVTLY = -1.0,
                                                         double baseUVBRX = -1.0,
                                                         double baseUVBRY = -1.0) {
    if (!finiteBox(drawBox) || drawBox.w <= 0.0 || drawBox.h <= 0.0)
        return std::nullopt;

    const auto clipped = intersectBox(drawBox, bounds);
    if (!clipped)
        return std::nullopt;

    const bool hasBaseUV = baseUVTLX >= 0.0 && baseUVTLY >= 0.0 && baseUVBRX >= 0.0 && baseUVBRY >= 0.0;
    const bool cropped = clipped->x > drawBox.x + 1e-6 ||
                         clipped->y > drawBox.y + 1e-6 ||
                         clipped->x + clipped->w < drawBox.x + drawBox.w - 1e-6 ||
                         clipped->y + clipped->h < drawBox.y + drawBox.h - 1e-6;
    if (!cropped) {
        return ClippedTextureQuad{
            .box = *clipped,
            .uvTopLeftX = baseUVTLX,
            .uvTopLeftY = baseUVTLY,
            .uvBottomRightX = baseUVBRX,
            .uvBottomRightY = baseUVBRY,
            .useCustomUV = hasBaseUV,
        };
    }

    const double u0 = std::clamp((clipped->x - drawBox.x) / drawBox.w, 0.0, 1.0);
    const double v0 = std::clamp((clipped->y - drawBox.y) / drawBox.h, 0.0, 1.0);
    const double u1 = std::clamp((clipped->x + clipped->w - drawBox.x) / drawBox.w, 0.0, 1.0);
    const double v1 = std::clamp((clipped->y + clipped->h - drawBox.y) / drawBox.h, 0.0, 1.0);

    const double tlX = hasBaseUV ? baseUVTLX : 0.0;
    const double tlY = hasBaseUV ? baseUVTLY : 0.0;
    const double brX = hasBaseUV ? baseUVBRX : 1.0;
    const double brY = hasBaseUV ? baseUVBRY : 1.0;

    return ClippedTextureQuad{
        .box = *clipped,
        .uvTopLeftX = tlX + (brX - tlX) * u0,
        .uvTopLeftY = tlY + (brY - tlY) * v0,
        .uvBottomRightX = tlX + (brX - tlX) * u1,
        .uvBottomRightY = tlY + (brY - tlY) * v1,
        .useCustomUV = true,
    };
}

} // namespace Overview
