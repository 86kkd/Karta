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
    expect_near(map.panel.x + map.panel.w, area.x + area.w - 16.0, 1e-9, "overview compact map anchors near right edge");
    expect_near(map.panel.y, area.y + 16.0, 1e-9, "overview compact map anchors near top edge");
    expect_true(first.previewBox.x > first.box.x && first.previewBox.y > first.box.y &&
                first.previewBox.x + first.previewBox.w < first.box.x + first.box.w &&
                first.previewBox.y + first.previewBox.h < first.box.y + first.box.h,
                "overview compact cell reserves an inner preview box for thumbnails");
    const auto hitSecond = hit(map, second.box.x + 2, second.box.y + 2);
    expect_true(hitSecond.has_value(), "map click hits the rendered cell");
    if (hitSecond)
        expect_eq(hitSecond->karta.id, 20, "map click uses the rendered cell");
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
    for (const auto mode : {MapMode::DesktopCenter, MapMode::OverviewCompact, MapMode::OverviewFocused}) {
        for (const auto& bounds : std::vector<KartaCore::Box>{{0, 0, 180, 180}, {0, 0, 600, 1000}, {0, 0, 1440, 2560}, {0, 0, 3840, 2160}}) {
            const auto small = layout({makeKarta(1, 0, 0), makeKarta(2, 2, 2)}, 1, 1, bounds, mode);
            expect_true(small.panel.x >= 0 && small.panel.y >= 0 &&
                        small.panel.x + small.panel.w <= bounds.w + 1e-9 &&
                        small.panel.y + small.panel.h <= bounds.h + 1e-9,
                        "panel fits small, portrait, and 4K outputs in all modes");
            for (const auto& cell : small.cells) {
                expect_true(cell.box.x >= 0 && cell.box.y >= 0 &&
                            cell.box.x + cell.box.w <= bounds.w + 1e-9 &&
                            cell.box.y + cell.box.h <= bounds.h + 1e-9,
                            "cells fit small, portrait, and 4K outputs in all modes");
                expect_true(cell.previewBox.x >= cell.box.x && cell.previewBox.y >= cell.box.y &&
                            cell.previewBox.x + cell.previewBox.w <= cell.box.x + cell.box.w + 1e-9 &&
                            cell.previewBox.y + cell.previewBox.h <= cell.box.y + cell.box.h + 1e-9,
                            "preview boxes stay within their cells in all modes");
            }
        }
    }

    // Dynamic overview attention geometry: docked (0.0) <-> focused (1.0).
    const std::vector<Karta> attentionKartas = {
        makeKarta(10, 0, 0),
        makeKarta(20, 1, 0),
        makeKarta(30, 0, -1),
    };
    const auto dockedOverview = layoutOverview(attentionKartas, 10, 20, area, 0.0);
    const auto midOverview = layoutOverview(attentionKartas, 10, 20, area, 0.5);
    const auto focusedOverview = layoutOverview(attentionKartas, 10, 20, area, 1.0);
    expect_eq(dockedOverview.totalKartas, 3, "totalKartas counts real/synthetic kartas excluding creation slots");
    expect_near(dockedOverview.focusWeight, 0.0, 1e-9, "docked overview layout reports focusWeight 0");
    expect_near(midOverview.focusWeight, 0.5, 1e-9, "interpolated overview layout preserves focusWeight");
    expect_near(focusedOverview.focusWeight, 1.0, 1e-9, "focused overview layout reports focusWeight 1");
    expect_true(focusedOverview.panel.w > dockedOverview.panel.w && focusedOverview.panel.h > dockedOverview.panel.h,
                "focused overview minimap expands larger than docked state");
    expect_near(dockedOverview.panel.x + dockedOverview.panel.w, area.x + area.w - 16.0, 1e-9,
                "docked overview minimap anchors in top-right corner horizontally");
    expect_near(dockedOverview.panel.y, area.y + 16.0, 1e-9,
                "docked overview minimap anchors in top-right corner vertically");
    expect_near(focusedOverview.panel.x + focusedOverview.panel.w * 0.5, area.x + area.w * 0.5, 1e-9,
                "focused overview minimap centers horizontally on monitor");
    expect_near(focusedOverview.panel.y + focusedOverview.panel.h * 0.5, area.y + area.h * 0.5, 1e-9,
                "focused overview minimap centers vertically on monitor");
    expect_true(focusedOverview.panel.x < dockedOverview.panel.x && focusedOverview.panel.y > dockedOverview.panel.y,
                "focused overview minimap moves from top-right into monitor center");
    expect_near(midOverview.panel.x, (dockedOverview.panel.x + focusedOverview.panel.x) * 0.5, 1e-9,
                "midpoint panel x interpolates linearly between docked and focused");
    expect_near(midOverview.panel.y, (dockedOverview.panel.y + focusedOverview.panel.y) * 0.5, 1e-9,
                "midpoint panel y interpolates linearly between docked and focused");
    expect_near(midOverview.panel.w, (dockedOverview.panel.w + focusedOverview.panel.w) * 0.5, 1e-9,
                "midpoint panel width interpolates linearly between docked and focused");
    expect_near(midOverview.panel.h, (dockedOverview.panel.h + focusedOverview.panel.h) * 0.5, 1e-9,
                "midpoint panel height interpolates linearly between docked and focused");
    const auto dockedCell20 = find(dockedOverview, 20);
    const auto midCell20 = find(midOverview, 20);
    const auto focusedCell20 = find(focusedOverview, 20);
    expect_true(focusedCell20.box.w > dockedCell20.box.w && focusedCell20.box.h > dockedCell20.box.h,
                "focused overview cards grow larger than docked cards");
    expect_near(midCell20.box.w, (dockedCell20.box.w + focusedCell20.box.w) * 0.5, 1e-9,
                "midpoint cell width interpolates smoothly");
    const auto midHit = hit(midOverview, midCell20.box.x + midCell20.box.w * 0.5, midCell20.box.y + midCell20.box.h * 0.5);
    expect_true(midHit.has_value(), "hit testing hits cell on interpolated overview geometry");
    if (midHit)
        expect_eq(midHit->karta.id, 20, "hit testing returns expected karta on interpolated overview geometry");
    expect_near(layoutOverview(attentionKartas, 10, 20, area, -0.5).focusWeight, 0.0, 1e-9,
                "negative focusWeight clamps to 0");
    expect_near(layoutOverview(attentionKartas, 10, 20, area, 2.0).focusWeight, 1.0, 1e-9,
                "focusWeight above 1 clamps to 1");

    // Hover hysteresis union covers both docked and focused panel regions.
    const auto hoverUnion = unionPanelBox(dockedOverview.panel, focusedOverview.panel);
    expect_true(pointInBox(hoverUnion, dockedOverview.panel.x + 1.0, dockedOverview.panel.y + dockedOverview.panel.h - 1.0),
                "hover union includes bottom of docked panel");
    expect_true(pointInBox(hoverUnion, focusedOverview.panel.x + 1.0, focusedOverview.panel.y + 1.0),
                "hover union includes top of focused panel");

    // Responsive 4K and portrait scaling: consistent physical scale across orientation, larger on 4K.
    const KartaCore::Box fhd{0, 0, 1920, 1080};
    const KartaCore::Box qhdLandscape{0, 0, 2560, 1440};
    const KartaCore::Box qhdPortrait{0, 0, 1440, 2560};
    const KartaCore::Box uhd4k{0, 0, 3840, 2160};
    expect_near(computeUiScale(fhd), 1.0, 1e-9, "1080p uses 1.0 UI scale");
    expect_near(computeUiScale(qhdLandscape), computeUiScale(qhdPortrait), 1e-9,
                "portrait and landscape 1440p monitors share identical UI scale");
    expect_true(computeUiScale(uhd4k) > computeUiScale(qhdLandscape),
                "4K display scales minimap larger than 1440p");
    expect_near(computeUiScale(uhd4k), 1.75, 1e-9, "4K UI scale caps at 1.75");
    const auto docked1080 = layoutOverview(attentionKartas, 10, 20, fhd, 0.0);
    const auto docked4k = layoutOverview(attentionKartas, 10, 20, uhd4k, 0.0);
    expect_true(find(docked4k, 10).box.w > find(docked1080, 10).box.w * 1.5,
                "docked minimap cards scale up cleanly on 4K displays");
    expect_true(find(docked4k, 10).previewBox.y + find(docked4k, 10).previewBox.h <
                    find(docked4k, 10).box.y + find(docked4k, 10).box.h - 14.0,
                "docked overview cards reserve a dedicated bottom label strip");

    // Portrait vs landscape card orientation and sizing across all 3 modes.
    const KartaCore::Box fhdPortrait{0, 0, 1080, 1920};
    const KartaCore::Box compactPortrait{0, 0, 600, 1000};
    const KartaCore::Box scaledPortrait{0, 0, 600, 800};
    const KartaCore::Box tinyPortrait{0, 0, 180, 240};
    const KartaCore::Box squareArea{0, 0, 1000, 1000};
    expect_true(!isPortraitWorkarea(fhd) && !isPortraitWorkarea(squareArea),
                "landscape and square workareas are not treated as portrait");
    expect_true(isPortraitWorkarea(qhdPortrait) && isPortraitWorkarea(fhdPortrait) && isPortraitWorkarea(compactPortrait),
                "taller-than-wide workareas are detected as portrait");
    expect_eq(summaryNameLimit(fhd, false, 1.0), static_cast<size_t>(2), "landscape desktop HUD allows two summary names");
    expect_eq(summaryNameLimit(fhd, true, 1.0), static_cast<size_t>(2), "landscape focused overview allows two summary names");
    expect_eq(summaryNameLimit(fhd, true, 0.0), static_cast<size_t>(1), "landscape compact overview uses one summary name");
    expect_eq(summaryNameLimit(qhdPortrait, false, 1.0), static_cast<size_t>(1), "portrait desktop HUD uses one summary name for narrower cards");
    expect_eq(summaryNameLimit(qhdPortrait, true, 1.0), static_cast<size_t>(1), "portrait focused overview uses one summary name for narrower cards");
    expect_eq(summaryNameLimit(qhdPortrait, true, 0.0), static_cast<size_t>(1), "portrait compact overview uses one summary name");

    // Landscape outputs preserve existing wide proportions and exact 1080p baseline sizes.
    for (const auto& landscapeBounds : std::vector<KartaCore::Box>{fhd, qhdLandscape, uhd4k}) {
        for (const auto mode : {MapMode::DesktopCenter, MapMode::OverviewFocused, MapMode::OverviewCompact}) {
            const auto landscapeMap = layout(attentionKartas, 10, 20, landscapeBounds, mode);
            expect_true(!landscapeMap.cells.empty(), "landscape output produces minimap cells");
            for (const auto& cell : landscapeMap.cells) {
                expect_true(cell.box.w > cell.box.h, "landscape minimap cards stay wider than tall in all modes");
                expect_true(cell.previewBox.w > cell.previewBox.h, "landscape preview boxes stay wider than tall in all modes");
            }
        }
    }
    expect_near(find(layout(attentionKartas, 10, 20, fhd, MapMode::DesktopCenter), 10).box.w, 220.0, 1e-9,
                "1080p landscape DesktopCenter card width stays unchanged");
    expect_near(find(layout(attentionKartas, 10, 20, fhd, MapMode::DesktopCenter), 10).box.h, 138.0, 1e-9,
                "1080p landscape DesktopCenter card height stays unchanged");
    expect_near(find(layout(attentionKartas, 10, 20, fhd, MapMode::OverviewFocused), 10).box.h, 144.0, 1e-9,
                "1080p landscape OverviewFocused card height stays unchanged");
    expect_near(find(layout(attentionKartas, 10, 20, fhd, MapMode::OverviewCompact), 10).box.w, 148.0, 1e-9,
                "1080p landscape OverviewCompact card width stays unchanged");
    expect_near(find(layout(attentionKartas, 10, 20, fhd, MapMode::OverviewCompact), 10).box.h, 98.0, 1e-9,
                "1080p landscape OverviewCompact card height stays unchanged");

    // Portrait outputs produce golden-ratio (W/H = 0.618) portrait cards and portrait preview boxes across all 3 modes.
    expect_near(kPortraitCardAspectRatio, 0.618, 1e-12, "portrait card aspect ratio constant matches saved golden ratio");
    for (const auto& portraitBounds : std::vector<KartaCore::Box>{fhdPortrait, qhdPortrait, compactPortrait, scaledPortrait, tinyPortrait}) {
        for (const auto mode : {MapMode::DesktopCenter, MapMode::OverviewFocused, MapMode::OverviewCompact}) {
            const auto portraitMap = layout(attentionKartas, 10, 20, portraitBounds, mode);
            expect_true(!portraitMap.cells.empty(), "portrait output produces minimap cells");
            expect_true(portraitMap.panel.x >= portraitBounds.x && portraitMap.panel.y >= portraitBounds.y &&
                        portraitMap.panel.x + portraitMap.panel.w <= portraitBounds.x + portraitBounds.w + 1e-9 &&
                        portraitMap.panel.y + portraitMap.panel.h <= portraitBounds.y + portraitBounds.h + 1e-9,
                        "portrait panel stays strictly inside monitor workarea in all modes");
            for (const auto& cell : portraitMap.cells) {
                expect_true(cell.box.h > cell.box.w, "portrait minimap cards are taller than wide in all modes");
                expect_near(cell.box.w / cell.box.h, 0.618, 1e-6,
                            "portrait minimap cards maintain 0.618 golden outer aspect ratio in all modes");
                expect_true(cell.previewBox.h > cell.previewBox.w, "portrait preview boxes are taller than wide in all modes");
                expect_true(cell.previewBox.x >= cell.box.x && cell.previewBox.y >= cell.box.y &&
                            cell.previewBox.x + cell.previewBox.w <= cell.box.x + cell.box.w + 1e-9 &&
                            cell.previewBox.y + cell.previewBox.h <= cell.box.y + cell.box.h + 1e-9,
                            "portrait preview boxes stay strictly inside their cards");
            }
        }
    }

    // Dynamic overview interpolation on portrait monitors preserves portrait proportions and moves top-right -> center.
    for (const auto& portraitBounds : std::vector<KartaCore::Box>{qhdPortrait, scaledPortrait}) {
        const auto pDocked = layoutOverview(attentionKartas, 10, 20, portraitBounds, 0.0);
        const auto pMid = layoutOverview(attentionKartas, 10, 20, portraitBounds, 0.5);
        const auto pFocused = layoutOverview(attentionKartas, 10, 20, portraitBounds, 1.0);
        const auto pDockedCell = find(pDocked, 20);
        const auto pMidCell = find(pMid, 20);
        const auto pFocusedCell = find(pFocused, 20);
        expect_true(pDockedCell.box.h > pDockedCell.box.w && pDockedCell.previewBox.h > pDockedCell.previewBox.w,
                    "docked portrait overview preserves portrait card and preview proportions");
        expect_near(pDockedCell.box.w / pDockedCell.box.h, 0.618, 1e-6,
                    "docked portrait overview preserves 0.618 card aspect ratio");
        expect_true(pMidCell.box.h > pMidCell.box.w && pMidCell.previewBox.h > pMidCell.previewBox.w,
                    "midpoint interpolated portrait overview preserves portrait proportions");
        expect_near(pMidCell.box.w / pMidCell.box.h, 0.618, 1e-6,
                    "midpoint interpolated portrait overview preserves 0.618 card aspect ratio");
        expect_true(pFocusedCell.box.h > pFocusedCell.box.w && pFocusedCell.previewBox.h > pFocusedCell.previewBox.w,
                    "focused portrait overview preserves portrait card and preview proportions");
        expect_near(pFocusedCell.box.w / pFocusedCell.box.h, 0.618, 1e-6,
                    "focused portrait overview preserves 0.618 card aspect ratio");
        expect_true(pFocused.panel.w > pDocked.panel.w && pFocused.panel.h > pDocked.panel.h,
                    "portrait focused overview panel expands larger than docked state");
        expect_true(pFocusedCell.box.w > pDockedCell.box.w * 1.25 && pFocusedCell.box.h > pDockedCell.box.h * 1.25,
                    "portrait focused overview cards grow noticeably larger than docked cards");
        expect_true(pFocused.panel.x < pDocked.panel.x && pFocused.panel.y > pDocked.panel.y,
                    "portrait overview minimap moves cleanly from top-right to monitor center");
        expect_near(pFocused.panel.x + pFocused.panel.w * 0.5, portraitBounds.x + portraitBounds.w * 0.5, 1e-9,
                    "portrait focused overview centers horizontally");
        expect_near(pFocused.panel.y + pFocused.panel.h * 0.5, portraitBounds.y + portraitBounds.h * 0.5, 1e-9,
                    "portrait focused overview centers vertically");
        expect_near(pMid.panel.x, (pDocked.panel.x + pFocused.panel.x) * 0.5, 1e-9,
                    "portrait midpoint panel x interpolates linearly");
        expect_near(pMid.panel.y, (pDocked.panel.y + pFocused.panel.y) * 0.5, 1e-9,
                    "portrait midpoint panel y interpolates linearly");
        const auto pMidHit = hit(pMid, pMidCell.box.x + pMidCell.box.w * 0.5, pMidCell.box.y + pMidCell.box.h * 0.5);
        expect_true(pMidHit.has_value() && pMidHit->karta.id == 20,
                    "portrait interpolated overview hit-testing resolves exact cell");
    }

    // Concrete 1440x2560 4x3 and 5x3 reference checks matching tools/minimap-tuner/final-ratios.json.
    std::vector<Karta> portraitGrid4x3;
    int gridId = 1;
    for (int y = -1; y <= 1; ++y) {
        for (int x = 0; x < 4; ++x) {
            const int id = gridId++;
            const uint64_t activeOrder = x == 1 ? 100U : static_cast<uint64_t>(id);
            portraitGrid4x3.push_back(makeKarta(id, x, y, false, false, activeOrder));
        }
    }
    for (const auto mode : {MapMode::DesktopCenter, MapMode::OverviewFocused, MapMode::OverviewCompact}) {
        const auto gridMap = layout(portraitGrid4x3, 6, 6, qhdPortrait, mode);
        expect_true(gridMap.panel.x >= 0.0 && gridMap.panel.y >= 0.0 &&
                    gridMap.panel.x + gridMap.panel.w <= qhdPortrait.w + 1e-9 &&
                    gridMap.panel.y + gridMap.panel.h <= qhdPortrait.h + 1e-9,
                    "1440x2560 4x3 grid panel fits strictly within portrait output");
        const auto c1 = find(gridMap, 5);
        const auto c2 = find(gridMap, 6);
        expect_near(c1.box.w / c1.box.h, 0.618, 1e-9,
                    "1440x2560 4x3 portrait card aspect ratio matches saved 0.618 golden ratio");
        expect_true(c1.previewBox.h > c1.previewBox.w,
                    "1440x2560 4x3 portrait preview box stays taller than wide");
        expect_true(c1.box.y + c1.box.h - (c1.previewBox.y + c1.previewBox.h) >= 16.0,
                    "1440x2560 4x3 portrait cards reserve readable bottom label strip");
        expect_near(c2.box.x - (c1.box.x + c1.box.w), gridMap.cellGap, 1e-9,
                    "1440x2560 4x3 portrait cellGap matches rendered horizontal spacing");
        if (mode == MapMode::OverviewCompact) {
            expect_near(c1.box.w, 130.67, 0.01, "1440x2560 4x3 compact cardW matches final-ratios.json");
            expect_near(c1.box.h, 211.43, 0.01, "1440x2560 4x3 compact cardH matches final-ratios.json");
            expect_near(c1.previewBox.w / c1.previewBox.h, 0.6864, 0.001,
                        "1440x2560 4x3 compact previewRatio matches final-ratios.json");
            expect_near(gridMap.panel.w, 600.0, 0.05, "1440x2560 4x3 compact panelW matches final-ratios.json");
            expect_near(gridMap.panel.h, 733.0, 0.05, "1440x2560 4x3 compact panelH matches final-ratios.json");
            expect_true(gridMap.panel.y < 40.0 && gridMap.panel.x + gridMap.panel.w > qhdPortrait.w - 40.0,
                        "1440x2560 4x3 compact portrait minimap docks cleanly in top-right");
        } else {
            expect_near(c1.box.w, 192.0, 1e-6, "1440x2560 4x3 expanded cardW matches final-ratios.json");
            expect_near(c1.box.h, 310.68, 0.01, "1440x2560 4x3 expanded cardH matches final-ratios.json");
            expect_near(c1.previewBox.w, 178.67, 0.01, "1440x2560 4x3 expanded previewW matches final-ratios.json");
            expect_near(c1.previewBox.h, 265.35, 0.01, "1440x2560 4x3 expanded previewH matches final-ratios.json");
            expect_near(c1.previewBox.w / c1.previewBox.h, 0.6733, 0.001,
                        "1440x2560 4x3 expanded previewRatio matches final-ratios.json");
            expect_near(gridMap.panel.w, 877.3, 0.05, "1440x2560 4x3 expanded panelW matches final-ratios.json");
            expect_near(gridMap.panel.h, 1062.7, 0.05, "1440x2560 4x3 expanded panelH matches final-ratios.json");
        }
    }
    std::vector<Karta> portraitGrid5x3 = portraitGrid4x3;
    for (int y = -1; y <= 1; ++y) {
        const int id = gridId++;
        portraitGrid5x3.push_back(makeKarta(id, 4, y, false, false, static_cast<uint64_t>(id)));
    }
    const auto grid5x3 = layout(portraitGrid5x3, 6, 6, qhdPortrait, MapMode::DesktopCenter);
    expect_true(grid5x3.panel.x >= 0.0 && grid5x3.panel.x + grid5x3.panel.w <= qhdPortrait.w + 1e-9 &&
                grid5x3.panel.y >= 0.0 && grid5x3.panel.y + grid5x3.panel.h <= qhdPortrait.h + 1e-9,
                "1440x2560 5x3 grid fits cleanly within portrait output");
    const auto grid5x3Cell = find(grid5x3, 6);
    expect_near(grid5x3Cell.box.w / grid5x3Cell.box.h, 0.618, 1e-6,
                "1440x2560 5x3 grid preserves 0.618 portrait card aspect ratio");
    expect_true(grid5x3Cell.previewBox.h > grid5x3Cell.previewBox.w,
                "1440x2560 5x3 grid keeps portrait preview boxes");

    expect_true(layout({}, 1, 1, area).cells.empty(), "empty repository produces no map");
    expect_near(opacity(false, -1), 0, 1e-9, "HUD hidden before a switch");
    expect_near(opacity(false, 1200), 1, 1e-9, "HUD holds before fading");
    expect_near(opacity(false, 1400), .5, 1e-9, "HUD fades before deadline");
    expect_near(opacity(false, 1500), 0, 1e-9, "HUD expires");
    expect_near(desktopHudOpacity(400, -1.0, 1.0), 1.0, 1e-9, "desktop HUD holds full opacity without early dismiss");
    expect_near(desktopHudOpacity(400, 0.0, 1.0), 1.0, 1e-9, "early move_focus dismiss starts seamlessly from current opacity");
    expect_true(desktopHudOpacity(480, 80.0, 1.0) > 0.0 && desktopHudOpacity(480, 80.0, 1.0) < 0.5,
                "early move_focus dismiss fades smoothly mid-way through 160ms");
    expect_near(desktopHudOpacity(560, 160.0, 1.0), 0.0, 1e-9, "early move_focus dismiss finishes at 160ms");
    expect_near(desktopHudOpacity(1420, 0.0, 0.4), 0.4, 1e-9,
                "early dismiss during natural fade preserves partial opacity without jumping");
    expect_near(desktopHudOpacity(1500, 80.0, 0.4), 0.0, 1e-9,
                "early dismiss never extends desktop HUD beyond its natural 1.5s deadline");
    expect_near(opacity(true, 9000), 1, 1e-9, "overview map stays visible");
    expect_near(overviewBackdropDimAlpha(0.0), 0.0, 1e-9, "docked overview keeps window previews at 100% brightness");
    expect_true(overviewBackdropDimAlpha(0.5) > 0.15 && overviewBackdropDimAlpha(0.5) < 0.30,
                "partial map focus applies intermediate backdrop dim");
    expect_near(overviewBackdropDimAlpha(1.0), 0.44, 1e-9, "full map focus dims window layer to elevate minimap");
    expect_near(overviewMonitorProminence(true, 0.0), 1.0, 1e-9, "focused monitor always renders at full prominence");
    expect_true(overviewMonitorProminence(false, 0.0) < 1.0 && overviewMonitorProminence(false, 0.0) >= 0.80,
                "secondary monitor renders slightly softer when docked");
    expect_near(overviewMonitorProminence(false, 1.0), 1.0, 1e-9,
                "secondary monitor rises to full prominence during map focus");
    expect_true(shouldDisplayOnMonitor(true, 0, false) && shouldDisplayOnMonitor(true, 1, false) && shouldDisplayOnMonitor(true, 2, false),
                "overview displays synchronized minimap on every enabled monitor");
    expect_true(shouldDisplayOnMonitor(false, 0, true) && shouldDisplayOnMonitor(false, 1, true) && shouldDisplayOnMonitor(false, 2, true),
                "desktop HUD displays simultaneously on every enabled monitor when active");
    expect_true(!shouldDisplayOnMonitor(false, 0, false) && !shouldDisplayOnMonitor(false, 1, false),
                "inactive desktop HUD displays on no monitor");
    expect_true(!shouldDisplayOnMonitor(true, -1, false) && !shouldDisplayOnMonitor(false, -1, true),
                "invalid monitor id is never displayed");
    expect_eq(resolveDisplayMonitorId(true, 2, 0, 1), 2, "overview minimap follows focused target monitor");
    expect_eq(resolveDisplayMonitorId(true, -1, 0, 1), 0, "overview minimap falls back to origin monitor when selection lacks one");
    expect_eq(resolveDisplayMonitorId(false, 2, 0, 1), 1, "desktop HUD uses action monitor outside overview");

    // Per-monitor workspace binding filtering prevents mixing landscape and portrait windows across monitors.
    const std::vector<WorkspaceBinding> dualMonitorBindings = {
        {.monitorId = 0, .workspaceId = 1, .special = false},
        {.monitorId = 1, .workspaceId = 2, .special = false},
        {.monitorId = 0, .workspaceId = -98, .special = true},
        {.monitorId = 0, .workspaceId = Overview::INVALID_WORKSPACE_ID, .special = false},
        {.monitorId = 0, .workspaceId = 1, .special = false}, // duplicate entry should deduplicate
    };
    expect_true(workspaceBindingBelongsToMonitor(dualMonitorBindings[0], 0),
                "matching non-special workspace binding belongs to target monitor");
    expect_true(!workspaceBindingBelongsToMonitor(dualMonitorBindings[1], 0),
                "other monitor workspace binding is excluded from target monitor");
    expect_true(!workspaceBindingBelongsToMonitor(dualMonitorBindings[2], 0),
                "special workspace binding is excluded from minimap");
    expect_true(!workspaceBindingBelongsToMonitor(dualMonitorBindings[3], 0),
                "invalid workspace id binding is excluded from minimap");
    expect_true(!workspaceBindingBelongsToMonitor(dualMonitorBindings[0], -1),
                "invalid target monitor matches no workspace binding");

    const auto mon0Workspaces = boundWorkspacesForMonitor(dualMonitorBindings, 0);
    expect_eq(mon0Workspaces.size(), static_cast<size_t>(1), "monitor 0 selects only its own deduplicated non-special workspace");
    expect_eq(mon0Workspaces[0], static_cast<WORKSPACEID>(1), "monitor 0 resolves workspace 1");
    const auto mon1Workspaces = boundWorkspacesForMonitor(dualMonitorBindings, 1);
    expect_eq(mon1Workspaces.size(), static_cast<size_t>(1), "monitor 1 selects only its own workspace");
    expect_eq(mon1Workspaces[0], static_cast<WORKSPACEID>(2), "monitor 1 resolves workspace 2");
    expect_true(boundWorkspacesForMonitor(dualMonitorBindings, 2).empty(),
                "monitor with no bound workspace in a karta resolves empty workspace list");
    expect_true(boundWorkspacesForMonitor(dualMonitorBindings, -1).empty(),
                "invalid target monitor resolves empty workspace list");

    expect_true(workspaceRuntimeMatchesMonitor(0, 0), "runtime workspace on matching monitor is accepted");
    expect_true(!workspaceRuntimeMatchesMonitor(1, 0), "runtime workspace migrated to another monitor is rejected");
    expect_true(workspaceRuntimeMatchesMonitor(-1, 0), "unmaterialized runtime workspace falls back to repository monitor binding");
    expect_true(!workspaceRuntimeMatchesMonitor(0, -1), "invalid target monitor rejects runtime workspace");
}
