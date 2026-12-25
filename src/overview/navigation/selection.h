/**
 * @file overview/navigation/selection.h
 * @brief Pure session-selection helpers used by overview session control flow.
 */
#pragma once

#include <cstdint>
#include <optional>
#include <unordered_set>

#include <hyprland/src/input/Keys.hpp>

namespace Overview {

// Transient hold modifiers that keep hold-to-preview overview open while held.
// Lock modifiers (CapsLock = HL_MODIFIER_CAPS, NumLock = HL_MODIFIER_MOD2) are
// intentionally excluded so active locks never prevent release-to-accept.
inline constexpr Input::ModifierMask kOverviewTransientModifierMask =
    Input::HL_MODIFIER_SHIFT |
    Input::HL_MODIFIER_CTRL |
    Input::HL_MODIFIER_ALT |
    Input::HL_MODIFIER_MOD3 |
    Input::HL_MODIFIER_META |
    Input::HL_MODIFIER_MOD5;

inline bool noTransientOverviewModifiersRemaining(Input::ModifierMask modifiers) {
    return !static_cast<bool>(modifiers & kOverviewTransientModifierMask);
}

enum class InitialSelectionChoice {
    None,
    OriginWindow,
    OriginWorkspace,
    FirstTarget,
    InitialEmpty,
};

class InputHandlingState {
  public:
    void markHandled();
    void markHandled(uint32_t keycode);
    bool consume(bool released, std::optional<uint32_t> keycode = std::nullopt);
    void reset();

  private:
    bool                         handled_ = false;
    bool                         pendingAnonymousRelease_ = false;
    std::optional<uint32_t>      lastPressedKeycode_;
    std::unordered_set<uint32_t> handledPressedKeycodes_;
};

InitialSelectionChoice chooseInitialSelectionChoice(bool hasTargets,
                                                    bool hasOriginWindowTarget,
                                                    bool hasOriginWorkspaceTarget,
                                                    bool hasFirstTarget,
                                                    bool hasInitialEmptyRegion);

// `updatesModifiers` mirrors Hyprland's `IKeyboard::SKeyEvent::updateMods`:
// normal physical keyboard events set `updatesModifiers = true`, so XKB
// modifier state determines whether hold-to-preview should wait for remaining
// transient modifiers to release. Synthetic key events with
// `updatesModifiers = false` close immediately on an unhandled release.
bool shouldCloseOverviewOnKeyRelease(bool overviewActive,
                                     bool released,
                                     bool updatesModifiers,
                                     bool handledByOverview,
                                     bool noModifiersRemaining);

} // namespace Overview
