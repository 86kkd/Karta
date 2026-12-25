/**
 * @file overview/navigation/selection.cpp
 * @brief Pure session-selection helpers used by overview session control flow.
 */
#include "overview/navigation/selection.h"

namespace Overview {

void InputHandlingState::markHandled() {
    if (lastPressedKeycode_) {
        handledPressedKeycodes_.insert(*lastPressedKeycode_);
        lastPressedKeycode_.reset();
        return;
    }

    handled_ = true;
    pendingAnonymousRelease_ = true;
}

void InputHandlingState::markHandled(uint32_t keycode) {
    handledPressedKeycodes_.insert(keycode);
    if (lastPressedKeycode_ && *lastPressedKeycode_ == keycode)
        lastPressedKeycode_.reset();
}

bool InputHandlingState::consume(bool released, std::optional<uint32_t> keycode) {
    if (!released) {
        if (handled_) {
            handled_ = false;
            if (keycode) {
                handledPressedKeycodes_.insert(*keycode);
                pendingAnonymousRelease_ = false;
            }
            lastPressedKeycode_.reset();
            return true;
        }

        if (keycode) {
            lastPressedKeycode_ = keycode;
            if (handledPressedKeycodes_.contains(*keycode))
                return true;
        }
        return false;
    }

    if (keycode) {
        if (lastPressedKeycode_ && *lastPressedKeycode_ == *keycode)
            lastPressedKeycode_.reset();
        if (handledPressedKeycodes_.erase(*keycode) > 0) {
            handled_ = false;
            return true;
        }
    }

    const auto handled = handled_ || pendingAnonymousRelease_;
    handled_ = false;
    pendingAnonymousRelease_ = false;
    return handled;
}

void InputHandlingState::reset() {
    handled_ = false;
    pendingAnonymousRelease_ = false;
    lastPressedKeycode_.reset();
    handledPressedKeycodes_.clear();
}

InitialSelectionChoice chooseInitialSelectionChoice(bool hasTargets,
                                                    bool hasOriginWindowTarget,
                                                    bool hasOriginWorkspaceTarget,
                                                    bool hasFirstTarget,
                                                    bool hasInitialEmptyRegion) {
    // Selection priority mirrors user expectations:
    // 1. return to the exact origin window when possible
    // 2. else return to the origin workspace
    // 3. else pick the first concrete target
    // 4. else fall back to an initial empty region placeholder
    if (!hasTargets)
        return hasInitialEmptyRegion ? InitialSelectionChoice::InitialEmpty : InitialSelectionChoice::None;

    if (hasOriginWindowTarget)
        return InitialSelectionChoice::OriginWindow;

    if (hasOriginWorkspaceTarget)
        return InitialSelectionChoice::OriginWorkspace;

    if (hasFirstTarget)
        return InitialSelectionChoice::FirstTarget;

    return InitialSelectionChoice::None;
}

bool shouldCloseOverviewOnKeyRelease(bool overviewActive,
                                     bool released,
                                     bool updatesModifiers,
                                     bool handledByOverview,
                                     bool noModifiersRemaining) {
    if (!overviewActive || !released || handledByOverview)
        return false;

    if (!updatesModifiers)
        return true;

    return noModifiersRemaining;
}

} // namespace Overview
