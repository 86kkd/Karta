/**
 * @file overview/render/draw.cpp
 * @brief Rendering helpers for overview scene drawing and snapshot setup.
 *
 * This file is the last step of the overview pipeline:
 * - `session.cpp` decides what should be selected
 * - `scene.cpp` turns the model into render DTOs
 * - this file turns those DTOs into OpenGL draw calls and snapshot setup
 *
 * New-reader rule of thumb:
 * - helpers in the anonymous namespace are low-level drawing primitives
 * - exported functions at the bottom are the render pipeline entrypoints
 * - whenever OpenGL render state is temporarily changed, restore it before exit
 */
#include "overview/render/draw.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/shared/complex/ComplexDataTypes.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/protocols/LayerShell.hpp>
#include <hyprland/src/protocols/XDGShell.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/ClearPassElement.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <hyprland/src/xwayland/XSurface.hpp>

#include "overview/scene/geometry_utils.h"
#include "overview/render/style.h"

namespace Overview {
namespace {

using KartaCore::Box;
using Render::GL::CHyprOpenGLImpl;
using Render::GL::g_pHyprOpenGL;

// Render APIs expect integer-ish boxes; overview layout math works in doubles.
int iround(double value) {
    return static_cast<int>(std::lround(value));
}

CBox to_cbox(const Box& box) {
    return CBox{
        static_cast<double>(iround(box.x)),
        static_cast<double>(iround(box.y)),
        static_cast<double>(std::max(1, iround(box.w))),
        static_cast<double>(std::max(1, iround(box.h))),
    };
}

// Text rendering is expensive enough that overview keeps a small cache keyed by
// text + style. The cache lives in `RenderState`; these helpers only compute the
// lookup key and populate the cache on misses.
std::string text_cache_key(const std::string& text, const CHyprColor& color, int pt, int maxWidth, int weight) {
    return text + "|" + std::to_string(color.stripA().getAsHex()) + "|" + std::to_string(pt) + "|" + std::to_string(maxWidth) + "|" + std::to_string(weight);
}

SP<Render::ITexture> get_text_texture(RenderState& state, const std::string& text, const CHyprColor& color, int pt, int maxWidth = 0, int weight = 400) {
    if (text.empty())
        return nullptr;

    const auto key = text_cache_key(text, color, pt, maxWidth, weight);
    if (const auto texture = state.findTextTexture(key))
        return texture;

    auto texture = g_pHyprRenderer->renderText(text, color.stripA(), pt, false, "", maxWidth, weight);
    if (texture)
        state.storeTextTexture(key, texture);
    return texture;
}

void draw_text(Render::CRenderContext& ctx, RenderState& state, const std::string& text, const Box& box, const Box& bounds, const CHyprColor& color, int pt, int weight = 400, int stableMaxWidth = 0) {
    const auto clipped = intersectBox(box, bounds);
    if (!clipped || clipped->w <= 4.0 || clipped->h <= 4.0)
        return;

    const auto textMaxWidth = stableMaxWidth > 0 ? stableMaxWidth : std::max(1, iround(clipped->w));
    auto texture = get_text_texture(state, text, color, pt, textMaxWidth, weight);
    if (!texture || texture->m_size.x <= 0.0 || texture->m_size.y <= 0.0)
        return;

    // Scale text to fit the requested title box while preserving aspect ratio.
    const auto scale = std::min(clipped->w / texture->m_size.x, clipped->h / texture->m_size.y);
    const auto width = std::max(1.0, texture->m_size.x * scale);
    const auto height = std::max(1.0, texture->m_size.y * scale);
    const Box drawBox{
        clipped->x,
        clipped->y + std::max(0.0, (clipped->h - height) * 0.5),
        width,
        height,
    };
    const auto finalBox = intersectBox(drawBox, bounds);
    if (!finalBox)
        return;

    CHyprOpenGLImpl::STextureRenderData data;
    data.a = static_cast<float>(color.a);
    data.blockBlurOptimization = true;
    g_pHyprOpenGL->renderTexture(ctx, texture, to_cbox(*finalBox), data);
}

void draw_rect(Render::CRenderContext& ctx, const Box& box, const Box& bounds, const CHyprColor& color, int round, float roundingPower = 2.0F) {
    const auto clipped = intersectBox(box, bounds);
    if (!clipped)
        return;

    CHyprOpenGLImpl::SRectRenderData data;
    data.round = round;
    data.roundingPower = roundingPower;
    g_pHyprOpenGL->renderRect(ctx, to_cbox(*clipped), color, data);
}

void draw_outline_panel(Render::CRenderContext& ctx, const Box& box, const Box& bounds, const CHyprColor& color, int round, float roundingPower = 2.0F, double borderWidth = Style::kOutlineBorderWidth) {
    const auto clipped = intersectBox(box, bounds);
    if (!clipped || clipped->w <= 2.0 || clipped->h <= 2.0 || borderWidth <= 0.0)
        return;

    Config::CGradientValueData gradient(color);
    CHyprOpenGLImpl::SBorderRenderData data;
    data.round = std::clamp(round, 0, iround(std::min(clipped->w, clipped->h) * 0.5));
    data.outerRound = data.round;
    data.roundingPower = roundingPower;
    data.borderSize = std::max(1, iround(borderWidth));
    data.a = 1.0F;
    g_pHyprOpenGL->renderBorder(ctx, to_cbox(*clipped), gradient, data);
}

struct PreviewShape {
    int   round = Style::kDefaultRound;
    float roundingPower = 2.0F;
};

Box scaled_target_box(const Box& box, double overlayAlpha) {
    return centerScaleBox(box, Style::kTargetScaleBase + Style::kTargetScaleRange * overlayAlpha);
}

// Snapshot previews try to mimic the live window's rounded-corner style after
// the preview has been scaled down into overview space.
PreviewShape preview_shape_for_window(const SceneTarget& target, const Box& box) {
    PreviewShape shape;
    if (!target.window)
        return shape;

    const auto sourceBox = target.window->getWindowMainSurfaceBox();
    if (sourceBox.w <= 1.0 || sourceBox.h <= 1.0)
        return shape;

    const auto scale = std::min(box.w / std::max(1.0, sourceBox.w),
                                box.h / std::max(1.0, sourceBox.h));
    const auto maxRound = std::max(4, iround(std::min(box.w, box.h) * 0.5));
    shape.round = std::clamp(iround(target.window->presentation().rounding() * scale), 4, maxRound);
    shape.roundingPower = target.window->presentation().roundingPower();
    return shape;
}

// Overview previews want the window's main wl_surface even when the window owns
// subsurfaces/popups. `getSolitaryResource()` only works for single-surface
// windows, which is why multi-surface apps such as Firefox ended up blank here.
SP<CWLSurfaceResource> resolve_window_main_surface(PHLWINDOW window) {
    if (!window)
        return nullptr;

    return window->resource();
}

// For live-surface previews, use the window's real main-surface box as the
// source aspect ratio. `surfaceLogicalBox()` describes already-cropped content
// and can over-zoom xdg-shell windows when the preview is scaled down.
CBox preview_surface_source_box(PHLWINDOW window) {
    if (!window)
        return {};

    return window->getWindowMainSurfaceBox();
}

Vector2D surface_uv_top_left(SP<CWLSurfaceResource> surface) {
    if (!surface || !surface->m_current.viewport.hasSource || surface->m_current.bufferSize.x <= 0.0 || surface->m_current.bufferSize.y <= 0.0)
        return Vector2D(-1, -1);

    return Vector2D(surface->m_current.viewport.source.x / surface->m_current.bufferSize.x,
                    surface->m_current.viewport.source.y / surface->m_current.bufferSize.y);
}

Vector2D surface_uv_bottom_right(SP<CWLSurfaceResource> surface) {
    if (!surface || !surface->m_current.viewport.hasSource || surface->m_current.bufferSize.x <= 0.0 || surface->m_current.bufferSize.y <= 0.0)
        return Vector2D(-1, -1);

    return Vector2D((surface->m_current.viewport.source.x + surface->m_current.viewport.source.width) / surface->m_current.bufferSize.x,
                    (surface->m_current.viewport.source.y + surface->m_current.viewport.source.height) / surface->m_current.bufferSize.y);
}

// Overview draws directly from the window's live wl_surface tree. This avoids
// depending on Hyprland's private snapshot framebuffer cache, which is no
// longer exposed through the current render API.
bool draw_live_window_surface_tree(Render::CRenderContext& ctx, PHLWINDOW window, const Box& box, const Box& bounds,
                                   float alpha, bool requireSameMonitor, std::optional<int> roundOverride = std::nullopt) {
    if (!window || alpha <= 0.0F)
        return false;

    const auto clipped = intersectBox(box, bounds);
    if (!clipped || clipped->w <= 3.0 || clipped->h <= 3.0)
        return false;

    const auto monitor = ctx.m_data.pMonitor.lock();
    if (!monitor)
        return false;
    if (requireSameMonitor) {
        const auto sourceMonitor = window->m_monitor.lock();
        if (!sourceMonitor || sourceMonitor->m_id != monitor->m_id)
            return false;
    }

    const auto rootSurface = window->wlSurface();
    const auto rootResource = rootSurface ? rootSurface->resource() : nullptr;
    const auto mainSurface = resolve_window_main_surface(window);
    if (!rootResource || !mainSurface)
        return false;

    const auto texture = mainSurface->m_current.texture;
    if (!texture)
        return false;

    const auto sourceBox = preview_surface_source_box(window);
    if (sourceBox.width <= 1.0 || sourceBox.height <= 1.0)
        return false;

    const auto scale = std::min(clipped->w / std::max(1.0, sourceBox.width),
                                clipped->h / std::max(1.0, sourceBox.height));
    if (!std::isfinite(scale) || scale <= 0.0)
        return false;

    const auto centeredTarget = CBox{
        clipped->x + (clipped->w - sourceBox.width * scale) * 0.5,
        clipped->y + (clipped->h - sourceBox.height * scale) * 0.5,
        sourceBox.width * scale,
        sourceBox.height * scale,
    };

    // Save every mutable render-state field we touch so overview drawing leaves
    // the surrounding render pass exactly as it found it.
    const auto renderStateGuard = ctx.saveDrawState();

    // Use explicit viewport UVs when the surface has a source crop; otherwise
    // leave custom UV disabled so Hyprland samples the full texture.
    const auto surfaceUVTL = surface_uv_top_left(mainSurface);
    const auto surfaceUVBR = surface_uv_bottom_right(mainSurface);
    ctx.m_data.primarySurfaceUVTopLeft = surfaceUVTL;
    ctx.m_data.primarySurfaceUVBottomRight = surfaceUVBR;
    ctx.m_data.currentWindow = nullptr;

    PreviewShape shape;
    if (roundOverride) {
        shape.round = std::clamp(*roundOverride, 0, std::max(0, iround(std::min(centeredTarget.width, centeredTarget.height) * 0.5)));
        shape.roundingPower = 2.0F;
    } else {
        SceneTarget targetStub;
        targetStub.window = window;
        shape = preview_shape_for_window(targetStub, {centeredTarget.x, centeredTarget.y, centeredTarget.width, centeredTarget.height});
    }

    CHyprOpenGLImpl::STextureRenderData data;
    data.a = alpha;
    data.round = shape.round;
    data.roundingPower = shape.roundingPower;
    data.allowCustomUV = surfaceUVTL.x >= 0.0 && surfaceUVBR.x >= 0.0;
    data.blockBlurOptimization = true;
    g_pHyprOpenGL->renderTexture(ctx, texture, centeredTarget, data);

    rootResource->breadthfirst(
        [&](SP<CWLSurfaceResource> surface, const Vector2D& offset, void*) {
            if (!surface || surface == mainSurface)
                return;

            const auto subsurfaceTexture = surface->m_current.texture;
            if (!subsurfaceTexture || surface->m_current.size.x <= 1.0 || surface->m_current.size.y <= 1.0)
                return;

            const auto drawBox = CBox{
                centeredTarget.x + offset.x * scale,
                centeredTarget.y + offset.y * scale,
                std::max(1.0, surface->m_current.size.x * scale),
                std::max(1.0, surface->m_current.size.y * scale),
            };
            const auto clippedDrawBox = intersectBox({drawBox.x, drawBox.y, drawBox.width, drawBox.height}, bounds);
            if (!clippedDrawBox)
                return;

            const auto subUVTL = surface_uv_top_left(surface);
            const auto subUVBR = surface_uv_bottom_right(surface);
            ctx.m_data.primarySurfaceUVTopLeft = subUVTL;
            ctx.m_data.primarySurfaceUVBottomRight = subUVBR;
            ctx.m_data.currentWindow = nullptr;

            CHyprOpenGLImpl::STextureRenderData subsurfaceData;
            subsurfaceData.a = alpha;
            subsurfaceData.allowCustomUV = subUVTL.x >= 0.0 && subUVBR.x >= 0.0;
            subsurfaceData.blockBlurOptimization = true;
            g_pHyprOpenGL->renderTexture(ctx, subsurfaceTexture, to_cbox(*clippedDrawBox), subsurfaceData);
        },
        nullptr);

    return true;
}

bool draw_window_surface_tree(Render::CRenderContext& ctx, const SceneTarget& target, const Box& box, const Box& bounds) {
    return draw_live_window_surface_tree(ctx, target.window, box, bounds, 1.0F, true);
}

Box title_backdrop_box(const Box& previewBox) {
    return Box{
        previewBox.x + Style::kTitleBackdropInset,
        previewBox.y + Style::kTitleBackdropInset,
        std::max(24.0, std::min(previewBox.w - Style::kTitleBackdropInset * 2.0,
                                std::max(Style::kTitleBackdropMinWidth, previewBox.w * Style::kTitleBackdropMaxWidthRatio))),
        std::min(Style::kTitleBackdropMaxHeight, std::max(Style::kTitleBackdropMinHeight, previewBox.h * Style::kTitleBackdropHeightRatio)),
    };
}

Box title_text_box(const Box& titleBackdrop) {
    return Box{
        titleBackdrop.x + Style::kTitleTextInsetX,
        titleBackdrop.y + Style::kTitleTextInsetY,
        std::max(24.0, titleBackdrop.w - Style::kTitleTextInsetX * 2.0),
        std::max(14.0, titleBackdrop.h - Style::kTitleTextInsetY * 2.0),
    };
}

void draw_window_preview(Render::CRenderContext& ctx, RenderState& state, const SceneTarget& target, const Box& drawBox, const Box& bounds, double overlayAlpha) {
    // The preview draw order is:
    // 1. shadow
    // 2. live surface, then matte fallback
    // 3. outline
    // 4. title backdrop + text
    const auto previewBox = insetBox(drawBox, Style::kPreviewInset, Style::kPreviewInset);
    const auto previewShape = preview_shape_for_window(target, previewBox);
    // Selection is outlined once around the whole stack, not around each card.
    const auto border = Style::previewBorder(false, static_cast<float>(0.92 * overlayAlpha));
    const auto shadowAlpha = target.selected ? 0.22F : 0.14F;
    if (const auto shadowBox = intersectBox(previewBox, bounds); shadowBox && shadowBox->w > 4.0 && shadowBox->h > 4.0) {
        const Config::CGradientValueData shadowGradient(Style::previewShadow(shadowAlpha * overlayAlpha));
        const auto presentation = target.window ? target.window->presentation().renderPresentation() : Render::SWindowRenderPresentation{};
        g_pHyprOpenGL->renderRoundedShadow(ctx, to_cbox(*shadowBox), previewShape.round, previewShape.roundingPower, 18,
                                           shadowGradient, 1.0F, presentation);
    }

    if (!draw_window_surface_tree(ctx, target, previewBox, bounds)) {
        draw_rect(ctx, previewBox,
                  bounds,
                  Style::previewFallbackFill(target.selected, static_cast<float>((target.selected ? 0.82 : 0.74) * overlayAlpha)),
                  previewShape.round,
                  previewShape.roundingPower);
    }

    draw_outline_panel(ctx, drawBox, bounds, border, previewShape.round + 2, previewShape.roundingPower);

    const auto titleBackdrop = title_backdrop_box(previewBox);
    if (titleBackdrop.w > 8.0 && titleBackdrop.h > 8.0)
        draw_rect(ctx, titleBackdrop,
                  bounds,
                  Style::titleBackdrop(static_cast<float>(0.72 * overlayAlpha)),
                  Style::kTitleBackdropRound);
    // Rasterize title text against the steady-state card width so opening and
    // preview transitions scale one cached texture instead of creating a new
    // texture on every animated frame.
    const auto steadyTextBox = title_text_box(title_backdrop_box(insetBox(target.box, Style::kPreviewInset, Style::kPreviewInset)));
    const auto steadyClipped = intersectBox(steadyTextBox, bounds);
    const int stableTextMaxWidth = steadyClipped && steadyClipped->w > 4.0
        ? std::max(1, iround(steadyClipped->w))
        : 0;
    draw_text(ctx, state,
              target.label,
              title_text_box(titleBackdrop),
              bounds,
              Style::titleText(static_cast<float>(overlayAlpha)),
              15,
              500,
              stableTextMaxWidth);
}

} // namespace

void snapshotBackdropLayers(const Model& model, RenderState& state) {
    // The backdrop is captured separately from window targets so overview can
    // recreate "wallpaper beneath previews" without mutating the normal window
    // render order.
    state.clearBackdropSnapshots();

    for (const auto& region : model.monitors()) {
        auto monitor = region.monitor;
        if (!monitor)
            continue;

        const auto snapshotLayerList = [&](const auto& layerList) {
            for (const auto& layerRef : layerList) {
                auto layer = layerRef.lock();
                if (!layer || !layer->mapped())
                    continue;

                auto snapshot = g_pHyprRenderer->makeSnapshotFB(layer);
                if (!snapshot || !snapshot->isAllocated() || !snapshot->getTexture())
                    continue;

                state.appendBackdropSnapshot(monitor->m_id, std::move(snapshot));
            }
        };

        snapshotLayerList(monitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND]);
        snapshotLayerList(monitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM]);
    }
}

void enqueueMonitorBackdrop(Render::CRenderContext& ctx, PHLMONITOR monitor, const RenderState& state) {
    if (!monitor)
        return;

    // Queue every backdrop operation in render-pass order. Drawing a live layer
    // texture here would happen before the queued clear executes and the clear
    // would erase it when the pass is rendered.
    g_pHyprRenderer->addPassElement(ctx, makeUnique<CClearPassElement>(CClearPassElement::SClearData{
        Style::matteBackground(),
    }));

    const auto* snapshots = state.backdropSnapshotsForMonitor(monitor->m_id);
    if (!snapshots)
        return;

    const CRegion damage{0, 0, monitor->m_transformedSize.x, monitor->m_transformedSize.y};
    for (const auto& snapshot : *snapshots) {
        if (!snapshot || !snapshot->isAllocated())
            continue;

        const auto texture = snapshot->getTexture();
        if (!texture)
            continue;

        CTexPassElement::SRenderData data;
        data.tex = texture;
        data.box = CBox{0, 0, monitor->m_transformedSize.x, monitor->m_transformedSize.y};
        data.damage = damage;
        data.a = 1.0F;
        data.blockBlurOptimization = true;
        g_pHyprRenderer->addPassElement(ctx, makeUnique<CTexPassElement>(std::move(data)));
    }
}

void drawSceneMonitor(Render::CRenderContext& ctx, const SceneMonitor& scene, steady_tp now, RenderState& state) {
    const auto progress = state.overlayProgress(scene.monitorId, now, true);
    if (progress <= 0.0)
        return;

    std::optional<Box> selectionBox;

    // Draw window targets, then one monitor-local selection outline on top.
    for (const auto& workspace : scene.workspaces) {
        for (const auto& target : workspace.targets) {
            if (target.type != TargetType::Window)
                continue;
            const auto previewBox = state.animatedPreviewBox(target.kartaId, scene.monitorId, target.window, target.box);
            const auto drawBox = scaled_target_box(previewBox, progress);
            draw_window_preview(ctx, state, target, drawBox, scene.box, progress);
            if (target.selected)
                selectionBox = selectionBox ? unionBox(*selectionBox, previewBox) : previewBox;
        }
    }

    if (!selectionBox && scene.selectionBox)
        selectionBox = *scene.selectionBox;

    if (selectionBox) {
        const auto animatedSelectionBox = scaled_target_box(
            state.animatedSelectionBox(*selectionBox, scene.monitorId, now), progress);
        draw_outline_panel(ctx, centerScaleBox(animatedSelectionBox, Style::kSelectionOutlineScale),
                           scene.box,
                           Style::selectionOutline(static_cast<float>(0.96 * progress)),
                           18,
                           2.0F);
    }
}

// Both the centered desktop HUD and compact overview map share this thumbnail
// card renderer. Hit-testing consumes the unmodified logical boxes from `map`.
void drawKartaMap(Render::CRenderContext& ctx, const Minimap::RenderMap& renderMap, double alpha, double scale, RenderState& state) {
    const auto& map = renderMap.map;
    if (renderMap.cells.empty() || alpha <= 0)
        return;

    const bool desktopCenter = map.mode == Minimap::MapMode::DesktopCenter;
    // OpenGL consumes monitor pixel coordinates, while map geometry and input
    // use logical workarea coordinates. Scale exactly once, at this boundary.
    const auto pixels = [scale](const Box& b) { return Box{b.x * scale, b.y * scale, b.w * scale, b.h * scale}; };
    const auto rect = [&](Render::CRenderContext& context, const Box& b, const Box& clip, const CHyprColor& color, int round) {
        draw_rect(context, pixels(b), pixels(clip), color, iround(round * scale));
    };
    const auto text = [&](Render::CRenderContext& context, RenderState& cache, const std::string& label, const Box& b,
                          const Box& clip, const CHyprColor& color, int pt, int weight = 400) {
        draw_text(context, cache, label, pixels(b), pixels(clip), color, iround(pt * scale), weight);
    };
    const auto outline = [&](Render::CRenderContext& context, const Box& b, const Box& clip, const CHyprColor& color, int round, double borderWidth = 2.0) {
        draw_outline_panel(context, pixels(b), pixels(clip), color, iround(round * scale), 2.0F, borderWidth * scale);
    };

    const auto& bounds = map.panel;
    const float a = static_cast<float>(alpha);
    const int panelRound = desktopCenter ? 16 : 12;
    const int cardRound = desktopCenter ? 10 : 7;

    {
        const Config::CGradientValueData shadowGradient(Style::previewShadow((desktopCenter ? 0.42F : 0.30F) * a));
        g_pHyprOpenGL->renderRoundedShadow(ctx, to_cbox(pixels(bounds)), iround(panelRound * scale), 2.0F,
                                           std::max(1, iround((desktopCenter ? 24 : 16) * scale)),
                                           shadowGradient, 1.0F, Render::SWindowRenderPresentation{});
    }

    rect(ctx, bounds, bounds, Style::titleBackdrop((desktopCenter ? 0.94F : 0.92F) * a), panelRound);
    outline(ctx, bounds, bounds, Style::previewBorder(false, 0.72F * a), panelRound, 1.25);

    const std::string header = desktopCenter ? "KARTA WORKSPACES" : "KARTA MAP";
    text(ctx, state, header,
         {bounds.x + (desktopCenter ? 18.0 : 12.0), bounds.y + (desktopCenter ? 10.0 : 7.0),
          bounds.w - (desktopCenter ? 36.0 : 24.0), desktopCenter ? 18.0 : 15.0},
         bounds, Style::titleText(a), desktopCenter ? 14 : 12, 600);

    for (const auto& renderCell : renderMap.cells) {
        const auto& cell = renderCell.cell;
        const auto& b = cell.box;
        const bool dashed = cell.create || cell.karta.synthetic || cell.karta.temporary;

        if (dashed) {
            rect(ctx, b, bounds, Style::previewFallbackFill(false, 0.34F * a), cardRound);
            // Dashed edges distinguish temporary/possible destinations from
            // retained kartas even without color perception.
            for (double x = b.x + 2.0; x < b.x + b.w - 2.0; x += 8.0) {
                const double w = std::min(4.0, b.x + b.w - 2.0 - x);
                rect(ctx, {x, b.y, w, 1.0}, bounds, Style::previewBorder(false, 0.90F * a), 0);
                rect(ctx, {x, b.y + b.h - 1.0, w, 1.0}, bounds, Style::previewBorder(false, 0.90F * a), 0);
            }
            for (double y = b.y + 2.0; y < b.y + b.h - 2.0; y += 8.0) {
                const double h = std::min(4.0, b.y + b.h - 2.0 - y);
                rect(ctx, {b.x, y, 1.0, h}, bounds, Style::previewBorder(false, 0.90F * a), 0);
                rect(ctx, {b.x + b.w - 1.0, y, 1.0, h}, bounds, Style::previewBorder(false, 0.90F * a), 0);
            }
        } else {
            rect(ctx, b, bounds, Style::previewFallbackFill(cell.current, 0.90F * a), cardRound);
            outline(ctx, b, bounds, Style::previewBorder(cell.current, 0.80F * a), cardRound, 1.0);
        }

        if (cell.create) {
            const double plusSize = std::clamp(std::min(b.w, b.h) * 0.42, 12.0, desktopCenter ? 26.0 : 18.0);
            text(ctx, state, "+",
                 {b.x + (b.w - plusSize) * 0.5, b.y + (b.h - plusSize) * 0.5, plusSize, plusSize},
                 bounds, Style::titleText(0.90F * a), desktopCenter ? 20 : 14, 600);
            continue;
        }

        const auto& preview = cell.previewBox;
        if (preview.w > 6.0 && preview.h > 6.0) {
            auto wellColor = Style::matteBackground();
            wellColor.a = 0.62F * a;
            rect(ctx, preview, bounds, wellColor, std::max(2, cardRound - 3));

            const auto previewPixels = pixels(preview);
            const int thumbRound = std::max(2, iround((desktopCenter ? 4.0 : 2.5) * scale));
            for (const auto& thumb : renderCell.windows) {
                const auto thumbPixels = pixels(thumb.box);
                if (!draw_live_window_surface_tree(ctx, thumb.window, thumbPixels, previewPixels, a, false, thumbRound)) {
                    rect(ctx, thumb.box, preview, Style::previewFallbackFill(true, 0.82F * a), desktopCenter ? 4 : 2);
                }
                outline(ctx, thumb.box, preview, Style::previewBorder(false, 0.55F * a), desktopCenter ? 4 : 2, 1.0);
            }

            if (renderCell.windows.empty() && desktopCenter && preview.w > 48.0 && preview.h > 22.0) {
                text(ctx, state, "Empty",
                     {preview.x + (preview.w - 48.0) * 0.5, preview.y + (preview.h - 16.0) * 0.5, 48.0, 16.0},
                     preview, Style::titleText(0.45F * a), 12, 400);
            }
        }

        const std::string badge = std::to_string(cell.number) + (cell.karta.synthetic || cell.karta.temporary ? "*" : "");
        if (desktopCenter) {
            const double stripTop = preview.y + preview.h + 3.0;
            const double stripH = std::max(12.0, b.y + b.h - stripTop - 3.0);
            const double pillW = std::min(b.w - 10.0, std::max(20.0, badge.size() * 9.0 + 10.0));
            const Box pill{b.x + 5.0, stripTop, pillW, stripH};
            rect(ctx, pill, b,
                 cell.current || cell.selected ? Style::previewFallbackFill(true, 0.96F * a) : Style::titleBackdrop(0.86F * a),
                 4);
            text(ctx, state, badge,
                 {pill.x + 4.0, pill.y + 1.0, std::max(8.0, pill.w - 8.0), std::max(8.0, pill.h - 2.0)},
                 b, Style::titleText(a), 12, 600);

            const std::string caption = !cell.karta.summary.empty()
                ? cell.karta.summary
                : (cell.karta.windowCount == 0 ? "Empty" : std::to_string(cell.karta.windowCount) + "w");
            const double captionX = pill.x + pill.w + 6.0;
            const double captionW = b.x + b.w - 6.0 - captionX;
            if (captionW > 18.0) {
                text(ctx, state, caption, {captionX, stripTop + 1.0, captionW, std::max(10.0, stripH - 2.0)},
                     b, Style::titleText(0.92F * a), 12, 500);
            }
        } else {
            const std::string compactLabel = !cell.karta.summary.empty() && b.w >= 72.0
                ? badge + " " + cell.karta.summary
                : badge;
            const double pillW = std::min(b.w - 10.0, std::max(20.0, compactLabel.size() * 6.8 + 10.0));
            const double pillH = std::min(b.h - 6.0, 17.0);
            const Box pill{b.x + 4.0, b.y + 4.0, pillW, pillH};
            rect(ctx, pill, b, Style::titleBackdrop(0.84F * a), 4);
            text(ctx, state, compactLabel,
                 {pill.x + 4.0, pill.y + 1.0, std::max(8.0, pill.w - 8.0), std::max(8.0, pill.h - 2.0)},
                 b, Style::titleText(a), 11, 600);
        }

        if (cell.current) {
            const double dot = desktopCenter ? 6.0 : 4.0;
            rect(ctx, {b.x + b.w - dot - 5.0, b.y + 5.0, dot, dot}, bounds, Style::titleText(a), iround(dot * 0.5));
        }
    }

    std::optional<Box> selectionOutline = renderMap.selectionOutlineBox;
    if (!selectionOutline) {
        for (const auto& rc : renderMap.cells) {
            if (rc.cell.selected) {
                selectionOutline = rc.cell.box;
                break;
            }
        }
    }
    if (selectionOutline) {
        outline(ctx, *selectionOutline, bounds, Style::selectionOutline(a), cardRound, desktopCenter ? 2.5 : 2.0);
    }

    std::string footer;
    for (const auto& rc : renderMap.cells) {
        if (rc.cell.current) {
            footer = "Now " + std::to_string(rc.cell.number);
            if (!rc.cell.karta.summary.empty())
                footer += ": " + rc.cell.karta.summary;
        }
    }
    for (const auto& rc : renderMap.cells) {
        if (rc.cell.selected && !rc.cell.current) {
            footer += "  /  View " + std::to_string(rc.cell.number);
            if (!rc.cell.karta.summary.empty())
                footer += ": " + rc.cell.karta.summary;
        }
    }
    if (footer.empty())
        footer = "Karta map";
    if (map.left) footer += " <";
    if (map.up) footer += " ^";
    if (map.down) footer += " v";
    if (map.right) footer += " >";
    text(ctx, state, footer,
         {bounds.x + (desktopCenter ? 18.0 : 12.0), bounds.y + bounds.h - (desktopCenter ? 26.0 : 20.0),
          bounds.w - (desktopCenter ? 36.0 : 24.0), desktopCenter ? 18.0 : 15.0},
         bounds, Style::titleText(0.92F * a), desktopCenter ? 13 : 11, 500);
}

} // namespace Overview
