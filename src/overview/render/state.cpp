/**
 * @file overview/render/state.cpp
 * @brief Shared runtime state for overview rendering and animation.
 */
#include "overview/render/state.h"

#include <array>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/shared/animation/AnimationTree.hpp>
#include <hyprland/src/animation/AnimationManager.hpp>
#include <hyprland/src/render/Renderer.hpp>

#include "core/hyprland_runtime.h"
#include "core/window_key.h"
#include "overview/render/animation.h"
#include "overview/scene/geometry_utils.h"
#include "overview/scene/layout.h"

namespace Overview {
namespace {

using KartaCore::window_key;

Vector2D box_position(const KartaCore::Box& box) {
    return Vector2D(box.x, box.y);
}

Vector2D box_size(const KartaCore::Box& box) {
    return Vector2D(std::max(1.0, box.w), std::max(1.0, box.h));
}

bool valid_preview_box(const KartaCore::Box& box) {
    return finiteBox(box) && box.w > 1.0 && box.h > 1.0;
}

SP<Hyprutils::Animation::SAnimationPropertyConfig> preview_animation_config() {
    auto& animationTree = Config::animationTree();
    if (!animationTree)
        return nullptr;

    static constexpr std::array kCandidates = {
        "windows",
        "windowsMove",
        "fade",
        "global",
    };

    for (const auto* name : kCandidates) {
        if (auto config = animationTree->getAnimationPropertyConfig(name))
            return config;
    }

    for (const auto& [name, config] : animationTree->getAnimationConfig()) {
        if (!config)
            continue;

        if (name.find("window") != std::string::npos || name.find("fade") != std::string::npos)
            return config;
    }

    return nullptr;
}

void attach_preview_damage_callback(PHLANIMVAR<Vector2D>& animation, int monitorId) {
    if (!animation)
        return;

    animation->setUpdateCallback([monitorId](auto) {
        if (!g_pHyprRenderer)
            return;
        if (const auto monitor = KartaCore::HyprlandRuntime::monitorById(monitorId))
            g_pHyprRenderer->damageMonitor(monitor);
    });
}

} // namespace

void RenderState::clearSessionState() {
    openedAt_.clear();
    liveScenes_.clear();
    backdropSnapshots_.clear();
    selectionPulses_.clear();
    previewAnimations_.clear();
    textCache_.clear();
}

void RenderState::clearAll() {
    clearSessionState();
    lastOverviewActive_ = false;
}

bool RenderState::lastOverviewActive() const {
    return lastOverviewActive_;
}

void RenderState::setLastOverviewActive(bool active) {
    lastOverviewActive_ = active;
}

void RenderState::markOpened(int monitorId, steady_tp now) {
    openedAt_[monitorId] = now;
}

bool RenderState::openingAnimationActive(int monitorId, steady_tp now, bool overviewActive) const {
    if (!overviewActive)
        return false;

    const auto it = openedAt_.find(monitorId);
    return it != openedAt_.end() && now - it->second < kOpenDuration;
}

double RenderState::overlayProgress(int monitorId, steady_tp now, bool overviewActive) const {
    if (!overviewActive)
        return 0.0;

    const auto it = openedAt_.find(monitorId);
    if (it == openedAt_.end())
        return 1.0;

    const auto elapsed = std::chrono::duration<double>(now - it->second).count();
    return easeOutCubic(elapsed / std::chrono::duration<double>(kOpenDuration).count());
}

void RenderState::setScene(int monitorId, SceneMonitor scene) {
    liveScenes_[monitorId] = std::move(scene);
}

void RenderState::eraseScene(int monitorId) {
    liveScenes_.erase(monitorId);
}

void RenderState::clearScenes() {
    liveScenes_.clear();
}

const SceneMonitor* RenderState::sceneForMonitor(int monitorId) const {
    const auto it = liveScenes_.find(monitorId);
    return it == liveScenes_.end() ? nullptr : &it->second;
}

const std::unordered_map<int, SceneMonitor>& RenderState::scenes() const {
    return liveScenes_;
}

void RenderState::clearBackdropSnapshots() {
    backdropSnapshots_.clear();
}

void RenderState::clearBackdropSnapshotsForMonitor(int monitorId) {
    backdropSnapshots_.erase(monitorId);
}

void RenderState::appendBackdropSnapshot(int monitorId, SP<Render::IFramebuffer> snapshot) {
    backdropSnapshots_[monitorId].push_back(std::move(snapshot));
}

const std::vector<SP<Render::IFramebuffer>>* RenderState::backdropSnapshotsForMonitor(int monitorId) const {
    const auto it = backdropSnapshots_.find(monitorId);
    return it == backdropSnapshots_.end() ? nullptr : &it->second;
}

void RenderState::updateSelectionPulse(const SceneMonitor& scene, steady_tp now) {
    if (!scene.selectionBox) {
        selectionPulses_.erase(scene.monitorId);
        return;
    }

    const auto it = selectionPulses_.find(scene.monitorId);
    if (it == selectionPulses_.end() || it->second.kartaId != scene.kartaId) {
        selectionPulses_[scene.monitorId] = SelectionPulse{
            .kartaId = scene.kartaId,
            .transition = {
                .from = *scene.selectionBox,
                .to = *scene.selectionBox,
                .startedAt = now,
            },
        };
        return;
    }

    if (!boxesMatch(it->second.transition.to, *scene.selectionBox)) {
        const auto currentBox = evaluateBoxTransition(it->second.transition, now, kSelectionDuration);
        it->second.transition = {
            .from = currentBox,
            .to = *scene.selectionBox,
            .startedAt = now,
        };
    }
}

bool RenderState::selectionAnimationActive(int monitorId, steady_tp now) const {
    const auto it = selectionPulses_.find(monitorId);
    return it != selectionPulses_.end() && boxTransitionActive(it->second.transition, now, kSelectionDuration);
}

KartaCore::Box RenderState::animatedSelectionBox(const KartaCore::Box& selectionBox, int monitorId, steady_tp now) const {
    const auto it = selectionPulses_.find(monitorId);
    if (it == selectionPulses_.end())
        return selectionBox;

    const BoxTransition liveTransition{
        .from = it->second.transition.from,
        .to = selectionBox,
        .startedAt = it->second.transition.startedAt,
    };
    const auto sliding = evaluateBoxTransition(liveTransition, now, kSelectionDuration);
    const auto elapsed = std::chrono::duration<double>(now - liveTransition.startedAt).count();
    const auto eased = easeOutCubic(elapsed / std::chrono::duration<double>(kSelectionDuration).count());
    const auto pulse = 1.0 + 0.03 * (1.0 - eased);
    return centerScaleBox(sliding, pulse);
}

void RenderState::rebuildPreviewAnimations(const Model& model) {
    previewAnimations_.clear();

    if (!Animation::mgr())
        return;

    const auto config = preview_animation_config();
    if (!config)
        return;

    const auto viewportKartaId = model.viewportKartaId();
    for (const auto& region : model.monitors()) {
        auto monitor = region.monitor;
        if (!monitor)
            continue;

        for (const auto& workspace : region.workspaces) {
            if (!isViewportKarta(workspace.kartaId, viewportKartaId))
                continue;

            for (const auto& target : workspace.targets) {
                if (target.type != TargetType::Window || !target.window)
                    continue;

                const auto startBox = localizeGlobalBox(target.sourceBox, monitor->m_position.x, monitor->m_position.y);
                const auto goalBox = localizeGlobalBox(target.box, monitor->m_position.x, monitor->m_position.y);
                if (!valid_preview_box(startBox) || !valid_preview_box(goalBox))
                    continue;

                PreviewAnimation animation;
                animation.monitorId = monitor->m_id;
                animation.window = target.window;

                const auto startPos = box_position(startBox);
                const auto goalPos = box_position(goalBox);
                const auto startSize = box_size(startBox);
                const auto goalSize = box_size(goalBox);

                Animation::mgr()->createAnimation(startPos, animation.position, config, AVARDAMAGE_NONE);
                Animation::mgr()->createAnimation(startSize, animation.size, config, AVARDAMAGE_NONE);
                // Attach at most one damage callback per window so position +
                // size ticks do not double-damage the monitor every frame.
                if (startPos != goalPos)
                    attach_preview_damage_callback(animation.position, monitor->m_id);
                else if (startSize != goalSize)
                    attach_preview_damage_callback(animation.size, monitor->m_id);

                *animation.position = goalPos;
                *animation.size = goalSize;
                previewAnimations_[previewKey(target.kartaId, monitor->m_id, window_key(target.window))] = std::move(animation);
            }
        }
    }
}

void RenderState::erasePreviewAnimationsForMonitor(int monitorId) {
    std::erase_if(previewAnimations_, [monitorId](const auto& entry) {
        return entry.second.monitorId == monitorId;
    });
}

bool RenderState::previewAnimationActive(int monitorId) const {
    for (const auto& [_, animation] : previewAnimations_) {
        if (animation.monitorId != monitorId)
            continue;

        if ((animation.position && animation.position->isBeingAnimated()) || (animation.size && animation.size->isBeingAnimated()))
            return true;
    }

    return false;
}

KartaCore::Box RenderState::animatedPreviewBox(int kartaId, int monitorId, PHLWINDOW window, const KartaCore::Box& fallbackBox) const {
    const auto it = previewAnimations_.find(previewKey(kartaId, monitorId, window_key(window)));
    if (it == previewAnimations_.end() || it->second.monitorId != monitorId)
        return fallbackBox;

    auto box = fallbackBox;
    if (it->second.position) {
        const auto value = it->second.position->value();
        box.x = value.x;
        box.y = value.y;
    }

    if (it->second.size) {
        const auto value = it->second.size->value();
        box.w = std::max(1.0, value.x);
        box.h = std::max(1.0, value.y);
    }

    return valid_preview_box(box) ? box : fallbackBox;
}

SP<Render::ITexture> RenderState::findTextTexture(const std::string& key) {
    const auto* texture = textCache_.find(key);
    return texture ? *texture : nullptr;
}

void RenderState::storeTextTexture(std::string key, SP<Render::ITexture> texture) {
    if (!texture)
        return;
    textCache_.put(std::move(key), std::move(texture));
}

void RenderState::clearTextCache() {
    textCache_.clear();
}

KartaCore::ServiceSlot<RenderState>& renderStateSlot() {
    static KartaCore::ServiceSlot<RenderState> slot;
    return slot;
}

RenderState& renderState() {
    return renderStateSlot().get();
}

} // namespace Overview
