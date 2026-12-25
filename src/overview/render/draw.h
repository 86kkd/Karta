/**
 * @file overview/render/draw.h
 * @brief Rendering helpers for overview scene drawing and snapshot setup.
 */
#pragma once

#include "overview/model/model.h"
#include "overview/minimap/runtime.h"
#include "overview/render/state.h"
#include "overview/scene/scene.h"

namespace Render {
class CRenderContext;
}

namespace Overview {

void drawKartaMap(Render::CRenderContext& ctx, const Minimap::RenderMap& renderMap, double alpha, double scale, RenderState& state);
void snapshotBackdropLayers(const Model& model, RenderState& state);
void snapshotBackdropLayersForMonitor(const PHLMONITOR& monitor, RenderState& state);
void enqueueMonitorBackdrop(Render::CRenderContext& ctx, const PHLMONITOR& monitor, const RenderState& state);
void drawSceneMonitor(Render::CRenderContext& ctx, const SceneMonitor& scene, double scale, steady_tp now, RenderState& state);

} // namespace Overview
