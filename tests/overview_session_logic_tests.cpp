#include "overview/navigation/selection.h"

#include "test_suite.h"
#include "test_support.h"

namespace {

void test_initial_selection_uses_empty_region_when_no_targets_exist() {
    const auto choice = Overview::chooseInitialSelectionChoice(false, false, false, false, true);
    expect_eq(choice, Overview::InitialSelectionChoice::InitialEmpty, "empty region is used when overview has no targets");
}

void test_initial_selection_prefers_origin_window() {
    const auto choice = Overview::chooseInitialSelectionChoice(true, true, true, true, true);
    expect_eq(choice, Overview::InitialSelectionChoice::OriginWindow, "origin window has highest selection priority");
}

void test_initial_selection_falls_back_to_origin_workspace() {
    const auto choice = Overview::chooseInitialSelectionChoice(true, false, true, true, true);
    expect_eq(choice, Overview::InitialSelectionChoice::OriginWorkspace, "origin workspace is used before first target");
}

void test_initial_selection_falls_back_to_first_target() {
    const auto choice = Overview::chooseInitialSelectionChoice(true, false, false, true, true);
    expect_eq(choice, Overview::InitialSelectionChoice::FirstTarget, "first target is used when origin is unavailable");
}

void test_initial_selection_reports_none_without_candidates() {
    const auto choice = Overview::chooseInitialSelectionChoice(false, false, false, false, false);
    expect_eq(choice, Overview::InitialSelectionChoice::None, "no candidates yields no initial selection");
}

void test_overview_close_waits_for_final_modifier_release() {
    expect_true(!Overview::shouldCloseOverviewOnKeyRelease(true, true, true, false, false),
                "modifier release keeps overview open while modifiers remain pressed");
}

void test_overview_close_requires_unhandled_release() {
    expect_true(Overview::shouldCloseOverviewOnKeyRelease(true, true, false, false, false),
                "unhandled key release closes overview");
    expect_true(!Overview::shouldCloseOverviewOnKeyRelease(true, true, false, true, false),
                "handled key release keeps overview active");
    expect_true(!Overview::shouldCloseOverviewOnKeyRelease(true, false, false, false, false),
                "key press does not close overview");
}

void test_overview_close_accepts_final_modifier_release() {
    expect_true(Overview::shouldCloseOverviewOnKeyRelease(true, true, true, false, true),
                "modifier release closes overview once no transient modifiers remain");
    expect_true(!Overview::shouldCloseOverviewOnKeyRelease(false, true, true, false, true),
                "inactive overview ignores modifier release");
}

void test_input_handling_state_survives_until_release() {
    Overview::InputHandlingState state;
    state.markHandled();

    expect_true(state.consume(false),
                "handled press is visible to the first key event");
    expect_true(state.consume(true),
                "handled press also suppresses the matching key release");
    expect_true(!state.consume(true),
                "release suppression is consumed exactly once");
}

void test_input_handling_state_tracks_keycodes_across_rollover_and_repeat() {
    Overview::InputHandlingState state;

    // Order B (Hyprland Cancellable key event fires before keybind dispatcher):
    // Super held (125), Tab pressed (15) -> toggleoverview, Right pressed (106) -> movefocus,
    // Tab released, Right released, Super released.
    expect_true(!state.consume(false, 125U), "unhandled modifier press is not marked handled");
    expect_true(!state.consume(false, 15U), "first key press arrives before dispatcher");
    state.markHandled(); // binds keycode 15
    expect_true(!state.consume(false, 106U), "second rolled-over key press arrives before dispatcher");
    state.markHandled(); // binds keycode 106

    // Key repeat on 106 while still held must not create an anonymous pending release.
    expect_true(state.consume(false, 106U), "key repeat of handled key stays handled");
    state.markHandled();

    expect_true(state.consume(true, 15U), "releasing first handled key is suppressed");
    expect_true(state.consume(true, 106U), "releasing second rolled-over handled key is still suppressed");
    expect_true(!state.consume(true, 125U), "releasing non-handled modifier key is NOT suppressed");

    // Unrelated release while a handled key is still down must not steal its suppression.
    expect_true(!state.consume(false, 30U), "new key press arrives");
    state.markHandled();
    expect_true(!state.consume(true, 99U), "unrelated key release is not suppressed");
    expect_true(state.consume(true, 30U), "matching handled key release remains suppressed");

    // Reset clears all tracked keycodes.
    state.markHandled(42U);
    state.reset();
    expect_true(!state.consume(true, 42U), "reset clears tracked handled keycodes");
}

void test_numlock_and_capslock_do_not_block_overview_modifier_release() {
    expect_true(Overview::noTransientOverviewModifiersRemaining(Input::HL_MODIFIER_NONE),
                "no modifiers means transient modifiers are released");
    expect_true(Overview::noTransientOverviewModifiersRemaining(Input::HL_MODIFIER_MOD2),
                "NumLock (MOD2) alone does not block release-to-accept");
    expect_true(Overview::noTransientOverviewModifiersRemaining(Input::HL_MODIFIER_CAPS),
                "CapsLock alone does not block release-to-accept");
    expect_true(Overview::noTransientOverviewModifiersRemaining(Input::HL_MODIFIER_MOD2 | Input::HL_MODIFIER_CAPS),
                "NumLock + CapsLock do not block release-to-accept");

    for (const auto mod : {Input::HL_MODIFIER_SHIFT,
                           Input::HL_MODIFIER_CTRL,
                           Input::HL_MODIFIER_ALT,
                           Input::HL_MODIFIER_MOD3,
                           Input::HL_MODIFIER_META,
                           Input::HL_MODIFIER_MOD5}) {
        expect_true(!Overview::noTransientOverviewModifiersRemaining(mod),
                    "held transient modifier keeps hold-to-preview open");
        expect_true(!Overview::noTransientOverviewModifiersRemaining(mod | Input::HL_MODIFIER_MOD2),
                    "held transient modifier with NumLock still keeps hold-to-preview open");
    }
}

} // namespace

void run_overview_session_logic_tests() {
    test_initial_selection_uses_empty_region_when_no_targets_exist();
    test_initial_selection_prefers_origin_window();
    test_initial_selection_falls_back_to_origin_workspace();
    test_initial_selection_falls_back_to_first_target();
    test_initial_selection_reports_none_without_candidates();
    test_overview_close_waits_for_final_modifier_release();
    test_overview_close_requires_unhandled_release();
    test_overview_close_accepts_final_modifier_release();
    test_input_handling_state_survives_until_release();
    test_input_handling_state_tracks_keycodes_across_rollover_and_repeat();
    test_numlock_and_capslock_do_not_block_overview_modifier_release();
}
