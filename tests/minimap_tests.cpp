#include "overview/minimap/logic.h"
#include "test_support.h"
#include <algorithm>
#include <climits>

void run_minimap_tests() {
    using namespace Overview::Minimap;
    const auto makeKarta = [](int id, int x, int y, bool temporary = false, bool synthetic = false, uint64_t lastActiveOrder = 0) {
        Karta k;
        k.id = id;
        k.x = x;
        k.y = y;
        k.temporary = temporary;
        k.synthetic = synthetic;
        k.lastActiveOrder = lastActiveOrder;
        return k;
    };
    const KartaCore::Box area{10, 20, 1000, 700};
    const auto map = layout({makeKarta(20, 2, 0), makeKarta(10, 0, 0), makeKarta(30, 2, -1, true)}, 10, 20, area, MapMode::OverviewCompact);
    auto find = [&](const Map& m, int id) {
        return *std::find_if(m.cells.begin(), m.cells.end(), [&](const auto& c) { return c.karta.id == id; });
    };
    const auto first = find(map, 10), second = find(map, 20), third = find(map, 30);
    expect_eq(first.number, 1, "map numbers follow karta creation order, not input order or native workspace");
    expect_true(first.current && !first.selected && second.selected && !second.current, "current and preview remain distinct");
    expect_true(second.box.x - first.box.x > first.box.w * 2.0, "sparse map preserves empty coordinate between kartas");
    expect_true(third.box.y < second.box.y && third.karta.temporary, "negative coordinates and temporary status survive projection");
    expect_true(map.panel.x >= area.x && map.panel.y >= area.y && map.panel.x + map.panel.w <= area.x + area.w && map.panel.y + map.panel.h <= area.y + area.h, "overview map fits offset workarea");
    expect_near(map.panel.x + map.panel.w * 0.5, area.x + area.w * 0.5, 1e-9, "overview compact map is horizontally centered");
    expect_near(map.panel.y + map.panel.h, area.y + area.h - 16.0, 1e-9, "overview compact map anchors near bottom edge");
    expect_true(first.previewBox.x > first.box.x && first.previewBox.y > first.box.y &&
                first.previewBox.x + first.previewBox.w < first.box.x + first.box.w &&
                first.previewBox.y + first.previewBox.h < first.box.y + first.box.h,
                "overview compact cell reserves an inner preview box for thumbnails");
    expect_eq(hit(map, second.box.x + 2, second.box.y + 2)->karta.id, 20, "map click uses the rendered cell");
    expect_true(!hit(map, -1, -1), "outside click has no destination");

    const auto desktop = layout({makeKarta(20, 2, 0), makeKarta(10, 0, 0), makeKarta(30, 2, -1, true)}, 10, 20, area, MapMode::DesktopCenter);
    const auto desktopFirst = find(desktop, 10);
    expect_near(desktop.panel.x + desktop.panel.w * 0.5, area.x + area.w * 0.5, 1e-9, "desktop HUD centers horizontally");
    expect_near(desktop.panel.y + desktop.panel.h * 0.5, area.y + area.h * 0.5, 1e-9, "desktop HUD centers vertically");
    expect_true(desktopFirst.box.w > first.box.w && desktopFirst.box.h > first.box.h,
                "desktop HUD renders larger thumbnail cards than overview compact minimap");
    expect_true(desktopFirst.previewBox.y + desktopFirst.previewBox.h < desktopFirst.box.y + desktopFirst.box.h - 10.0,
                "desktop HUD card reserves a dedicated label strip below the thumbnail");

    const auto desktopSecond = find(desktop, 20);
    const auto fromExisting = resolveSelectionStartBox(desktop, 10, std::pair<int, int>{0, 0}, desktopSecond);
    expect_near(fromExisting.x, desktopFirst.box.x, 1e-9, "map selection slide starts from previous karta card");
    expect_near(fromExisting.y, desktopFirst.box.y, 1e-9, "map selection slide preserves previous card y");

    const auto singleMap = layout({makeKarta(10, 0, 0)}, 10, 10, area, MapMode::DesktopCenter);
    const auto singleCell = find(singleMap, 10);
    const auto fromRecycledRight = resolveSelectionStartBox(singleMap, 99, std::pair<int, int>{1, 0}, singleCell);
    expect_true(fromRecycledRight.x > singleCell.box.x,
                "leaving a recycled right-side karta still slides selection from right to left");
    const auto fromOffscreenUp = resolveSelectionStartBox(singleMap, 99, std::pair<int, int>{0, -10}, singleCell);
    expect_true(fromOffscreenUp.y < singleCell.box.y,
                "jumping from an off-map upper karta slides selection in from above");

    expect_eq(shortAppName("org.mozilla.firefox"), std::string("firefox"), "shortAppName strips reverse-DNS prefix");
    expect_eq(shortAppName("0123456789abcdef"), std::string("0123456789abcd"), "shortAppName truncates ASCII to 14 bytes");
    const auto isValidUtf8 = [](const std::string& s) {
        size_t i = 0;
        while (i < s.size()) {
            const auto b = static_cast<unsigned char>(s[i]);
            size_t len = 1;
            if ((b & 0x80U) == 0x00U)
                len = 1;
            else if ((b & 0xE0U) == 0xC0U)
                len = 2;
            else if ((b & 0xF0U) == 0xE0U)
                len = 3;
            else if ((b & 0xF8U) == 0xF0U)
                len = 4;
            else
                return false;
            if (i + len > s.size())
                return false;
            for (size_t k = 1; k < len; ++k) {
                if ((static_cast<unsigned char>(s[i + k]) & 0xC0U) != 0x80U)
                    return false;
            }
            i += len;
        }
        return true;
    };
    const std::string twoByteBoundary = shortAppName("aaaaaaaaaaaaa\xC3\xA9"); // 13 ASCII + 2-byte 'é' (15 bytes)
    expect_true(isValidUtf8(twoByteBoundary), "shortAppName never splits 2-byte UTF-8 characters");
    expect_eq(twoByteBoundary, std::string("aaaaaaaaaaaaa"), "shortAppName backs off before straddling 2-byte character");
    const std::string cjkTruncated = shortAppName("\xE7\xBB\x88\xE7\xAB\xAF\xE5\xBA\x94\xE7\x94\xA8\xE7\xA8\x8B\xE5\xBA\x8F"); // 6 CJK chars = 18 bytes
    expect_true(isValidUtf8(cjkTruncated), "shortAppName never splits 3-byte CJK UTF-8 characters");
    expect_eq(cjkTruncated, std::string("\xE7\xBB\x88\xE7\xAB\xAF\xE5\xBA\x94\xE7\x94\xA8"), "shortAppName keeps complete 3-byte UTF-8 characters within 14 bytes");
    const std::string emojiTruncated = shortAppName("\xF0\x9F\x94\xA5\xF0\x9F\x94\xA5\xF0\x9F\x94\xA5\xF0\x9F\x94\xA5"); // 4 emojis = 16 bytes
    expect_true(isValidUtf8(emojiTruncated), "shortAppName never splits 4-byte emoji UTF-8 characters");
    expect_eq(emojiTruncated.size(), static_cast<size_t>(12), "shortAppName keeps 3 complete 4-byte emojis within 14 bytes");
    expect_eq(summarizeApps({"kitty", "org.mozilla.firefox", "KITTY", "com.mitchellh.ghostty"}, 2),
              std::string("kitty · firefox +1"),
              "summarizeApps deduplicates apps and appends overflow count");

    const auto temporary = layout({makeKarta(1, 0, 0, true)}, 1, 1, area);
    expect_eq(temporary.cells.size(), size_t(1), "temporary karta cannot advertise further creation");
    const auto synthetic = layout({makeKarta(1, 0, 0), makeKarta(2, 1, 0, false, true)}, 1, 2, area);
    expect_eq(synthetic.cells.size(), size_t(2), "uncommitted preview cannot advertise further creation");
    const auto gap = layout({makeKarta(1, 0, 0), makeKarta(2, 3, 0)}, 1, 1, area);
    expect_true(std::none_of(gap.cells.begin(), gap.cells.end(), [](const auto& cell) { return cell.create && cell.karta.x == 1; }),
                "a gap toward an existing destination is not a new-page action");

    // Workspace lane creation slots: horizontal edges advertise `+` even when
    // another row extends further; vertical directions only advertise `+` at
    // the top-most / bottom-most row.
    const auto hasCreateAt = [](const Map& m, int x, int y) {
        return std::any_of(m.cells.begin(), m.cells.end(), [&](const auto& cell) {
            return cell.create && cell.karta.x == x && cell.karta.y == y;
        });
    };
    const std::vector<Karta> laneStack = {
        makeKarta(1, 0, 0, false, false, 1),
        makeKarta(2, 1, 0, false, false, 4),
        makeKarta(3, 0, -1, false, false, 5),
        makeKarta(4, 0, 1, false, false, 2),
    };
    const auto topRowMap = layout(laneStack, 3, 3, area, MapMode::DesktopCenter);
    expect_true(hasCreateAt(topRowMap, -1, -1), "top row advertises left creation slot");
    expect_true(hasCreateAt(topRowMap, 1, -1), "top row advertises right creation slot despite wider row below");
    expect_true(hasCreateAt(topRowMap, 0, -2), "top-most row advertises upper row creation slot");
    expect_true(!hasCreateAt(topRowMap, 0, 0), "downward direction to existing row is not a creation slot");
    expect_near(find(topRowMap, 3).box.x, find(topRowMap, 2).box.x, 1e-9,
                "active karta of lower row aligns directly beneath upper active karta");
    expect_near(find(topRowMap, 2).box.x, find(topRowMap, 4).box.x, 1e-9,
                "active kartas of all rows share one vertical spine");
    expect_true(find(topRowMap, 1).box.x < find(topRowMap, 2).box.x,
                "non-active sibling sits to the left of its row's active karta");

    const auto midRightMap = layout(laneStack, 2, 2, area, MapMode::DesktopCenter);
    expect_true(hasCreateAt(midRightMap, 1, 0), "middle row right edge advertises right creation slot beside aligned column 0");
    expect_true(!hasCreateAt(midRightMap, 0, -1), "middle row does not advertise upper creation slot when upper row exists");
    expect_true(!hasCreateAt(midRightMap, 0, 1), "middle row does not advertise lower creation slot when lower row exists");
    expect_true(!hasCreateAt(midRightMap, -1, 0), "leftward direction to existing sibling is not a creation slot");
    expect_near(find(midRightMap, 3).box.x, find(midRightMap, 2).box.x, 1e-9,
                "upper row active karta aligns directly above middle-row right karta");
    expect_near(find(midRightMap, 4).box.x, find(midRightMap, 2).box.x, 1e-9,
                "lower row active karta aligns directly below middle-row right karta");

    const auto distant = layout({makeKarta(1, 0, 0), makeKarta(2, 0, -100), makeKarta(3, 100, 0)}, 1, 1, area);
    expect_true(distant.right && distant.up && !distant.left && !distant.down, "off-map kartas indicate their real directions");
    // Asymmetric sparse/one-sided window clamp must not reserve phantom blank columns.
    const auto rightOnlyChain = layout({
        makeKarta(1, 0, 0, true),
        makeKarta(2, 1, 0),
        makeKarta(3, 2, 0),
        makeKarta(4, 3, 0),
        makeKarta(5, 4, 0),
        makeKarta(6, 5, 0),
    }, 1, 1, area, MapMode::OverviewCompact);
    expect_true(rightOnlyChain.right && !rightOnlyChain.left, "one-sided right chain only flags right overflow");
    expect_eq(rightOnlyChain.cells.size(), static_cast<size_t>(5), "one-sided right chain fills all 5 visible slots with occupied kartas");
    expect_near(find(rightOnlyChain, 1).box.x - rightOnlyChain.panel.x,
                (rightOnlyChain.panel.x + rightOnlyChain.panel.w) - (find(rightOnlyChain, 5).box.x + find(rightOnlyChain, 5).box.w),
                1e-6,
                "one-sided right chain has no phantom blank columns on the left");

    const auto leftOnlyChain = layout({
        makeKarta(1, -5, 0),
        makeKarta(2, -4, 0),
        makeKarta(3, -3, 0),
        makeKarta(4, -2, 0),
        makeKarta(5, -1, 0),
        makeKarta(6, 0, 0, true),
    }, 6, 6, area, MapMode::OverviewCompact);
    expect_true(leftOnlyChain.left && !leftOnlyChain.right, "one-sided left chain only flags left overflow");
    expect_eq(leftOnlyChain.cells.size(), static_cast<size_t>(5), "one-sided left chain fills all 5 visible slots with occupied kartas");
    expect_near(find(leftOnlyChain, 2).box.x - leftOnlyChain.panel.x,
                (leftOnlyChain.panel.x + leftOnlyChain.panel.w) - (find(leftOnlyChain, 6).box.x + find(leftOnlyChain, 6).box.w),
                1e-6,
                "one-sided left chain has no phantom blank columns on the right");

    // Scaled minimap aligns resolveSelectionStartBox step gap with actual rendered cellGap.
    const KartaCore::Box smallArea{0, 0, 320, 240};
    const auto scaledMap = layout({
        makeKarta(1, 0, 0),
        makeKarta(2, 1, 0),
        makeKarta(3, 2, 0),
    }, 1, 1, smallArea, MapMode::DesktopCenter);
    expect_true(scaledMap.cellGap > 0.0 && scaledMap.cellGap < 14.0, "scaled desktop minimap records a scaled cellGap");
    const auto scaledFirst = find(scaledMap, 1);
    const auto scaledSecond = find(scaledMap, 2);
    const double renderedGap = scaledSecond.box.x - (scaledFirst.box.x + scaledFirst.box.w);
    expect_near(scaledMap.cellGap, renderedGap, 1e-9, "map.cellGap matches actual rendered inter-cell gap");
    const auto offscreenSlide = resolveSelectionStartBox(scaledMap, 99, std::pair<int, int>{-5, 0}, scaledFirst);
    expect_near(scaledFirst.box.x - (offscreenSlide.x + offscreenSlide.w), renderedGap, 1e-9,
                "resolveSelectionStartBox uses actual scaled gap instead of unscaled constant");

    const auto extreme = layout({makeKarta(1, INT_MIN, INT_MIN), makeKarta(2, INT_MAX, INT_MIN), makeKarta(3, INT_MAX, INT_MAX)}, 1, 1, area);
    expect_true(extreme.right && extreme.down, "extreme sparse coordinates do not overflow");
    for (const auto mode : {MapMode::DesktopCenter, MapMode::OverviewCompact}) {
        for (const auto& bounds : std::vector<KartaCore::Box>{{0, 0, 180, 180}, {0, 0, 600, 1000}}) {
            const auto small = layout({makeKarta(1, 0, 0), makeKarta(2, 2, 2)}, 1, 1, bounds, mode);
            expect_true(small.panel.x >= 0 && small.panel.y >= 0 &&
                        small.panel.x + small.panel.w <= bounds.w + 1e-9 &&
                        small.panel.y + small.panel.h <= bounds.h + 1e-9,
                        "panel fits small and portrait outputs in both modes");
            for (const auto& cell : small.cells)
                expect_true(cell.box.x >= 0 && cell.box.y >= 0 &&
                            cell.box.x + cell.box.w <= bounds.w + 1e-9 &&
                            cell.box.y + cell.box.h <= bounds.h + 1e-9,
                            "cells fit small and portrait outputs in both modes");
        }
    }
    expect_true(layout({}, 1, 1, area).cells.empty(), "empty repository produces no map");
    expect_near(opacity(false, -1), 0, 1e-9, "HUD hidden before a switch");
    expect_near(opacity(false, 1200), 1, 1e-9, "HUD holds before fading");
    expect_near(opacity(false, 1400), .5, 1e-9, "HUD fades before deadline");
    expect_near(opacity(false, 1500), 0, 1e-9, "HUD expires");
    expect_near(opacity(true, 9000), 1, 1e-9, "overview map stays visible");
    expect_eq(resolveDisplayMonitorId(true, 2, 0, 1), 2, "overview minimap follows focused target monitor");
    expect_eq(resolveDisplayMonitorId(true, -1, 0, 1), 0, "overview minimap falls back to origin monitor when selection lacks one");
    expect_eq(resolveDisplayMonitorId(false, 2, 0, 1), 1, "desktop HUD uses action monitor outside overview");
}
