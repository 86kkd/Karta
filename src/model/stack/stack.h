/**
 * @file stack.h
 * @brief Core model layer for karta layout state.
 *
 * This module owns the lightweight in-memory objects that represent
 * tiled layout data independent of monitor/lane orchestration.
 * `Window` stores per-window geometry state (logical height, cached
 * positions, and height mode), while `Stack` manages an ordered stack
 * of windows and all stack-level layout math for movement, resizing,
 * and fullscreen/maximized behavior.
 *
 * The lane/controller layer composes these primitives to implement
 * workspace-level navigation and monitor integration.
 */
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <hyprutils/math/Vector2D.hpp>

#include "core/layout_snapshot.h"
#include "core/linked_list.h"
#include "core/types.h"
#include "core/core.h"
#include "model/stack/label.h"
#include "model/stack/width.h"

namespace KartaModel {

struct WindowGeometryEntry {
    PHLWINDOW         window = nullptr;
    KartaCore::Box box;
    DeckLabelEdge labelEdge = DeckLabelEdge::None;
    double labelSpan = 0.0;
    bool beforeActive = false;
};

enum class WindowHeight {
    // Common per-window ratios for stack heights.
    OneThird,
    OneHalf,
    TwoThirds,
    One,
    // Keep Number as the last standard cycling state.
    Number,
    // Window keeps a user-defined height and is not affected by preset cycling.
    Free,
    // Compatibility value used by optional IPC hooks / fallbacks.
    Auto
};

/**
 * @brief Lightweight model wrapper around a compositor window.
 *
 * `Window` stores the logical geometry on the stack-local axis used by the
 * scrolling model.
 * It intentionally does not own lane/karta placement concerns; its job is to
 * remember the per-window height policy and the logical Y/H values that stack
 * relayout operates on.
 */
class Window {
public:
    // Construct model wrapper for a backend window and its initial logical geometry.
    Window(const PHLWINDOW &window, double box_h, Mode mode);
    ~Window();
    void set_deck_label(DeckLabelEdge edge, double span = 0.0);
    // Access original compositor window handle.
    const PHLWINDOWREF &ptr() const;
    // Return logical geometry height used by karta model.
    double get_geom_h() const;
    // Return logical geometry origin used by karta model.
    double get_geom_y() const;
    // Store logical geometry height used by layout calculations.
    void set_geom_h(double geom_h);
    // Store logical geometry origin used by layout calculations.
    void set_geom_y(double geom_y);
    // Karta-fullsize state of the stack this window lived in before it
    // joined its current stack; unset for windows that never joined one.
    std::optional<bool> get_fullsize_before_join() const;
    void set_fullsize_before_join(std::optional<bool> fullsize);
    // Current height mode used for cycle logic.
    WindowHeight get_height() const;
    // Change height mode and sync the logical height for this mode.
    void update_height(WindowHeight h, double max);
    // Switch to free (custom) height mode.
    void set_height_free();
    void swap_slot_geometry(Window &other);
    // Restore all persisted logical window state in one step.
    void restore_state(WindowHeight h, double geom_y, double geom_h, double mem_y, double mem_h);
    // Export this window's persisted logical state.
    KartaLayoutSnapshot::WindowSnapshot capture_snapshot() const;

private:
    SP<StackLabelDecoration> labelDecoration;

    // Minimal restore point used by fullscreen/overview style transforms.
    struct Memory {
        double box_y = 0.0;
        double box_h = 0.0;
    };

    // Weak reference to the backend Hyprland window.
    PHLWINDOWREF window;
    // Current logical height preset for resize/cycle commands.
    WindowHeight height = WindowHeight::One;
    // Logical origin inside the owning stack's local axis.
    double box_y = 0.0;
    // Logical height inside the owning stack.
    double box_h = 0.0;
    // Last saved logical geometry.
    Memory mem;
    std::optional<bool> fullsizeBeforeJoin;
};

// Width every sized stack follows: the `set_window_size` count once chosen,
// otherwise `column_default_width`.
StackWidth global_stack_width();

/**
 * @brief Ordered vertical group of windows sharing one horizontal slot.
 *
 * `Stack` is the lowest layout unit that still performs real geometry work.
 * It owns the ordered windows inside one slot, tracks the active model window,
 * applies width/height policies, and recalculates the stacked window geometry
 * that the lane layer later positions on the karta.
 *
 * Recommended implementation reading order:
 * - `core.cpp` for presets, local-axis helpers, and construction rules
 * - `geometry.cpp` for relayout and viewport-adjustment behavior
 * - `membership.cpp` for focus, membership transfer, and ordering changes
 */
class Stack {
public:
    // Build a new stack from a compositor window with configuration defaults.
    Stack(const PHLWINDOW &cwindow, double maxw, double maxh, Mode mode);
    // Build an empty stack that will be populated from a persisted snapshot.
    Stack(double maxw, double maxh, Mode mode);
    // Build a new stack from an existing model window when splitting.
    Stack(std::unique_ptr<Window> window, StackWidth width, double maxw, double maxh, Mode mode);
    // Destroy all windows in this stack.
    ~Stack();

    // Initialization state is used for first-time placement logic.
    bool get_init() const;
    void set_init();
    // Number of windows in this stack.
    size_t size() const;

    // Window membership / reorder helpers.
    bool has_window(const PHLWINDOW &window) const;
    bool swap_windows(const PHLWINDOW &a, const PHLWINDOW &b);
    bool swap_active_window_with(Stack &other);
    template <typename Fn>
    void for_each_window(Fn&& fn) const {
        for (auto win = windows.first(); win != nullptr; win = win->next()) {
            if (auto window = win->data()->ptr().lock())
                fn(window);
        }
    }
    template <typename Fn>
    void for_each_window_model(Fn&& fn) const {
        for (auto win = windows.first(); win != nullptr; win = win->next())
            fn(win->data().get());
    }
    // Export each window's full logical compositor box before safety clipping.
    std::vector<WindowGeometryEntry> capture_window_boxes(const Vector2D &gap_x, double gap) const;
    // Remove a window and keep active pointer coherent.
    void remove_window(const PHLWINDOW &window);
    // Move active pointer to the matching model window.
    void focus_window(const PHLWINDOW &window);

    // Geometry accessors used by layout composition.
    double get_geom_x() const;
    double get_geom_y() const;
    double get_geom_w() const;
    double get_geom_h() const;
    // Mutate current stack width only; callers must recalc afterwards.
    void set_geom_w(double w);
    void set_geom_h(double h);

    // Toggle fullscreen state request and report the target fullscreen flag.
    bool toggle_fullscreen(const KartaCore::Box &workarea);
    // Set fullscreen target bbox for internal bookkeeping.
    void set_fullscreen(const KartaCore::Box &fullbbox);
    // Return true when stack-managed fullscreen is active.
    bool expanded() const;
    // Fullsize uses a focused-window deck even with only two members.
    bool uses_deck() const;

    bool fullscreen() const;
    bool maximized() const;
    void set_mode(Mode mode, const KartaCore::Box &bounds);
    void adapt_to_bounds(const KartaCore::Box &previousBounds, const KartaCore::Box &nextBounds);
    void enter_solo_span(const KartaCore::Box &workarea);
    void leave_solo_span(double maxw, double maxh);
    double transfer_primary_span() const;
    void shift_local_geometry(double delta);
    // Set absolute x/y placement of the stack.
    void set_geom_pos(double x, double y);

    // Recompute active-window geometry and propagate updates to siblings.
    void recalculate_stack_geometry(const Vector2D &gap_x, double gap,
                                    const KartaCore::Box &visibleBox,
                                    const KartaCore::Box &fullBox);
    // Return currently active compositor window.
    PHLWINDOW get_active_window();
    // Return whether the active model window is already at a stack edge.
    bool active_at_edge(Direction direction) const;
    // Move active model window inside the same stack list.
    void move_active(Direction direction);
    // Zero-based position of the active window in stack order.
    size_t active_index() const;
    // Activate the window at a zero-based position; out-of-range is ignored.
    void focus_index(size_t index);

    // Insert a model window whose ownership has been transferred to this stack.
    // Internal membership helper used by move_window / lane transfers.
    void admit_window(std::unique_ptr<Window> window);
    // Restore a previously extracted active window next to the current active one.
    void restore_window(std::unique_ptr<Window> window, bool insertBeforeActive);
    // Remove the active model window and transfer ownership to the caller as a unique owner.
    std::unique_ptr<Window> expel_active();

    // Width and height mode inspection + mutation.
    StackWidth get_width() const;
    const KartaCore::Box &get_saved_geom() const;
    void set_width_free();

    // Apply a width intent against the current monitor bounds.
    void update_width(StackWidth cwidth, double maxw, double maxh);
    // Adopt a new width intent. Fullsize and maximized stacks keep their
    // temporary span and only change the span they restore to.
    void apply_width(StackWidth cwidth, double maxw, double maxh);
    // Scale every window proportionally so together they fill the stack span.
    void fit_windows_to_span();
    // Resize width and optional active height if height delta is valid.
    void resize_active_window(const KartaCore::Box &bounds, const Vector2D &gap_x, double gap, const Vector2D &delta);
    // Append a window model without applying insert heuristics. Used only when rebuilding snapshots.
    void append_restored_window(std::unique_ptr<Window> window);
    // Restore stack-wide persisted geometry and behavior flags.
    void restore_state(StackWidth restoredWidth,
                       const KartaCore::Box &restoredGeom, const KartaCore::Box &restoredMemGeom,
                       bool restoredFullscreened, bool restoredMaximized);
    // Export this stack's persisted state and ordered windows.
    KartaLayoutSnapshot::StackSnapshot capture_snapshot() const;

private:
    using WindowNode = ListNode<std::unique_ptr<Window>>;

    struct DeckWindowEntry {
        Window *model = nullptr;
        WindowGeometryEntry geometry;
    };

    // Build deck card geometry entries paired with their owning window model.
    std::vector<DeckWindowEntry> build_deck_entries(const Vector2D &gap_x) const;
    // Record focus history only when selection actually changes.
    void activate_window(WindowNode *node);
    // Find the list node that owns a given compositor window.
    WindowNode *findWindowNode(const PHLWINDOW &window) const;
    // Shift a window range so the active window stays visible inside the stack viewport.
    void adjust_windows(WindowNode *win, const Vector2D &gap_x, double gap,
                        const KartaCore::Box &visibleBox, const KartaCore::Box &fullBox);

    // Restore point for stack-level geometry transforms.
    struct Memory {
        KartaCore::Box geom;
    };

    // Current horizontal width mode of the stack.
    StackWidth width = StackWidth::visible(StackWidth::kDefaultVisibleStacks);
    // Orientation profile used for stack-vs-window axis decisions.
    Mode mode = Mode::Row;
    // Whether this stack already has stable initial geometry.
    bool initialized = false;
    // Current stack geometry in karta coordinates.
    KartaCore::Box geom;
    // Karta-managed fullscreen state.
    bool fullscreened = false;
    // Stack-level maximized state (forced off for snapshot compatibility).
    bool maxdim = false;
    // Saved stack geometry for temporary transforms.
    Memory mem;
    // Saved free primary span while temporarily expanded as a solo lane window.
    std::optional<double> soloSavedPrimarySpan;
    // Full monitor box used by fullscreen behavior.
    KartaCore::Box full;
    // Currently active model window node.
    WindowNode *active = nullptr;
    // Last selected model, cleared before removal; transient presentation state.
    Window *previousActive = nullptr;
    // Ordered windows inside this stack.
    List<std::unique_ptr<Window>> windows;
};

} // namespace KartaModel
