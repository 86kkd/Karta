/**
 * @file lane.h
 * @brief Lane-level workspace controller for karta layout.
 *
 * `Lane` owns ordered stacks for a single workspace and handles lane-level
 * focus movement, command dispatch behavior, fullscreen/maximize transitions,
 * and geometry updates.
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "core/layout_snapshot.h"
#include "core/types.h"
#include "model/stack/stack.h"

/**
 * @brief Transfer object used when moving an active window between lanes.
 *
 * A moved window needs more than the model window itself: the destination lane also
 * needs the stack width semantics and any free-width value so it can rebuild a
 * destination stack without losing sizing intent.
 */
struct ActiveWindowPayload {
    std::unique_ptr<KartaModel::Window> window;
    KartaModel::StackWidth              width = KartaModel::StackWidth::visible(KartaModel::StackWidth::kDefaultVisibleStacks);
    // When width is Free, carry the stack's primary-axis span into the next lane.
    double                  primarySpan = 0.0;
    // Karta-fullsize state the window owned on its own before any join.
    bool                    fullsize = false;

    ActiveWindowPayload() = default;
    ActiveWindowPayload(const ActiveWindowPayload &) = delete;
    ActiveWindowPayload &operator=(const ActiveWindowPayload &) = delete;
    ActiveWindowPayload(ActiveWindowPayload &&other) noexcept = default;
    ActiveWindowPayload &operator=(ActiveWindowPayload &&other) noexcept = default;

    // Release ownership of the moved model window to the destination consumer.
    std::unique_ptr<KartaModel::Window> release_window() {
        return std::move(window);
    }

    explicit operator bool() const {
        return static_cast<bool>(window);
    }
};

struct ActiveWindowRestorePlan {
    // Original user-facing direction for the failed move/handoff.
    Direction direction = Direction::End;
    // When true, the payload came out of a multi-window stack and should go
    // back into that same stack instead of being rebuilt as a standalone stack.
    bool      restoreIntoCurrentStack = false;
    // Reinsert relative to the current active window so order is preserved.
    bool      insertBeforeCurrent = false;
};

class Lane {
    // A lane owns the ordered stacks visible on one karta strip.
    //
    // Companion reading note:
    // - `lane.h` describes the public responsibilities of a lane
    // - `lane/core.cpp` explains stack ownership, payload transfer, and cache upkeep
    // - `lane/geometry.cpp` explains how those stacks are physically laid out
public:
    Lane(const PHLWINDOW &window);
    Lane(const PHLMONITOR &monitor, Mode mode);
    ~Lane();

    // Structural and state queries.
    bool empty() const;
    bool is_single_window_lane() const;
    Mode get_mode() const;
    bool is_ephemeral() const;
    void set_ephemeral(bool value);
    bool has_window(const PHLWINDOW &window) const;
    template <typename Fn>
    void for_each_window(Fn&& fn) const {
        for (auto col = stacks.first(); col != nullptr; col = col->next())
            col->data()->for_each_window(fn);
    }
    template <typename Fn>
    void for_each_stack(Fn&& fn) const {
        for (auto col = stacks.first(); col != nullptr; col = col->next())
            fn(col->data().get());
    }
    // Export every window's full logical box before compositor safety clipping.
    std::vector<KartaModel::WindowGeometryEntry> capture_window_boxes() const;
    PHLWINDOW get_active_window() const;
    bool is_active(const PHLWINDOW &window) const;
    size_t stack_count() const;
    // Coordinates of the active stack/window for topology routing.
    size_t active_stack_index() const;
    size_t active_stack_window_count() const;
    size_t active_stack_window_index() const;

    // Window/stack membership changes.
    void add_active_window(const PHLWINDOW &window);
    ActiveWindowRestorePlan capture_active_window_restore_plan(Direction direction) const;
    // Remove the active window and transfer ownership of its model payload to the caller.
    ActiveWindowPayload extract_active_window_payload();
    // Consume a previously extracted payload and transfer ownership into this lane.
    void insert_window_payload(ActiveWindowPayload payload, Direction direction);
    // Restore a previously extracted payload back into this lane after a failed handoff.
    void restore_active_window_payload(ActiveWindowPayload payload, const ActiveWindowRestorePlan &plan);
    void set_karta_geometry(const KartaCore::Box &full_box,
                             const KartaCore::Box &max_box,
                             int gap_size);
    void set_restored_karta_geometry(const KartaCore::Box &full_box,
                                      const KartaCore::Box &max_box,
                                      int gap_size);

    // Remove a window and re-adapt stacks; returns true while this lane still
    // owns windows and false when it becomes empty.
    bool remove_window(const PHLWINDOW &window);
    bool swapWindows(const PHLWINDOW &a, const PHLWINDOW &b);
    void focus_window(const PHLWINDOW &window, bool revealViewport = true);
    // Focus the stack at `stackIndex`, and the window at `windowIndex` inside
    // it when given; otherwise that stack keeps its own active window.
    void focus_position(size_t stackIndex, std::optional<size_t> windowIndex);
    // Return true when the active stack extends off-screen along the lane axis
    // in `direction` so keyboard focus can reveal it before leaving it.
    bool active_stack_overflows_in_direction(Direction direction) const;

    // Command-facing stack and window operations.
    void apply_stack_width(KartaModel::StackWidth width);
    void resize_active_window(const Vector2D &delta);
    void set_mode(Mode m);
    void move_active_stack(Direction dir);
    bool swap_active_window_with_stack(size_t stackIndex);
    void move_active_window_to_adjacent_stack(Direction dir);
    void move_active_window_to_new_stack(Direction dir);
    Vector2D predict_window_size() const;
    void update_sizes(const PHLMONITOR &monitor);
    void set_fullscreen_active_window();
    void toggle_fullscreen_active_window();
    void recalculate_lane_geometry();
    void commit_restored_geometry();
    void append_restored_stack(std::unique_ptr<KartaModel::Stack> stack);
    void set_active_stack_by_index(size_t index);
    KartaLayoutSnapshot::LaneSnapshot capture_snapshot() const;

private:
    using StackNode = KartaCore::ListNode<std::unique_ptr<KartaModel::Stack>>;

    KartaModel::Stack *getStackForWindow(const PHLWINDOW &window) const;
    StackNode *getStackNode(KartaModel::Stack *stack) const;

    // Calculate lateral gaps for a stack based on neighbor presence.
    Vector2D calculate_gap_x(const StackNode *stack) const;

    void adjust_stacks(StackNode *stack);
    // Return the stack span that should be preserved when moving a free-sized stack.
    double stack_primary_span_for_transfer(const KartaModel::Stack *stack) const;
    // Rebuild a single-window stack from a transferred payload using this lane's mode/bounds.
    std::unique_ptr<KartaModel::Stack> create_stack_from_payload(ActiveWindowPayload payload);
    // Position a freshly inserted stack immediately before/after a reference stack on the lane axis.
    void position_stack_relative_to_reference(KartaModel::Stack *stack,
                                             const KartaModel::Stack *reference,
                                             Direction direction);
    // Admit a transferred window payload into an existing stack and relayout.
    void admit_payload_into_stack(StackNode *target, ActiveWindowPayload payload);
    // Shared standalone-stack insertion path handling solo-span exit, fullsize
    // restoration, free-width overflow scaling, reference positioning, and relayout.
    void insert_standalone_stack(std::unique_ptr<KartaModel::Stack> stack,
                                 Direction direction,
                                 bool restoreFullsize,
                                 bool scaleFreeOverflow = true);

    // Raw monitor bounds for this lane's current karta placement.
    KartaCore::Box full;
    // Workarea bounds after reserved areas and gaps are applied.
    KartaCore::Box max;
    // Whether this lane is a temporary navigation-only lane.
    bool ephemeral = false;
    // Inner gap used between stacked windows.
    int gap = 0;
    // Current navigation/insertion mode for the lane.
    Mode mode = Mode::Row;
    // Active stack node inside this lane.
    StackNode *active = nullptr;
    // Ordered stacks owned by this lane.
    KartaCore::List<std::unique_ptr<KartaModel::Stack>> stacks;
};
