/**
 * @file overview/render/pass_element.cpp
 * @brief Dedicated pass element wrapper for overview rendering.
 *
 * Hyprland render passes operate on pass elements. Overview contributes one
 * custom pass element per monitor so the compositor can ask the plugin to draw
 * its overlay as part of the normal monitor render pipeline.
 */
#include "overview/render/pass_element.h"

#include <utility>

#include "overview/render/render.h"
#include "overview/render/draw.h"
#include "overview/minimap/runtime.h"

namespace Overview {

OverviewPassElement::OverviewPassElement(PHLMONITOR monitor) : monitor_(std::move(monitor)) {
}

std::vector<UP<IPassElement>> OverviewPassElement::draw(Render::CRenderContext& ctx) {
    // The pass element itself owns no draw logic; it simply forwards to the
    // overview renderer using the monitor it was created for.
    fullRenderMonitor(ctx, monitor_);
    return {};
}

bool OverviewPassElement::needsLiveBlur(Render::CRenderContext&) {
    // Overview draws its own complete overlay and does not require Hyprland to
    // perform live blur sampling behind this pass element.
    return false;
}

bool OverviewPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    // Same reasoning as above: no precomputed blur input is needed either.
    return false;
}

ePassElementType OverviewPassElement::type() {
    return EK_CUSTOM;
}

std::optional<CBox> OverviewPassElement::boundingBox(Render::CRenderContext&) {
    if (!monitor_)
        return std::nullopt;

    // The pass element covers the full monitor because overview composes a
    // monitor-wide scene, not a small sub-rectangle.
    return CBox{{}, monitor_->m_size};
}

CRegion OverviewPassElement::opaqueRegion(Render::CRenderContext&) {
    // Returning an empty opaque region keeps compositor assumptions conservative:
    // overview should not claim it fully occludes underlying content.
    return {};
}

KartaMapPassElement::KartaMapPassElement(PHLMONITOR monitor) : monitor_(std::move(monitor)) {
}

bool KartaMapPassElement::needsLiveBlur(Render::CRenderContext&) {
    return false;
}

bool KartaMapPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    return false;
}

ePassElementType KartaMapPassElement::type() {
    return EK_CUSTOM;
}

std::optional<CBox> KartaMapPassElement::boundingBox(Render::CRenderContext&) {
    if (!monitor_)
        return std::nullopt;
    return CBox{{}, monitor_->m_size};
}

CRegion KartaMapPassElement::opaqueRegion(Render::CRenderContext&) {
    return {};
}

std::vector<UP<IPassElement>> KartaMapPassElement::draw(Render::CRenderContext& ctx) {
    if (!monitor_)
        return {};
    const auto now = std::chrono::steady_clock::now();
    if (Minimap::visible(monitor_, now))
        drawKartaMap(ctx, Minimap::renderMapForMonitor(monitor_, now), Minimap::alpha(now), monitor_->m_scale, renderState());
    return {};
}

} // namespace Overview
