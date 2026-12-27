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
#include <string_view>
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

#include "overview/render/style.h"
#include "overview/scene/geometry_utils.h"

namespace Overview {
namespace {

using KartaCore::Box;
using Render::GL::CHyprOpenGLImpl;
using Render::GL::g_pHyprOpenGL;

// Render APIs expect integer-ish boxes; overview layout math works in doubles.
int iround(double value) {
    return static_cast<int>(std::lround(value));
}

// OpenGL consumes monitor pixel coordinates, while scene/map geometry and input
// use logical workarea coordinates. Scale once at the draw boundary via this
// shared helper for both overview scenes and the karta minimap.
struct PixelSpace {
    double scale = 1.0;

    explicit PixelSpace(double s) : scale((std::isfinite(s) && s > 0.0) ? s : 1.0) {}

    Box box(const Box& b) const {
        return {b.x * scale, b.y * scale, b.w * scale, b.h * scale};
    }

    int length(double value) const {
        return std::max(0, iround(value * scale));
    }

    int positiveLength(double value) const {
        return std::max(1, iround(value * scale));
    }

    int fontPt(int pt) const {
        return std::max(1, iround(static_cast<double>(pt) * scale));
    }

    double borderWidth(double width) const {
        return width * scale;
    }
};

size_t utf8_codepoint_count(std::string_view text) {
    size_t count = 0;
    for (unsigned char byte : text) {
        if ((byte & 0xC0U) != 0x80U)
            ++count;
    }
    return count;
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
    if (text.empty() || !g_pHyprRenderer)
        return nullptr;

    const int safePt = std::max(1, pt);
    const auto key = text_cache_key(text, color, safePt, maxWidth, weight);
    if (const auto texture = state.findTextTexture(key))
        return texture;

    auto texture = g_pHyprRenderer->renderText(text, color.stripA(), safePt, false, "", maxWidth, weight);
    if (texture)
        state.storeTextTexture(key, texture);
    return texture;
}

enum class TextAlign {
    Left,
    Center,
    Right,
};

void draw_text(Render::CRenderContext& ctx, RenderState& state, const std::string& text, const Box& box, const Box& bounds, const CHyprColor& color, int pt, int weight = 400, int stableMaxWidth = 0, TextAlign align = TextAlign::Left) {
    if (!g_pHyprOpenGL)
        return;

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
    double drawX = clipped->x;
    if (align == TextAlign::Center)
        drawX = clipped->x + std::max(0.0, (clipped->w - width) * 0.5);
    else if (align == TextAlign::Right)
        drawX = clipped->x + std::max(0.0, clipped->w - width);
    const Box drawBox{
        drawX,
        clipped->y + std::max(0.0, (clipped->h - height) * 0.5),
        width,
        height,
    };
    const auto quad = clipTextureQuad(drawBox, bounds);
    if (!quad)
        return;

    const auto renderStateGuard = ctx.saveDrawState();
    CHyprOpenGLImpl::STextureRenderData data;
    data.a = static_cast<float>(color.a);
    data.blockBlurOptimization = true;
    if (quad->useCustomUV) {
        const Vector2D uvTL{quad->uvTopLeftX, quad->uvTopLeftY};
        const Vector2D uvBR{quad->uvBottomRightX, quad->uvBottomRightY};
        ctx.m_data.primarySurfaceUVTopLeft = uvTL;
        ctx.m_data.primarySurfaceUVBottomRight = uvBR;
        data.primarySurfaceUVTopLeft = uvTL;
        data.primarySurfaceUVBottomRight = uvBR;
        data.allowCustomUV = true;
    }
    g_pHyprOpenGL->renderTexture(ctx, texture, to_cbox(quad->box), data);
}

void draw_rect(Render::CRenderContext& ctx, const Box& box, const Box& bounds, const CHyprColor& color, int round, float roundingPower = 2.0F) {
    if (!g_pHyprOpenGL)
        return;

    const auto clipped = intersectBox(box, bounds);
    if (!clipped)
        return;

    CHyprOpenGLImpl::SRectRenderData data;
    data.round = std::max(0, round);
    data.roundingPower = roundingPower;
    g_pHyprOpenGL->renderRect(ctx, to_cbox(*clipped), color, data);
}

void draw_outline_panel(Render::CRenderContext& ctx, const Box& box, const Box& bounds, const CHyprColor& color, int round, float roundingPower = 2.0F, double borderWidth = Style::kOutlineBorderWidth) {
    if (!g_pHyprOpenGL)
        return;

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
// the preview has been scaled down into overview space, expressed in output pixels.
PreviewShape preview_shape_for_window(const SceneTarget& target, const Box& logicalBox, const PixelSpace& px) {
    PreviewShape shape;
    shape.round = px.length(Style::kDefaultRound);
    if (!target.window)
        return shape;

    const auto sourceBox = target.window->getWindowMainSurfaceBox();
    if (sourceBox.w <= 1.0 || sourceBox.h <= 1.0)
        return shape;

    const auto previewScale = std::min(logicalBox.w / std::max(1.0, sourceBox.w),
                                       logicalBox.h / std::max(1.0, sourceBox.h));
    const auto minRoundPx = px.positiveLength(4.0);
    const auto maxRoundPx = std::max(minRoundPx, iround(std::min(logicalBox.w, logicalBox.h) * px.scale * 0.5));
    shape.round = std::clamp(px.length(target.window->presentation().rounding() * previewScale), minRoundPx, maxRoundPx);
    shape.roundingPower = target.window->presentation().roundingPower();
    return shape;
}

// Overview previews want the window's main wl_surface even when the window owns
// subsurfaces/popups. `getSolitaryResource()` only works for single-surface
// windows, which is why multi-surface apps such as Firefox ended up blank here.
SP<CWLSurfaceResource> resolve_window_main_surface(const PHLWINDOW& window) {
    if (!window)
        return nullptr;

    return window->resource();
}

// For live-surface previews, use the window's real main-surface box as the
// source aspect ratio. `surfaceLogicalBox()` describes already-cropped content
// and can over-zoom xdg-shell windows when the preview is scaled down.
CBox preview_surface_source_box(const PHLWINDOW& window) {
    if (!window)
        return {};

    return window->getWindowMainSurfaceBox();
}

// Per Wayland wp_viewport, viewport.source is in surface-local coordinates
// (post-transform, divided by buffer scale), which Hyprland exposes via
// `m_current.sourceSize()`. Fall back to raw bufferSize only if unavailable.
Vector2D surface_viewport_denom(const SP<CWLSurfaceResource>& surface) {
    if (!surface)
        return {};

    const auto sourceSize = surface->m_current.sourceSize();
    if (sourceSize.x > 0.0 && sourceSize.y > 0.0)
        return sourceSize;

    return surface->m_current.bufferSize;
}

Vector2D surface_uv_top_left(const SP<CWLSurfaceResource>& surface) {
    if (!surface || !surface->m_current.viewport.hasSource)
        return Vector2D(-1, -1);

    const auto& src = surface->m_current.viewport.source;
    const auto denom = surface_viewport_denom(surface);
    if (denom.x <= 0.0 || denom.y <= 0.0 || src.width <= 0.0 || src.height <= 0.0)
        return Vector2D(-1, -1);

    return Vector2D(std::clamp(src.x / denom.x, 0.0, 1.0),
                    std::clamp(src.y / denom.y, 0.0, 1.0));
}

Vector2D surface_uv_bottom_right(const SP<CWLSurfaceResource>& surface) {
    if (!surface || !surface->m_current.viewport.hasSource)
        return Vector2D(-1, -1);

    const auto& src = surface->m_current.viewport.source;
    const auto denom = surface_viewport_denom(surface);
    if (denom.x <= 0.0 || denom.y <= 0.0 || src.width <= 0.0 || src.height <= 0.0)
        return Vector2D(-1, -1);

    return Vector2D(std::clamp((src.x + src.width) / denom.x, 0.0, 1.0),
                    std::clamp((src.y + src.height) / denom.y, 0.0, 1.0));
}

// Overview draws directly from the window's live wl_surface tree. This avoids
// depending on Hyprland's private snapshot framebuffer cache, which is no
// longer exposed through the current render API.
bool draw_live_window_surface_tree(Render::CRenderContext& ctx, const PHLWINDOW& window, const Box& box, const Box& bounds,
                                   float alpha, bool requireSameMonitor,
                                   std::optional<PreviewShape> shapeOverride = std::nullopt) {
    if (!g_pHyprOpenGL || !window || !window->mapped() || alpha <= 0.0F)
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

    const auto scale = std::min(box.w / std::max(1.0, sourceBox.width),
                                box.h / std::max(1.0, sourceBox.height));
    if (!std::isfinite(scale) || scale <= 0.0)
        return false;

    const Box centeredBox{
        box.x + (box.w - sourceBox.width * scale) * 0.5,
        box.y + (box.h - sourceBox.height * scale) * 0.5,
        sourceBox.width * scale,
        sourceBox.height * scale,
    };

    const auto surfaceUVTL = surface_uv_top_left(mainSurface);
    const auto surfaceUVBR = surface_uv_bottom_right(mainSurface);
    const auto mainQuad = clipTextureQuad(centeredBox, bounds, surfaceUVTL.x, surfaceUVTL.y, surfaceUVBR.x, surfaceUVBR.y);
    if (!mainQuad)
        return false;

    // Save every mutable render-state field we touch so overview drawing leaves
    // the surrounding render pass exactly as it found it.
    const auto renderStateGuard = ctx.saveDrawState();

    const Vector2D mainFinalUVTL{mainQuad->uvTopLeftX, mainQuad->uvTopLeftY};
    const Vector2D mainFinalUVBR{mainQuad->uvBottomRightX, mainQuad->uvBottomRightY};
    ctx.m_data.primarySurfaceUVTopLeft = mainFinalUVTL;
    ctx.m_data.primarySurfaceUVBottomRight = mainFinalUVBR;
    ctx.m_data.currentWindow = nullptr;

    PreviewShape shape;
    if (shapeOverride) {
        shape.round = std::clamp(shapeOverride->round, 0, std::max(0, iround(std::min(mainQuad->box.w, mainQuad->box.h) * 0.5)));
        shape.roundingPower = shapeOverride->roundingPower;
    } else {
        SceneTarget targetStub;
        targetStub.window = window;
        const PixelSpace px(monitor->m_scale);
        const Box logicalCentered{
            centeredBox.x / px.scale,
            centeredBox.y / px.scale,
            centeredBox.w / px.scale,
            centeredBox.h / px.scale,
        };
        shape = preview_shape_for_window(targetStub, logicalCentered, px);
    }

    CHyprOpenGLImpl::STextureRenderData data;
    data.a = alpha;
    data.round = shape.round;
    data.roundingPower = shape.roundingPower;
    data.allowCustomUV = mainQuad->useCustomUV;
    data.primarySurfaceUVTopLeft = mainFinalUVTL;
    data.primarySurfaceUVBottomRight = mainFinalUVBR;
    data.blockBlurOptimization = true;
    g_pHyprOpenGL->renderTexture(ctx, texture, to_cbox(mainQuad->box), data);

    rootResource->breadthfirst(
        [&](const SP<CWLSurfaceResource>& surface, const Vector2D& offset, void*) {
            if (!surface || surface == mainSurface)
                return;

            const auto subsurfaceTexture = surface->m_current.texture;
            if (!subsurfaceTexture || surface->m_current.size.x <= 1.0 || surface->m_current.size.y <= 1.0)
                return;

            const Box drawBox{
                centeredBox.x + offset.x * scale,
                centeredBox.y + offset.y * scale,
                std::max(1.0, surface->m_current.size.x * scale),
                std::max(1.0, surface->m_current.size.y * scale),
            };
            const auto subUVTL = surface_uv_top_left(surface);
            const auto subUVBR = surface_uv_bottom_right(surface);
            const auto subQuad = clipTextureQuad(drawBox, bounds, subUVTL.x, subUVTL.y, subUVBR.x, subUVBR.y);
            if (!subQuad)
                return;

            const Vector2D finalSubUVTL{subQuad->uvTopLeftX, subQuad->uvTopLeftY};
            const Vector2D finalSubUVBR{subQuad->uvBottomRightX, subQuad->uvBottomRightY};
            ctx.m_data.primarySurfaceUVTopLeft = finalSubUVTL;
            ctx.m_data.primarySurfaceUVBottomRight = finalSubUVBR;
            ctx.m_data.currentWindow = nullptr;

            CHyprOpenGLImpl::STextureRenderData subsurfaceData;
            subsurfaceData.a = alpha;
            subsurfaceData.allowCustomUV = subQuad->useCustomUV;
            subsurfaceData.primarySurfaceUVTopLeft = finalSubUVTL;
            subsurfaceData.primarySurfaceUVBottomRight = finalSubUVBR;
            subsurfaceData.blockBlurOptimization = true;
            g_pHyprOpenGL->renderTexture(ctx, subsurfaceTexture, to_cbox(subQuad->box), subsurfaceData);
        },
        nullptr);

    return true;
}

bool draw_window_surface_tree(Render::CRenderContext& ctx, const SceneTarget& target, const Box& boxPx, const Box& boundsPx, const PreviewShape& shapePx) {
    return draw_live_window_surface_tree(ctx, target.window, boxPx, boundsPx, 1.0F, true, shapePx);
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

void draw_window_preview(Render::CRenderContext& ctx, RenderState& state, const SceneTarget& target, const Box& drawBox, const Box& bounds, double overlayAlpha, const PixelSpace& px) {
    if (!g_pHyprOpenGL)
        return;

    // The preview draw order is:
    // 1. shadow
    // 2. live surface, then matte fallback
    // 3. outline
    // 4. title backdrop + text
    const auto previewBox = insetBox(drawBox, Style::kPreviewInset, Style::kPreviewInset);
    const auto previewBoxPx = px.box(previewBox);
    const auto drawBoxPx = px.box(drawBox);
    const auto boundsPx = px.box(bounds);
    const auto previewShape = preview_shape_for_window(target, previewBox, px);
    // Selection is outlined once around the whole stack, not around each card.
    const auto border = Style::previewBorder(false, static_cast<float>(0.92 * overlayAlpha));
    const auto shadowAlpha = target.selected ? 0.22F : 0.14F;
    if (const auto shadowBox = intersectBox(previewBoxPx, boundsPx); shadowBox && shadowBox->w > 4.0 && shadowBox->h > 4.0) {
        const Config::CGradientValueData shadowGradient(Style::previewShadow(shadowAlpha * static_cast<float>(overlayAlpha)));
        const auto presentation = target.window ? target.window->presentation().renderPresentation() : Render::SWindowRenderPresentation{};
        g_pHyprOpenGL->renderRoundedShadow(ctx, to_cbox(*shadowBox), previewShape.round, previewShape.roundingPower, px.positiveLength(18.0),
                                           shadowGradient, 1.0F, presentation);
    }

    if (!draw_window_surface_tree(ctx, target, previewBoxPx, boundsPx, previewShape)) {
        draw_rect(ctx, previewBoxPx,
                  boundsPx,
                  Style::previewFallbackFill(target.selected, static_cast<float>((target.selected ? 0.82 : 0.74) * overlayAlpha)),
                  previewShape.round,
                  previewShape.roundingPower);
    }

    draw_outline_panel(ctx, drawBoxPx, boundsPx, border, previewShape.round + px.length(2.0), previewShape.roundingPower,
                       px.borderWidth(Style::kOutlineBorderWidth));

    const auto titleBackdrop = title_backdrop_box(previewBox);
    if (titleBackdrop.w > 8.0 && titleBackdrop.h > 8.0) {
        draw_rect(ctx, px.box(titleBackdrop),
                  boundsPx,
                  Style::titleBackdrop(static_cast<float>(0.72 * overlayAlpha)),
                  px.length(Style::kTitleBackdropRound));
    }
    // Rasterize title text against the steady-state card width so opening and
    // preview transitions scale one cached texture instead of creating a new
    // texture on every animated frame.
    const auto steadyTextBox = title_text_box(title_backdrop_box(insetBox(target.box, Style::kPreviewInset, Style::kPreviewInset)));
    const auto steadyClippedPx = intersectBox(px.box(steadyTextBox), boundsPx);
    const int stableTextMaxWidth = steadyClippedPx && steadyClippedPx->w > 4.0
        ? std::max(1, iround(steadyClippedPx->w))
        : 0;
    draw_text(ctx, state,
              target.label,
              px.box(title_text_box(titleBackdrop)),
              boundsPx,
              Style::titleText(static_cast<float>(overlayAlpha)),
              px.fontPt(15),
              500,
              stableTextMaxWidth);
}

struct MinimapDrawStyle {
    bool   desktopCenter = false;
    bool   focusedMonitor = true;
    float  alpha = 1.0F;
    float  focusWeight = 0.0F;
    double uiScale = 1.0;
    double panelRound = 12.0;
    double cardRound = 7.0;
};

void draw_scaled_rect(Render::CRenderContext& ctx, const PixelSpace& px, const Box& b, const Box& clip, const CHyprColor& color, double round) {
    draw_rect(ctx, px.box(b), px.box(clip), color, px.length(round));
}

void draw_scaled_text(Render::CRenderContext& ctx, RenderState& state, const PixelSpace& px, const std::string& label, const Box& b, const Box& clip, const CHyprColor& color, int pt, int weight = 400, int stableMaxWidth = 0, TextAlign align = TextAlign::Left) {
    draw_text(ctx, state, label, px.box(b), px.box(clip), color, px.fontPt(pt), weight, stableMaxWidth, align);
}

void draw_scaled_outline(Render::CRenderContext& ctx, const PixelSpace& px, const Box& b, const Box& clip, const CHyprColor& color, double round, double borderWidth = 2.0) {
    draw_outline_panel(ctx, px.box(b), px.box(clip), color, px.length(round), 2.0F, px.borderWidth(borderWidth));
}

int bucketed_text_max_width(const PixelSpace& px, double logicalWidth) {
    const int widthPx = std::max(1, px.length(logicalWidth));
    return std::max(64, ((widthPx + 63) / 64) * 64);
}

void draw_minimap_panel_chrome(Render::CRenderContext& ctx, RenderState& state, const PixelSpace& px,
                               const Minimap::RenderMap& renderMap, const Box& bounds, const MinimapDrawStyle& style) {
    const double s = style.uiScale;
    const float w = style.focusWeight;
    const double shadowRadius = (18.0 + 10.0 * static_cast<double>(w)) * s;
    const float shadowAlpha = (0.34F + 0.16F * w) * style.alpha;
    const Config::CGradientValueData shadowGradient(Style::previewShadow(shadowAlpha));
    g_pHyprOpenGL->renderRoundedShadow(ctx, to_cbox(px.box(bounds)), px.length(style.panelRound), 2.0F,
                                       px.positiveLength(shadowRadius),
                                       shadowGradient, 1.0F, Render::SWindowRenderPresentation{});

    const float panelFillAlpha = (0.93F + 0.04F * w) * style.alpha;
    draw_scaled_rect(ctx, px, bounds, bounds, Style::minimapPanelFill(w, panelFillAlpha), style.panelRound);

    const float borderAlpha = (style.focusedMonitor ? (0.86F + 0.12F * w) : (0.72F + 0.24F * w)) * style.alpha;
    const double borderWidth = (style.focusedMonitor ? (1.75 + 0.85 * static_cast<double>(w)) : (1.35 + 1.15 * static_cast<double>(w))) * s;
    draw_scaled_outline(ctx, px, bounds, bounds, Style::minimapPanelBorder(style.focusedMonitor, w, borderAlpha), style.panelRound, borderWidth);

    // Subtle top accent bar draws eye immediately to the minimap and warms from
    // cyan (docked) to gold (map-focused).
    const double barW = std::min(bounds.w * 0.30, (84.0 + 40.0 * static_cast<double>(w)) * s);
    const double barH = std::max(2.0, 2.5 * s);
    if (barW >= 16.0) {
        draw_scaled_rect(ctx, px,
                         {bounds.x + (bounds.w - barW) * 0.5, bounds.y + 3.0 * s, barW, barH},
                         bounds, Style::minimapAccentBar(style.focusedMonitor, w, (0.78F + 0.20F * w) * style.alpha), barH * 0.5);
    }

    const double padX = (14.0 + 6.0 * static_cast<double>(w)) * s;
    const double headerTop = (7.5 + 2.5 * static_cast<double>(w)) * s;
    const double headerTextH = (15.0 + 4.0 * static_cast<double>(w)) * s;
    const std::string header = (style.desktopCenter || w >= 0.5F) ? "KARTA WORKSPACES" : "KARTA MAP";

    int selectedNumber = 0;
    for (const auto& rc : renderMap.cells) {
        if (rc.cell.selected && rc.cell.number > 0) {
            selectedNumber = rc.cell.number;
            break;
        }
    }
    const std::string counter = (selectedNumber > 0 && renderMap.map.totalKartas > 0)
        ? (std::to_string(selectedNumber) + " / " + std::to_string(renderMap.map.totalKartas))
        : std::string{};
    const double counterReserve = counter.empty() ? 0.0 : std::min(bounds.w * 0.28, (48.0 + 12.0 * static_cast<double>(w)) * s);
    const double headerW = std::max(12.0, bounds.w - padX * 2.0 - counterReserve);
    const int headerPt = std::max(10, iround(13.5 * s));
    draw_scaled_text(ctx, state, px, header,
                     {bounds.x + padX, bounds.y + headerTop, headerW, headerTextH},
                     bounds, Style::titleText((0.92F + 0.08F * w) * style.alpha), headerPt, 600,
                     bucketed_text_max_width(px, headerW));

    if (!counter.empty() && counterReserve >= 24.0) {
        const double counterX = bounds.x + bounds.w - padX - counterReserve + 4.0 * s;
        const double counterW = std::max(12.0, counterReserve - 4.0 * s);
        const auto counterColor = Style::minimapAccentBar(style.focusedMonitor, w, (0.90F + 0.10F * w) * style.alpha);
        draw_scaled_text(ctx, state, px, counter,
                         {counterX, bounds.y + headerTop, counterW, headerTextH},
                         bounds, counterColor, std::max(10, iround(12.5 * s)), 600,
                         bucketed_text_max_width(px, counterW), TextAlign::Right);
    }

    // Crisp edge overflow indicators when more kartas exist outside the 5x5 window.
    const auto& map = renderMap.map;
    const auto edgeColor = Style::minimapAccentBar(style.focusedMonitor, w, (0.72F + 0.24F * w) * style.alpha);
    const double edgeThick = std::max(2.0, 3.0 * s);
    const double edgeSpanV = std::min(bounds.h * 0.24, 44.0 * s);
    const double edgeSpanH = std::min(bounds.w * 0.20, 56.0 * s);
    if (map.left && edgeSpanV >= 8.0) {
        draw_scaled_rect(ctx, px,
                         {bounds.x + 2.0 * s, bounds.y + (bounds.h - edgeSpanV) * 0.5, edgeThick, edgeSpanV},
                         bounds, edgeColor, edgeThick * 0.5);
    }
    if (map.right && edgeSpanV >= 8.0) {
        draw_scaled_rect(ctx, px,
                         {bounds.x + bounds.w - edgeThick - 2.0 * s, bounds.y + (bounds.h - edgeSpanV) * 0.5, edgeThick, edgeSpanV},
                         bounds, edgeColor, edgeThick * 0.5);
    }
    if (map.up && edgeSpanH >= 8.0) {
        draw_scaled_rect(ctx, px,
                         {bounds.x + (bounds.w - edgeSpanH) * 0.5, bounds.y + 2.0 * s, edgeSpanH, edgeThick},
                         bounds, edgeColor, edgeThick * 0.5);
    }
    if (map.down && edgeSpanH >= 8.0) {
        draw_scaled_rect(ctx, px,
                         {bounds.x + (bounds.w - edgeSpanH) * 0.5, bounds.y + bounds.h - edgeThick - 2.0 * s, edgeSpanH, edgeThick},
                         bounds, edgeColor, edgeThick * 0.5);
    }
}

void draw_minimap_cell_thumbnails(Render::CRenderContext& ctx, RenderState& state, const PixelSpace& px,
                                  const Minimap::RenderCell& renderCell, const Box& bounds, const MinimapDrawStyle& style) {
    const auto& preview = renderCell.cell.previewBox;
    if (preview.w <= 6.0 || preview.h <= 6.0)
        return;

    const double s = style.uiScale;
    auto wellColor = Style::matteBackground();
    wellColor.a = 0.68F * style.alpha;
    draw_scaled_rect(ctx, px, preview, bounds, wellColor, std::max(2.0, style.cardRound - 3.0 * s));

    const auto previewPixels = px.box(preview);
    const double thumbRoundLogical = (2.5 + 1.5 * static_cast<double>(style.focusWeight)) * s;
    const PreviewShape thumbShape{
        .round = std::max(2, px.length(thumbRoundLogical)),
        .roundingPower = 2.0F,
    };
    for (const auto& thumb : renderCell.windows) {
        const auto thumbPixels = px.box(thumb.box);
        if (!draw_live_window_surface_tree(ctx, thumb.window, thumbPixels, previewPixels, style.alpha, false, thumbShape)) {
            draw_scaled_rect(ctx, px, thumb.box, preview, Style::previewFallbackFill(true, 0.86F * style.alpha), thumbRoundLogical);
        }
        draw_scaled_outline(ctx, px, thumb.box, preview, Style::previewBorder(false, 0.58F * style.alpha), thumbRoundLogical, std::max(1.0, s));
    }

    if (renderCell.windows.empty() && preview.w > 42.0 * s && preview.h > 18.0 * s) {
        const double emptyW = std::min(preview.w - 8.0, 52.0 * s);
        const double emptyH = std::min(preview.h - 4.0, 16.0 * s);
        draw_scaled_text(ctx, state, px, "Empty",
                         {preview.x + (preview.w - emptyW) * 0.5, preview.y + (preview.h - emptyH) * 0.5, emptyW, emptyH},
                         preview, Style::titleText(0.48F * style.alpha), std::max(10, iround(12.0 * s)), 400,
                         bucketed_text_max_width(px, emptyW), TextAlign::Center);
    }
}

void draw_minimap_cell_labels(Render::CRenderContext& ctx, RenderState& state, const PixelSpace& px,
                              const Minimap::Cell& cell, const Box& bounds, const MinimapDrawStyle& style) {
    const auto& b = cell.box;
    const auto& preview = cell.previewBox;
    const double s = style.uiScale;
    const std::string badge = std::to_string(cell.number) + (cell.karta.synthetic || cell.karta.temporary ? "*" : "");
    const double rawStripSpace = (b.y + b.h) - (preview.y + preview.h);

    if (rawStripSpace >= 12.0) {
        const double topPad = std::min(2.5 * s, rawStripSpace * 0.14);
        const double botPad = std::min(3.0 * s, rawStripSpace * 0.16);
        const double stripTop = preview.y + preview.h + topPad;
        const double stripH = std::max(9.0, b.y + b.h - stripTop - botPad);
        const double padX = std::min(5.0 * s, b.w * 0.06);
        const double pillW = std::min(b.w - padX * 2.0,
                                      std::max(18.0 * s, static_cast<double>(utf8_codepoint_count(badge)) * 8.5 * s + 9.0 * s));
        const Box pill{b.x + padX, stripTop, pillW, stripH};
        const auto pillBg = cell.selected
            ? Style::minimapSelectedBadgeFill(0.98F * style.alpha)
            : (cell.current ? Style::previewFallbackFill(true, 0.96F * style.alpha) : Style::titleBackdrop(0.86F * style.alpha));
        const auto pillFg = cell.selected
            ? Style::minimapSelectedBadgeText(style.alpha)
            : Style::titleText(style.alpha);
        draw_scaled_rect(ctx, px, pill, b, pillBg, std::min(4.0 * s, stripH * 0.35));
        const double pillTextPad = 2.5 * s;
        draw_scaled_text(ctx, state, px, badge,
                         {pill.x + pillTextPad, pill.y + 1.0, std::max(6.0, pill.w - pillTextPad * 2.0), std::max(7.0, pill.h - 2.0)},
                         b, pillFg, std::max(9, iround(12.0 * s)), 700,
                         bucketed_text_max_width(px, pill.w), TextAlign::Center);

        const std::string caption = !cell.karta.summary.empty()
            ? cell.karta.summary
            : (cell.karta.windowCount == 0 ? "Empty" : std::to_string(cell.karta.windowCount) + "w");
        const double captionX = pill.x + pill.w + 5.0 * s;
        const double captionW = b.x + b.w - padX - captionX;
        if (captionW > 16.0 * s) {
            draw_scaled_text(ctx, state, px, caption, {captionX, stripTop + 1.0, captionW, std::max(8.0, stripH - 2.0)},
                             b, Style::titleText((cell.selected ? 0.98F : 0.90F) * style.alpha),
                             std::max(9, iround(12.0 * s)), cell.selected ? 600 : 500,
                             bucketed_text_max_width(px, captionW));
        }
    } else {
        const std::string compactLabel = !cell.karta.summary.empty() && b.w >= 72.0 * s
            ? badge + " " + cell.karta.summary
            : badge;
        const double pillW = std::min(b.w - 8.0, std::max(18.0 * s, static_cast<double>(utf8_codepoint_count(compactLabel)) * 6.8 * s + 10.0 * s));
        const double pillH = std::min(b.h - 6.0, 17.0 * s);
        const Box pill{b.x + 4.0, b.y + 4.0, pillW, pillH};
        const auto pillBg = cell.selected ? Style::minimapSelectedBadgeFill(0.95F * style.alpha) : Style::titleBackdrop(0.86F * style.alpha);
        const auto pillFg = cell.selected ? Style::minimapSelectedBadgeText(style.alpha) : Style::titleText(style.alpha);
        draw_scaled_rect(ctx, px, pill, b, pillBg, 4.0 * s);
        draw_scaled_text(ctx, state, px, compactLabel,
                         {pill.x + 3.0, pill.y + 1.0, std::max(6.0, pill.w - 6.0), std::max(8.0, pill.h - 2.0)},
                         b, pillFg, std::max(9, iround(11.0 * s)), 600,
                         bucketed_text_max_width(px, pill.w), TextAlign::Center);
    }

    if (cell.current) {
        const double dot = (4.5 + 1.5 * static_cast<double>(style.focusWeight)) * s;
        draw_scaled_rect(ctx, px, {b.x + b.w - dot - 5.0 * s, b.y + 5.0 * s, dot, dot}, bounds,
                         Style::previewBorder(true, style.alpha), dot * 0.5);
    }
}

void draw_minimap_cell(Render::CRenderContext& ctx, RenderState& state, const PixelSpace& px,
                       const Minimap::RenderCell& renderCell, const Box& bounds, const MinimapDrawStyle& style) {
    const auto& cell = renderCell.cell;
    const auto& b = cell.box;
    const double s = style.uiScale;
    const bool ephemeral = cell.create || cell.karta.synthetic || cell.karta.temporary;

    if (ephemeral) {
        // Translucent fill + muted outline cleanly distinguishes temporary,
        // synthetic, and creation destinations in two draw calls (no per-dash loop).
        draw_scaled_rect(ctx, px, b, bounds, Style::previewFallbackFill(false, 0.38F * style.alpha), style.cardRound);
        draw_scaled_outline(ctx, px, b, bounds, Style::minimapCardBorder(false, 0.72F * style.alpha), style.cardRound, 1.3 * s);
    } else {
        draw_scaled_rect(ctx, px, b, bounds, Style::minimapCardFill(cell.current, cell.selected, 0.94F * style.alpha), style.cardRound);
        draw_scaled_outline(ctx, px, b, bounds, Style::minimapCardBorder(cell.current, (cell.current ? 0.95F : 0.80F) * style.alpha),
                            style.cardRound, (cell.current ? 1.6 : 1.1) * s);
    }

    if (cell.create) {
        const double plusSize = std::clamp(std::min(b.w, b.h) * 0.42, 12.0 * s, (18.0 + 8.0 * static_cast<double>(style.focusWeight)) * s);
        draw_scaled_text(ctx, state, px, "+",
                         {b.x + (b.w - plusSize) * 0.5, b.y + (b.h - plusSize) * 0.5, plusSize, plusSize},
                         bounds, Style::titleText(0.92F * style.alpha), std::max(12, iround(20.0 * s)), 600,
                         bucketed_text_max_width(px, plusSize), TextAlign::Center);
        return;
    }

    draw_minimap_cell_thumbnails(ctx, state, px, renderCell, bounds, style);
    draw_minimap_cell_labels(ctx, state, px, cell, bounds, style);
}

std::string build_minimap_footer_text(const Minimap::RenderMap& renderMap) {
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
    const auto& map = renderMap.map;
    if (map.left) footer += " <";
    if (map.up) footer += " ^";
    if (map.down) footer += " v";
    if (map.right) footer += " >";
    return footer;
}

} // namespace

void snapshotBackdropLayersForMonitor(const PHLMONITOR& monitor, RenderState& state) {
    if (!monitor || !g_pHyprRenderer || g_pHyprRenderer->context().m_renderingSnapshot)
        return;

    state.clearBackdropSnapshotsForMonitor(static_cast<int>(monitor->m_id));

    const auto snapshotLayerList = [&](const auto& layerList) {
        for (const auto& layerRef : layerList) {
            auto layer = layerRef.lock();
            if (!layer || !layer->mapped())
                continue;

            auto snapshot = g_pHyprRenderer->makeSnapshotFB(layer);
            if (!snapshot || !snapshot->isAllocated() || !snapshot->getTexture())
                continue;

            state.appendBackdropSnapshot(static_cast<int>(monitor->m_id), std::move(snapshot));
        }
    };

    snapshotLayerList(monitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND]);
    snapshotLayerList(monitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM]);
}

void snapshotBackdropLayers(const Model& model, RenderState& state) {
    // The backdrop is captured separately from window targets so overview can
    // recreate "wallpaper beneath previews" without mutating the normal window
    // render order.
    state.clearBackdropSnapshots();
    if (!g_pHyprRenderer || g_pHyprRenderer->context().m_renderingSnapshot)
        return;

    for (const auto& region : model.monitors())
        snapshotBackdropLayersForMonitor(region.monitor, state);
}

void enqueueMonitorBackdrop(Render::CRenderContext& ctx, const PHLMONITOR& monitor, const RenderState& state) {
    if (!monitor || !g_pHyprRenderer)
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
        if (!snapshot || !snapshot->isAllocated() || snapshot->m_size != monitor->m_transformedSize)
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

void drawSceneMonitor(Render::CRenderContext& ctx, const SceneMonitor& scene, double scale, steady_tp now, RenderState& state) {
    if (!g_pHyprOpenGL)
        return;

    const auto progress = state.overlayProgress(scene.monitorId, now, true);
    if (progress <= 0.0)
        return;

    const PixelSpace px(scale);
    std::optional<Box> selectionBox;

    // Draw window targets only, then one monitor-local selection outline on top.
    // Empty/synthetic Hyprland workspaces stay logical navigation targets and
    // are intentionally not drawn as workspace cards.
    for (const auto& workspace : scene.workspaces) {
        for (const auto& target : workspace.targets) {
            if (target.type != TargetType::Window)
                continue;
            const auto previewBox = state.animatedPreviewBox(target.kartaId, scene.monitorId, target.window, target.box);
            const auto drawBox = scaled_target_box(previewBox, progress);
            draw_window_preview(ctx, state, target, drawBox, scene.box, progress, px);
            if (target.selected)
                selectionBox = selectionBox ? unionBox(*selectionBox, previewBox) : previewBox;
        }
    }

    if (!selectionBox && scene.selectionBox)
        selectionBox = *scene.selectionBox;

    if (selectionBox) {
        const auto animatedSelectionBox = scaled_target_box(
            state.animatedSelectionBox(*selectionBox, scene.monitorId, now), progress);
        draw_outline_panel(ctx,
                           px.box(centerScaleBox(animatedSelectionBox, Style::kSelectionOutlineScale)),
                           px.box(scene.box),
                           Style::selectionOutline(static_cast<float>(0.96 * progress)),
                           px.length(18.0),
                           2.0F,
                           px.borderWidth(Style::kOutlineBorderWidth));
    }
}

// Both the centered desktop HUD and dynamic overview map share this thumbnail
// card renderer. Hit-testing consumes the unmodified logical boxes from `map`.
void drawKartaMap(Render::CRenderContext& ctx, const Minimap::RenderMap& renderMap, double alpha, double scale, RenderState& state) {
    if (!g_pHyprOpenGL || renderMap.cells.empty() || alpha <= 0.0)
        return;

    const auto& map = renderMap.map;
    const PixelSpace px(scale);

    // Dim the underlying overview window layer proportionally to map focus so
    // attention shifts cleanly onto the Karta map without altering window geometry.
    const double scrimAlpha = renderMap.backdropDimAlpha * alpha;
    if (scrimAlpha > 0.002 && renderMap.monitorBox.w > 0.0 && renderMap.monitorBox.h > 0.0) {
        draw_scaled_rect(ctx, px, renderMap.monitorBox, renderMap.monitorBox,
                         Style::minimapScrim(static_cast<float>(scrimAlpha)), 0.0);
    }

    const bool desktopCenter = map.mode == Minimap::MapMode::DesktopCenter;
    const double s = map.uiScale > 0.0 ? map.uiScale : 1.0;
    const double focusWeight = desktopCenter ? 1.0 : std::clamp(map.focusWeight, 0.0, 1.0);
    const double effectiveAlpha = std::clamp(alpha * renderMap.prominence, 0.0, 1.0);
    const MinimapDrawStyle style{
        .desktopCenter = desktopCenter,
        .focusedMonitor = renderMap.focusedMonitor,
        .alpha = static_cast<float>(effectiveAlpha),
        .focusWeight = static_cast<float>(focusWeight),
        .uiScale = s,
        .panelRound = (13.0 + 3.0 * focusWeight) * s,
        .cardRound = (8.0 + 2.0 * focusWeight) * s,
    };
    const auto& bounds = map.panel;

    draw_minimap_panel_chrome(ctx, state, px, renderMap, bounds, style);

    for (const auto& renderCell : renderMap.cells)
        draw_minimap_cell(ctx, state, px, renderCell, bounds, style);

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
        const double outlineWidth = (2.4 + 0.8 * focusWeight) * s;
        draw_scaled_outline(ctx, px, *selectionOutline, bounds, Style::selectionOutline(style.alpha),
                            style.cardRound, outlineWidth);
    }

    const double padX = (14.0 + 6.0 * focusWeight) * s;
    const double footerH = (26.0 + 8.0 * focusWeight) * s;
    const double footerTextW = std::max(12.0, bounds.w - padX * 2.0);
    const double footerTextH = std::max(10.0, footerH - (8.0 + 4.0 * focusWeight) * s);
    const double footerY = bounds.y + bounds.h - footerH + (4.0 + 2.0 * focusWeight) * s;
    const auto footer = build_minimap_footer_text(renderMap);
    draw_scaled_text(ctx, state, px, footer,
                     {bounds.x + padX, footerY, footerTextW, footerTextH},
                     bounds, Style::titleText((0.88F + 0.08F * style.focusWeight) * style.alpha),
                     std::max(10, iround(12.5 * s)), 500,
                     bucketed_text_max_width(px, footerTextW));
}

} // namespace Overview
