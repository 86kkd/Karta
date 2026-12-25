#include <optional>

#include "layout/karta/topology_route.h"

#include "test_suite.h"
#include "test_support.h"

namespace {

using KartaLayoutInternal::LocalMove;
using KartaLayoutInternal::Neighbor;
using KartaLayoutInternal::NeighborIntent;
using KartaLayoutInternal::NeighborKind;
using KartaLayoutInternal::NeighborQuery;
using KartaLayoutInternal::TopologyIndex;

// Row mode: stacks run left/right, windows and lanes run up/down.
TopologyIndex row_index(size_t laneIndex, size_t laneCount, size_t stackIndex, size_t stackCount,
                        size_t windowIndex = 0, size_t windowCount = 1) {
    return {
        .mode = Mode::Row,
        .laneCount = laneCount,
        .laneIndex = laneIndex,
        .stackCount = stackCount,
        .stackIndex = stackIndex,
        .windowCount = windowCount,
        .windowIndex = windowIndex,
    };
}

TopologyIndex empty_lane(size_t laneIndex, size_t laneCount) {
    return {.mode = Mode::Row, .laneCount = laneCount, .laneIndex = laneIndex};
}

Neighbor focus(const TopologyIndex &index, Direction direction, bool monitor = false, bool wrap = false) {
    return KartaLayoutInternal::neighbor(index, {
        .intent = NeighborIntent::Focus,
        .direction = direction,
        .monitorInDirection = monitor,
        .focusWrap = wrap,
    });
}

Neighbor move(const TopologyIndex &index, Direction direction, bool monitor = false) {
    return KartaLayoutInternal::neighbor(index, {
        .intent = NeighborIntent::MoveWindow,
        .direction = direction,
        .monitorInDirection = monitor,
    });
}

bool is_local(const Neighbor &n, LocalMove move, size_t stackIndex, std::optional<size_t> windowIndex = std::nullopt) {
    return n.kind == NeighborKind::LocalTarget && n.localMove == move && n.stackIndex == stackIndex &&
           n.windowIndex == windowIndex;
}

void test_focus_inside_lane() {
    const auto middle = row_index(0, 1, 1, 3, 1, 3);
    expect_true(is_local(focus(middle, Direction::Left), LocalMove::Focus, 0),
                "focus left selects the previous stack and keeps its active window");
    expect_true(is_local(focus(middle, Direction::Right), LocalMove::Focus, 2),
                "focus right selects the next stack");
    expect_true(is_local(focus(middle, Direction::Up), LocalMove::Focus, 1, 0),
                "row focus up walks to the previous window in the stack");
    expect_true(is_local(focus(middle, Direction::Down), LocalMove::Focus, 1, 2),
                "row focus down walks to the next window in the stack");
    expect_true(is_local(focus(middle, Direction::Begin), LocalMove::Focus, 0),
                "focus begin selects the first stack");
    expect_true(is_local(focus(middle, Direction::End), LocalMove::Focus, 2),
                "focus end selects the last stack");

    const TopologyIndex column{
        .mode = Mode::Column, .laneCount = 1, .stackCount = 2, .windowCount = 2,
    };
    expect_true(is_local(focus(column, Direction::Down), LocalMove::Focus, 1),
                "column focus down selects the next stack");
    expect_true(is_local(focus(column, Direction::Right), LocalMove::Focus, 0, 1),
                "column focus right walks to the next window in the stack");
}

void test_focus_at_lane_edges() {
    const auto first = row_index(0, 1, 0, 3);
    expect_eq(focus(first, Direction::Left).kind, NeighborKind::NoOp,
              "focus stops at the first stack without monitor or wrap");
    expect_eq(focus(first, Direction::Left, true).kind, NeighborKind::CrossMonitor,
              "focus leaves the monitor at the first stack");
    expect_true(is_local(focus(first, Direction::Left, false, true), LocalMove::Focus, 2),
                "focus wraps to the last stack when enabled");
    expect_eq(focus(first, Direction::Left, true, true).kind, NeighborKind::CrossMonitor,
              "a monitor in that direction wins over wrapping");
    expect_eq(focus(first, Direction::Begin).kind, NeighborKind::NoOp,
              "focus begin at the first stack is a no-op");
    expect_eq(focus(row_index(0, 1, 0, 1), Direction::Right, false, true).kind, NeighborKind::NoOp,
              "a single stack has nothing to wrap to");
}

void test_focus_between_lanes() {
    const auto topOfStack = row_index(1, 3, 0, 1, 0, 2);
    expect_true(focus(topOfStack, Direction::Up).kind == NeighborKind::AdjacentLane &&
                    focus(topOfStack, Direction::Up).laneIndex == 0,
                "focus up from the top window enters the previous lane");
    expect_true(is_local(focus(topOfStack, Direction::Up, false, true), LocalMove::Focus, 0, 1),
                "focus wrap inside the stack still wins without a monitor");
    expect_eq(focus(topOfStack, Direction::Up, true, true).kind, NeighborKind::AdjacentLane,
              "an adjacent lane wins over a monitor on the lane axis");

    const auto lastLane = row_index(2, 3, 0, 1);
    expect_eq(focus(lastLane, Direction::Down, true).kind, NeighborKind::CrossMonitor,
              "focus leaves the monitor past the last lane");
    const auto created = focus(lastLane, Direction::Down);
    expect_true(created.kind == NeighborKind::CreateEphemeral && created.laneIndex == 2,
                "focus past the last lane opens a blank lane after it");
    const auto createdBefore = focus(row_index(0, 3, 0, 1), Direction::Up);
    expect_true(createdBefore.kind == NeighborKind::CreateEphemeral && createdBefore.laneIndex == 0,
                "focus before the first lane opens a blank lane before it");
}

void test_focus_from_empty_lane() {
    expect_eq(focus(empty_lane(1, 2), Direction::Up).kind, NeighborKind::AdjacentLane,
              "an empty lane can move focus to an adjacent lane");
    expect_eq(focus(empty_lane(1, 2), Direction::Down).kind, NeighborKind::NoOp,
              "an empty lane never opens a second blank lane");
    expect_eq(focus(empty_lane(1, 2), Direction::Down, true).kind, NeighborKind::CrossMonitor,
              "an empty lane can still leave the monitor on the lane axis");
    expect_eq(focus(empty_lane(0, 1), Direction::Left, true).kind, NeighborKind::CrossMonitor,
              "an empty lane leaves the monitor on the stack axis");
    expect_eq(focus(empty_lane(0, 1), Direction::Left).kind, NeighborKind::NoOp,
              "an empty lane without a monitor stays put on the stack axis");
}

void test_move_window_routes() {
    const auto single = row_index(1, 3, 1, 3);
    expect_true(is_local(move(single, Direction::Left), LocalMove::JoinStack, 0),
                "a single-window stack joins the previous stack");
    expect_true(is_local(move(single, Direction::Right), LocalMove::JoinStack, 2),
                "a single-window stack joins the next stack");
    expect_true(is_local(move(single, Direction::Begin), LocalMove::ReorderStack, 0),
                "move begin reorders the stack to the lane start");

    const auto multi = row_index(0, 1, 0, 1, 0, 2);
    expect_true(is_local(move(multi, Direction::Left, true), LocalMove::SplitStack, 0),
                "a multi-window stack splits locally even at the edge with a monitor");
    expect_true(is_local(move(multi, Direction::Right), LocalMove::SplitStack, 1),
                "splitting forward places the new stack after the source");

    const auto edge = row_index(0, 1, 0, 1);
    expect_eq(move(edge, Direction::Left, true).kind, NeighborKind::CrossMonitor,
              "a single-window edge stack moves to the next monitor");
    expect_eq(move(edge, Direction::Left).kind, NeighborKind::NoOp,
              "move_window never wraps at the lane edge");

    expect_eq(move(row_index(1, 3, 0, 1, 0, 2), Direction::Up).kind, NeighborKind::AdjacentLane,
              "move_window leaves the stack when no window precedes it");
    expect_eq(move(row_index(2, 3, 0, 1), Direction::Down, true).kind, NeighborKind::CrossMonitor,
              "move_window prefers a monitor over a new lane");
    expect_eq(move(row_index(2, 3, 0, 1), Direction::Down).kind, NeighborKind::CreateEphemeral,
              "move_window past the last lane carries the window into a new lane");
}

void test_move_window_within_stack() {
    for (const auto mode : {Mode::Row, Mode::Column}) {
        const auto backward = mode == Mode::Row ? Direction::Up : Direction::Left;
        const auto forward = mode == Mode::Row ? Direction::Down : Direction::Right;
        auto index = row_index(1, 3, 1, 3, 1, 3);
        index.mode = mode;
        for (const bool monitor : {false, true}) {
            expect_true(is_local(move(index, backward, monitor), LocalMove::ReorderWindow, 1, 0),
                        "move swaps with the previous window before leaving the stack");
            expect_true(is_local(move(index, forward, monitor), LocalMove::ReorderWindow, 1, 2),
                        "move swaps with the next window before leaving the stack");
        }

        index.windowIndex = 0;
        const auto previous = move(index, backward, true);
        expect_true(previous.kind == NeighborKind::AdjacentLane && previous.laneIndex == 0,
                    "moving the first window backward leaves for the previous lane");
        index.windowIndex = 2;
        const auto next = move(index, forward, true);
        expect_true(next.kind == NeighborKind::AdjacentLane && next.laneIndex == 2,
                    "moving the last window forward leaves for the next lane");

        for (const bool before : {false, true}) {
            index.laneIndex = before ? 0 : 2;
            index.windowIndex = before ? 0 : 2;
            const auto direction = before ? backward : forward;
            expect_eq(move(index, direction, true).kind, NeighborKind::CrossMonitor,
                      "moving past both stack and karta edges prefers a monitor");
            const auto created = KartaLayoutInternal::neighbor(index, {
                .intent = NeighborIntent::MoveWindow,
                .direction = direction,
                .focusWrap = true,
            });
            expect_true(created.kind == NeighborKind::CreateEphemeral && created.laneIndex == index.laneIndex,
                        "moving past the karta edge creates a lane even when focus wrapping is enabled");
        }
    }
}

void test_focus_and_move_share_lane_exits() {
    // Both commands use the same lane-axis exit order once the window walk is
    // done: adjacent lane, then monitor, then a new lane.
    for (const bool monitor : {false, true}) {
        for (const size_t laneIndex : {size_t{0}, size_t{1}, size_t{2}}) {
            const auto index = row_index(laneIndex, 3, 0, 1);
            const auto focused = focus(index, Direction::Down, monitor);
            const auto moved = move(index, Direction::Down, monitor);
            expect_true(focused.kind == moved.kind && focused.laneIndex == moved.laneIndex,
                        "focus and move_window resolve the same lane exit");
        }
    }
}

void test_invalid_index() {
    expect_eq(focus(TopologyIndex{}, Direction::Left, true).kind, NeighborKind::NoOp,
              "an index without lanes resolves to no-op");
}

void test_swap_window_routes() {
    using KartaLayoutInternal::swap_window_neighbor;
    for (const auto mode : {Mode::Row, Mode::Column}) {
        auto index = row_index(1, 3, 1, 3, 1, 3);
        index.mode = mode;
        const auto backward = mode == Mode::Row ? Direction::Left : Direction::Up;
        const auto forward = mode == Mode::Row ? Direction::Right : Direction::Down;
        expect_true(is_local(swap_window_neighbor(index, backward), LocalMove::Focus, 0),
                    "swap selects the previous stack's active window just like focus");
        expect_true(is_local(swap_window_neighbor(index, forward), LocalMove::Focus, 2),
                    "swap selects the next stack's active window just like focus");
        for (const auto direction : {Direction::Begin, Direction::End, Direction::Center,
                                    mode == Mode::Row ? Direction::Up : Direction::Left,
                                    mode == Mode::Row ? Direction::Down : Direction::Right})
            expect_eq(swap_window_neighbor(index, direction).kind, NeighborKind::NoOp,
                      "swap rejects non-adjacent and same-stack directions");
        index.stackIndex = 0;
        expect_eq(swap_window_neighbor(index, backward).kind, NeighborKind::NoOp,
                  "swap at the first stack never wraps or crosses monitors");
        index.stackIndex = 2;
        expect_eq(swap_window_neighbor(index, forward).kind, NeighborKind::NoOp,
                  "swap at the last stack never wraps or crosses monitors");
        index.stackCount = 1;
        index.stackIndex = 0;
        expect_eq(swap_window_neighbor(index, forward).kind, NeighborKind::NoOp,
                  "a single stack has no swap target");
        index.stackCount = 0;
        expect_eq(swap_window_neighbor(index, backward).kind, NeighborKind::NoOp,
                  "an empty lane has no swap target");
    }
}

void test_mode_symmetry_across_lanes() {
    // Switching mode uniformly across every lane in a multi-lane karta must
    // keep lane paging and stack movement symmetric between Row and Column.
    for (const size_t laneIndex : {size_t{0}, size_t{1}, size_t{2}}) {
        const auto row = row_index(laneIndex, 3, 1, 3, 0, 1);
        auto col = row;
        col.mode = Mode::Column;

        expect_true(is_local(focus(row, Direction::Left), LocalMove::Focus, 0),
                    "row mode focuses stacks horizontally across every lane");
        expect_true(is_local(focus(col, Direction::Up), LocalMove::Focus, 0),
                    "column mode focuses stacks vertically across every lane");

        const auto rowPrevLane = focus(row, Direction::Up);
        const auto colPrevLane = focus(col, Direction::Left);
        expect_eq(rowPrevLane.kind, colPrevLane.kind,
                  "row up and column left produce symmetric backward lane transitions");
        expect_eq(rowPrevLane.laneIndex, colPrevLane.laneIndex,
                  "row up and column left target the same lane index");

        const auto rowNextMove = move(row, Direction::Down);
        const auto colNextMove = move(col, Direction::Right);
        expect_eq(rowNextMove.kind, colNextMove.kind,
                  "row down and column right produce symmetric forward move transitions");
        expect_eq(rowNextMove.laneIndex, colNextMove.laneIndex,
                  "row down and column right target the same lane index");
    }
}

} // namespace

void run_topology_route_tests() {
    test_focus_inside_lane();
    test_focus_at_lane_edges();
    test_focus_between_lanes();
    test_focus_from_empty_lane();
    test_move_window_routes();
    test_move_window_within_stack();
    test_focus_and_move_share_lane_exits();
    test_invalid_index();
    test_swap_window_routes();
    test_mode_symmetry_across_lanes();
}
