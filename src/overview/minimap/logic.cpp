/** @file logic.cpp
 * @brief Project stable karta coordinates into a bounded local map.
 */
#include "logic.h"
#include "layout/karta/workspace_controller_logic.h"
#include "overview/karta_tile_nodes.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>

namespace Overview::Minimap {
namespace {

std::string lowercase_copy(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char ch : text)
        out.push_back(static_cast<char>(std::tolower(ch)));
    return out;
}

bool is_utf8_continuation(unsigned char byte) {
    return (byte & 0xC0U) == 0x80U;
}

size_t utf8_lead_length(unsigned char lead) {
    if ((lead & 0x80U) == 0x00U)
        return 1;
    if ((lead & 0xE0U) == 0xC0U)
        return 2;
    if ((lead & 0xF0U) == 0xE0U)
        return 3;
    if ((lead & 0xF8U) == 0xF0U)
        return 4;
    return 1;
}

// Truncate `text` to at most `maxBytes` bytes without ever splitting a
// multi-byte UTF-8 codepoint across its continuation bytes (0x80..0xBF).
std::string truncate_utf8_bytes(const std::string& text, size_t maxBytes) {
    if (text.size() <= maxBytes)
        return text;

    size_t pos = 0;
    while (pos < text.size()) {
        const auto lead = static_cast<unsigned char>(text[pos]);
        const size_t expectedLen = utf8_lead_length(lead);
        size_t actualLen = 1;
        while (actualLen < expectedLen && pos + actualLen < text.size() &&
               is_utf8_continuation(static_cast<unsigned char>(text[pos + actualLen]))) {
            ++actualLen;
        }
        if (pos + actualLen > maxBytes)
            break;
        pos += actualLen;
    }
    return text.substr(0, pos);
}

std::pair<int64_t, int64_t> clamp_axis_window(int64_t center, int64_t dataMin, int64_t dataMax) {
    if (dataMax - dataMin <= 4)
        return {dataMin, dataMax};

    int64_t winMin = center - 2;
    int64_t winMax = center + 2;
    if (winMin < dataMin) {
        const int64_t shift = dataMin - winMin;
        winMin = dataMin;
        winMax = std::min(dataMax, winMax + shift);
    } else if (winMax > dataMax) {
        const int64_t shift = winMax - dataMax;
        winMax = dataMax;
        winMin = std::max(dataMin, winMin - shift);
    }
    return {winMin, winMax};
}

struct LayoutEntry {
    Cell    cell;
    int64_t x = 0;
    int64_t y = 0;
};

struct ProjectedGrid {
    std::vector<LayoutEntry> entries;
    int64_t                  winMinX = 0;
    int64_t                  winMaxX = 0;
    int64_t                  winMinY = 0;
    int64_t                  winMaxY = 0;
    int64_t                  minX = 0;
    int64_t                  maxX = 0;
    int64_t                  minY = 0;
    int64_t                  maxY = 0;
    int                      totalKartas = 0;
};

ProjectedGrid build_projected_grid(std::vector<Karta> kartas, int current, int selected) {
    ProjectedGrid grid;
    grid.totalKartas = static_cast<int>(kartas.size());
    std::sort(kartas.begin(), kartas.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    auto anchor = std::find_if(kartas.begin(), kartas.end(), [&](const auto& c) { return c.id == selected; });
    if (anchor == kartas.end())
        anchor = std::find_if(kartas.begin(), kartas.end(), [&](const auto& c) { return c.id == current; });
    if (anchor == kartas.end())
        anchor = kartas.begin();
    const Karta center = *anchor;
    const auto nodes = Overview::buildKartaTileNodes(kartas, [](const Karta& c) {
        return Overview::makeKartaTileNode(c.id, c.x, c.y, c.temporary, c.synthetic, c.lastActiveOrder);
    });
    const auto projected = KartaLayoutState::projectLanePositions(nodes, center.id);

    grid.entries.reserve(kartas.size() + 4);
    for (size_t i = 0; i < kartas.size(); ++i) {
        Karta aligned = kartas[i];
        const int64_t alignedX = i < projected.size() ? projected[i].x : static_cast<int64_t>(aligned.x);
        const int64_t alignedY = i < projected.size() ? projected[i].y : static_cast<int64_t>(aligned.y);
        aligned.x = static_cast<int>(std::clamp<int64_t>(alignedX, INT32_MIN, INT32_MAX));
        aligned.y = static_cast<int>(std::clamp<int64_t>(alignedY, INT32_MIN, INT32_MAX));
        grid.entries.push_back({
            .cell = {.karta = std::move(aligned), .number = static_cast<int>(i + 1), .box = {}, .previewBox = {},
                     .current = kartas[i].id == current, .selected = kartas[i].id == selected},
            .x = alignedX,
            .y = alignedY,
        });
    }

    // Only advertise immediate creation slots using the exact same workspace
    // lane routing as keyboard navigation. The selected anchor always sits at
    // lane-aligned column 0 so upper/lower focused kartas stay vertically adjacent.
    constexpr std::array<std::pair<int, int>, 4> deltas{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
    for (const auto& delta : deltas) {
        const auto direction = delta.first < 0 ? Direction::Left : delta.first > 0 ? Direction::Right :
                               delta.second < 0 ? Direction::Up : Direction::Down;
        const auto plan = KartaLayoutState::planDirectionalKartaMove(nodes, center.id, direction);
        if (plan.action != KartaLayoutState::KartaNavigationAction::CreateSynthetic)
            continue;
        const int64_t x = static_cast<int64_t>(delta.first);
        const int64_t y = static_cast<int64_t>(center.y) + delta.second;
        if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX)
            continue;
        if (std::none_of(grid.entries.begin(), grid.entries.end(), [&](const auto& entry) { return entry.x == x && entry.y == y; })) {
            Karta slot;
            slot.x = static_cast<int>(x);
            slot.y = static_cast<int>(y);
            grid.entries.push_back({
                .cell = {.karta = std::move(slot), .box = {}, .previewBox = {}, .create = true},
                .x = x,
                .y = y,
            });
        }
    }

    int64_t dataMinX = 0, dataMaxX = 0, dataMinY = center.y, dataMaxY = center.y;
    for (const auto& entry : grid.entries) {
        dataMinX = std::min(dataMinX, entry.x);
        dataMaxX = std::max(dataMaxX, entry.x);
        dataMinY = std::min(dataMinY, entry.y);
        dataMaxY = std::max(dataMaxY, entry.y);
    }
    // Keep readable cells instead of shrinking a sparse world into tiny dots,
    // clamping to an occupied sliding window so no phantom blank columns appear.
    const auto [winMinX, winMaxX] = clamp_axis_window(0, dataMinX, dataMaxX);
    const auto [winMinY, winMaxY] = clamp_axis_window(static_cast<int64_t>(center.y), dataMinY, dataMaxY);
    grid.winMinX = winMinX;
    grid.winMaxX = winMaxX;
    grid.winMinY = winMinY;
    grid.winMaxY = winMaxY;

    grid.minX = 0;
    grid.maxX = 0;
    grid.minY = center.y;
    grid.maxY = center.y;
    for (const auto& entry : grid.entries) {
        if (entry.x < winMinX || entry.x > winMaxX || entry.y < winMinY || entry.y > winMaxY)
            continue;
        grid.minX = std::min(grid.minX, entry.x);
        grid.maxX = std::max(grid.maxX, entry.x);
        grid.minY = std::min(grid.minY, entry.y);
        grid.maxY = std::max(grid.maxY, entry.y);
    }
    return grid;
}

KartaCore::Box lerp_box(const KartaCore::Box& a, const KartaCore::Box& b, double t) {
    return {
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.w + (b.w - a.w) * t,
        a.h + (b.h - a.h) * t,
    };
}

Map place_grid(const ProjectedGrid& grid, const KartaCore::Box& area, MapMode mode) {
    Map map;
    map.mode = mode;
    map.totalKartas = grid.totalKartas;
    const double uiScale = computeUiScale(area);
    map.uiScale = uiScale;
    map.focusWeight = mode == MapMode::OverviewCompact ? 0.0 : 1.0;

    const double columns = static_cast<double>(grid.maxX - grid.minX + 1);
    const double rows = static_cast<double>(grid.maxY - grid.minY + 1);

    const bool desktopCenter = mode == MapMode::DesktopCenter;
    const bool overviewFocused = mode == MapMode::OverviewFocused;
    const bool expanded = desktopCenter || overviewFocused;
    const bool portrait = isPortraitWorkarea(area);
    const double portraitAspect = portrait && area.h > 0.0
        ? std::clamp(area.w / area.h, 0.50, 0.72)
        : 1.0;

    const double basePreviewInset = (expanded ? 5.0 : 3.5) * uiScale;
    const double baseLabelStrip = (expanded ? 24.0 : 19.0) * uiScale;
    const double baseCardW = portrait
        ? (expanded ? 144.0 : 98.0) * uiScale
        : (expanded ? 220.0 : 148.0) * uiScale;
    const double baseCardH = portrait
        ? (std::max(16.0, baseCardW - basePreviewInset * 2.0) / portraitAspect + basePreviewInset * 2.0 + baseLabelStrip)
        : (desktopCenter ? 138.0 : (overviewFocused ? 144.0 : 98.0)) * uiScale;
    const double baseGap = (expanded ? 14.0 : 10.0) * uiScale;
    const double padX = (expanded ? 20.0 : 14.0) * uiScale;
    const double headerH = (expanded ? 36.0 : 28.0) * uiScale;
    const double footerH = (expanded ? 34.0 : 26.0) * uiScale;
    const double margin = (desktopCenter ? 24.0 : (overviewFocused ? 20.0 : 16.0)) * uiScale;

    const double compactMinPanelW = portrait ? 260.0 : 420.0;
    const double compactMaxPanelH = portrait ? std::max(area.h * 0.46, 300.0) : std::max(area.h * 0.36, 260.0);
    const double maxPanelW = expanded
        ? std::min(area.w, std::max(148.0, std::min(area.w - margin * 2.0, area.w * 0.86)))
        : std::min(area.w, std::max(148.0, std::min(area.w - margin * 2.0, std::max(area.w * 0.56, compactMinPanelW))));
    const double maxPanelH = desktopCenter
        ? std::min(area.h, std::max(148.0, std::min(area.h - margin * 2.0, area.h * 0.78)))
        : (overviewFocused
               ? std::min(area.h, std::max(148.0, std::min(area.h - margin * 2.0, area.h * 0.74)))
               : std::min(area.h, std::max(148.0, std::min(area.h - margin * 2.0, compactMaxPanelH))));

    const double availGridW = std::max(32.0, maxPanelW - padX * 2.0);
    const double availGridH = std::max(32.0, maxPanelH - headerH - footerH);
    const double idealGridW = columns * baseCardW + std::max(0.0, columns - 1.0) * baseGap;
    const double idealGridH = rows * baseCardH + std::max(0.0, rows - 1.0) * baseGap;
    const double prelimScale = std::min({1.0, availGridW / std::max(1.0, idealGridW), availGridH / std::max(1.0, idealGridH)});
    const double gap = std::max(2.0, baseGap * prelimScale);
    const double maxCardW = std::max(1.0, (availGridW - std::max(0.0, columns - 1.0) * gap) / columns);
    const double maxCardH = std::max(1.0, (availGridH - std::max(0.0, rows - 1.0) * gap) / rows);
    const double scale = std::min({1.0, maxCardW / baseCardW, maxCardH / baseCardH});

    const double cardW = std::max(1.0, baseCardW * scale);
    const double cardH = std::max(1.0, baseCardH * scale);
    const double gridW = columns * cardW + std::max(0.0, columns - 1.0) * gap;
    const double gridH = rows * cardH + std::max(0.0, rows - 1.0) * gap;

    const double minPanelW = std::min(maxPanelW, (expanded ? 240.0 : 196.0) * uiScale);
    const double panelW = std::min(maxPanelW, std::max(minPanelW, gridW + padX * 2.0));
    const double panelH = std::min(maxPanelH, gridH + headerH + footerH);
    const double safeMarginX = std::min(margin, std::max(0.0, (area.w - panelW) * 0.5));
    const double safeMarginY = std::min(margin, std::max(0.0, (area.h - panelH) * 0.5));
    const double minPanelY = area.y + safeMarginY;
    const double maxPanelY = area.y + area.h - panelH - safeMarginY;
    double panelX = area.x + (area.w - panelW) * 0.5;
    double panelY = area.y + (area.h - panelH) * 0.5;
    if (mode == MapMode::OverviewCompact) {
        // Initial docked overview minimap sits cleanly in the top-right corner.
        panelX = area.x + area.w - panelW - safeMarginX;
        panelY = minPanelY;
    } else if (mode == MapMode::OverviewFocused) {
        // Map-focused overview minimap elevates directly to the center of the monitor.
        panelX = area.x + (area.w - panelW) * 0.5;
        panelY = std::clamp(area.y + (area.h - panelH) * 0.5, minPanelY, maxPanelY);
    }
    map.panel = {panelX, panelY, panelW, panelH};
    map.cellGap = gap;

    const double gridOriginX = map.panel.x + (map.panel.w - gridW) * 0.5;
    const double gridOriginY = map.panel.y + headerH + (map.panel.h - headerH - footerH - gridH) * 0.5;
    const double previewInset = expanded ? std::max(3.0, 5.0 * uiScale * scale) : std::max(2.0, 3.5 * uiScale * scale);
    const double maxLabelStrip = std::max(0.0, cardH - previewInset * 2.0 - 12.0);
    const double desiredLabelStrip = expanded
        ? std::max(16.0, 24.0 * uiScale * scale)
        : std::max(13.0, 19.0 * uiScale * scale);
    const double labelStripH = ((desktopCenter && !portrait) || cardH >= 48.0)
        ? std::min(maxLabelStrip, desiredLabelStrip)
        : 0.0;

    map.cells.reserve(grid.entries.size());
    for (auto entry : grid.entries) {
        auto& cell = entry.cell;
        if (entry.x < grid.winMinX || entry.x > grid.winMaxX || entry.y < grid.winMinY || entry.y > grid.winMaxY) {
            if (!cell.create) {
                map.left |= entry.x < grid.winMinX;
                map.right |= entry.x > grid.winMaxX;
                map.up |= entry.y < grid.winMinY;
                map.down |= entry.y > grid.winMaxY;
            }
            continue;
        }
        cell.box = {
            gridOriginX + static_cast<double>(entry.x - grid.minX) * (cardW + gap),
            gridOriginY + static_cast<double>(entry.y - grid.minY) * (cardH + gap),
            cardW,
            cardH,
        };
        cell.previewBox = {
            cell.box.x + previewInset,
            cell.box.y + previewInset,
            std::max(1.0, cell.box.w - previewInset * 2.0),
            std::max(1.0, cell.box.h - previewInset * 2.0 - labelStripH),
        };
        map.cells.push_back(std::move(cell));
    }
    return map;
}

} // namespace

double computeUiScale(const KartaCore::Box& area) {
    const double shortSide = std::min(area.w, area.h);
    return std::clamp(shortSide / 1080.0, 1.0, 1.75);
}

bool isPortraitWorkarea(const KartaCore::Box& workarea) {
    return workarea.h > workarea.w;
}

size_t summaryNameLimit(const KartaCore::Box& workarea, bool inOverview, double focusWeight) {
    if (isPortraitWorkarea(workarea))
        return 1;
    return (!inOverview || focusWeight >= 0.5) ? 2 : 1;
}

std::string shortAppName(const std::string& appId) {
    if (appId.empty())
        return {};
    std::string name = appId;
    if (const auto dot = name.rfind('.'); dot != std::string::npos && dot + 1 < name.size())
        name = name.substr(dot + 1);
    if (const auto slash = name.rfind('/'); slash != std::string::npos && slash + 1 < name.size())
        name = name.substr(slash + 1);
    return truncate_utf8_bytes(name, 14);
}

std::string summarizeApps(const std::vector<std::string>& appIds, size_t maxNames) {
    std::vector<std::string> unique;
    std::vector<std::string> seenLower;
    for (const auto& raw : appIds) {
        const auto shortName = shortAppName(raw);
        if (shortName.empty())
            continue;
        const auto lower = lowercase_copy(shortName);
        if (std::find(seenLower.begin(), seenLower.end(), lower) != seenLower.end())
            continue;
        seenLower.push_back(lower);
        unique.push_back(shortName);
    }
    if (unique.empty())
        return {};

    const auto shown = std::min(unique.size(), std::max<size_t>(1, maxNames));
    std::string result;
    for (size_t i = 0; i < shown; ++i) {
        if (i > 0)
            result += " · ";
        result += unique[i];
    }
    if (unique.size() > shown)
        result += " +" + std::to_string(unique.size() - shown);
    return result;
}

Map layout(std::vector<Karta> kartas, int current, int selected, const KartaCore::Box& area, MapMode mode) {
    Map map;
    map.mode = mode;
    if (kartas.empty() || area.w < 180 || area.h < 180)
        return map;

    const auto grid = build_projected_grid(std::move(kartas), current, selected);
    return place_grid(grid, area, mode);
}

Map layoutOverview(std::vector<Karta> kartas, int current, int selected, const KartaCore::Box& area, double focusWeight) {
    const double weight = std::clamp(focusWeight, 0.0, 1.0);
    if (kartas.empty() || area.w < 180 || area.h < 180) {
        Map empty;
        empty.mode = weight >= 0.5 ? MapMode::OverviewFocused : MapMode::OverviewCompact;
        empty.focusWeight = weight;
        return empty;
    }

    const auto grid = build_projected_grid(std::move(kartas), current, selected);
    if (weight <= 0.0)
        return place_grid(grid, area, MapMode::OverviewCompact);
    if (weight >= 1.0)
        return place_grid(grid, area, MapMode::OverviewFocused);

    Map docked = place_grid(grid, area, MapMode::OverviewCompact);
    const Map focused = place_grid(grid, area, MapMode::OverviewFocused);
    docked.mode = weight >= 0.5 ? MapMode::OverviewFocused : MapMode::OverviewCompact;
    docked.focusWeight = weight;
    docked.panel = lerp_box(docked.panel, focused.panel, weight);
    docked.cellGap = docked.cellGap + (focused.cellGap - docked.cellGap) * weight;

    const size_t count = std::min(docked.cells.size(), focused.cells.size());
    for (size_t i = 0; i < count; ++i) {
        docked.cells[i].box = lerp_box(docked.cells[i].box, focused.cells[i].box, weight);
        docked.cells[i].previewBox = lerp_box(docked.cells[i].previewBox, focused.cells[i].previewBox, weight);
    }
    return docked;
}

bool pointInBox(const KartaCore::Box& box, double x, double y) {
    return x >= box.x && x < box.x + box.w && y >= box.y && y < box.y + box.h;
}

KartaCore::Box unionPanelBox(const KartaCore::Box& a, const KartaCore::Box& b) {
    if (a.w <= 0.0 || a.h <= 0.0)
        return b;
    if (b.w <= 0.0 || b.h <= 0.0)
        return a;
    const double x0 = std::min(a.x, b.x);
    const double y0 = std::min(a.y, b.y);
    const double x1 = std::max(a.x + a.w, b.x + b.w);
    const double y1 = std::max(a.y + a.h, b.y + b.h);
    return {x0, y0, x1 - x0, y1 - y0};
}

std::optional<Cell> hit(const Map& map, double x, double y) {
    for (const auto& cell : map.cells)
        if (pointInBox(cell.box, x, y))
            return cell;
    return std::nullopt;
}
KartaCore::Box resolveSelectionStartBox(const Map& map,
                                        int fromKartaId,
                                        std::optional<std::pair<int, int>> fromTile,
                                        const Cell& targetCell) {
    if (fromKartaId >= 0) {
        for (const auto& cell : map.cells) {
            if (!cell.create && cell.karta.id == fromKartaId)
                return cell.box;
        }
    }

    if (fromTile) {
        for (const auto& cell : map.cells) {
            if (cell.karta.x == fromTile->first && cell.karta.y == fromTile->second)
                return cell.box;
        }

        const int dx = fromTile->first - targetCell.karta.x;
        const int dy = fromTile->second - targetCell.karta.y;
        if (dx != 0 || dy != 0) {
            const double defaultGap = map.mode == MapMode::OverviewCompact ? 10.0 : 14.0;
            const double gap = map.cellGap > 0.0 ? map.cellGap : defaultGap;
            const double stepX = targetCell.box.w + gap;
            const double stepY = targetCell.box.h + gap;
            const double dirX = static_cast<double>(std::clamp(dx, -1, 1));
            const double dirY = static_cast<double>(std::clamp(dy, -1, 1));
            return {
                targetCell.box.x + dirX * stepX,
                targetCell.box.y + dirY * stepY,
                targetCell.box.w,
                targetCell.box.h,
            };
        }
    }

    return targetCell.box;
}
double opacity(bool overview, double elapsedMs) {
    if (overview)
        return 1.0;
    if (elapsedMs < 0)
        return 0.0;
    return std::clamp((1500.0 - elapsedMs) / 200.0, 0.0, 1.0);
}
double desktopHudOpacity(double elapsedMs, double dismissElapsedMs, double dismissFromOpacity) {
    const double base = opacity(false, elapsedMs);
    if (base <= 0.0 || dismissElapsedMs < 0.0)
        return base;
    const double t = std::clamp(dismissElapsedMs / 160.0, 0.0, 1.0);
    const double inv = 1.0 - t;
    const double eased = 1.0 - inv * inv * inv;
    const double dismissed = std::clamp(dismissFromOpacity, 0.0, 1.0) * (1.0 - eased);
    return std::min(base, dismissed);
}
double overviewBackdropDimAlpha(double focusWeight) {
    return 0.44 * std::clamp(focusWeight, 0.0, 1.0);
}
double overviewMonitorProminence(bool focusedMonitor, double focusWeight) {
    if (focusedMonitor)
        return 1.0;
    return 0.86 + 0.14 * std::clamp(focusWeight, 0.0, 1.0);
}
bool workspaceBindingBelongsToMonitor(const WorkspaceBinding& binding, int monitorId) {
    return monitorId >= 0 &&
           !binding.special &&
           binding.workspaceId != Overview::INVALID_WORKSPACE_ID &&
           binding.monitorId == monitorId;
}
std::vector<WORKSPACEID> boundWorkspacesForMonitor(const std::vector<WorkspaceBinding>& bindings, int monitorId) {
    std::vector<WORKSPACEID> result;
    if (monitorId < 0)
        return result;
    result.reserve(bindings.size());
    for (const auto& binding : bindings) {
        if (!workspaceBindingBelongsToMonitor(binding, monitorId))
            continue;
        if (std::find(result.begin(), result.end(), binding.workspaceId) == result.end())
            result.push_back(binding.workspaceId);
    }
    return result;
}
} // namespace Overview::Minimap
