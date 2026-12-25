/** @file logic.cpp
 * @brief Project stable karta coordinates into a bounded local map.
 */
#include "logic.h"
#include "layout/karta/workspace_controller_logic.h"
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

} // namespace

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
    std::sort(kartas.begin(), kartas.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    auto anchor = std::find_if(kartas.begin(), kartas.end(), [&](const auto& c) { return c.id == selected; });
    if (anchor == kartas.end())
        anchor = std::find_if(kartas.begin(), kartas.end(), [&](const auto& c) { return c.id == current; });
    if (anchor == kartas.end())
        anchor = kartas.begin();
    const Karta center = *anchor;
    std::vector<KartaLayoutState::KartaTileNode> nodes;
    nodes.reserve(kartas.size());
    for (const auto& c : kartas) {
        nodes.push_back({
            .kartaId = c.id,
            .tileX = c.x,
            .tileY = c.y,
            .ephemeral = c.temporary,
            .synthetic = c.synthetic,
            .lastActiveOrder = c.lastActiveOrder,
        });
    }
    const auto projected = KartaLayoutState::projectLanePositions(nodes, center.id);

    struct LayoutEntry {
        Cell    cell;
        int64_t x = 0;
        int64_t y = 0;
    };
    std::vector<LayoutEntry> entries;
    entries.reserve(kartas.size() + 4);
    for (size_t i = 0; i < kartas.size(); ++i) {
        Karta aligned = kartas[i];
        const int64_t alignedX = i < projected.size() ? projected[i].x : static_cast<int64_t>(aligned.x);
        const int64_t alignedY = i < projected.size() ? projected[i].y : static_cast<int64_t>(aligned.y);
        aligned.x = static_cast<int>(std::clamp<int64_t>(alignedX, INT32_MIN, INT32_MAX));
        aligned.y = static_cast<int>(std::clamp<int64_t>(alignedY, INT32_MIN, INT32_MAX));
        entries.push_back({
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
        if (std::none_of(entries.begin(), entries.end(), [&](const auto& entry) { return entry.x == x && entry.y == y; })) {
            Karta slot;
            slot.x = static_cast<int>(x);
            slot.y = static_cast<int>(y);
            entries.push_back({
                .cell = {.karta = std::move(slot), .box = {}, .previewBox = {}, .create = true},
                .x = x,
                .y = y,
            });
        }
    }
    int64_t dataMinX = 0, dataMaxX = 0, dataMinY = center.y, dataMaxY = center.y;
    for (const auto& entry : entries) {
        dataMinX = std::min(dataMinX, entry.x);
        dataMaxX = std::max(dataMaxX, entry.x);
        dataMinY = std::min(dataMinY, entry.y);
        dataMaxY = std::max(dataMaxY, entry.y);
    }
    // Keep readable cells instead of shrinking a sparse world into tiny dots,
    // clamping to an occupied sliding window so no phantom blank columns appear.
    const auto [winMinX, winMaxX] = clamp_axis_window(0, dataMinX, dataMaxX);
    const auto [winMinY, winMaxY] = clamp_axis_window(static_cast<int64_t>(center.y), dataMinY, dataMaxY);

    int64_t minX = 0, maxX = 0, minY = center.y, maxY = center.y;
    for (const auto& entry : entries) {
        if (entry.x < winMinX || entry.x > winMaxX || entry.y < winMinY || entry.y > winMaxY)
            continue;
        minX = std::min(minX, entry.x);
        maxX = std::max(maxX, entry.x);
        minY = std::min(minY, entry.y);
        maxY = std::max(maxY, entry.y);
    }
    const double columns = static_cast<double>(maxX - minX + 1);
    const double rows = static_cast<double>(maxY - minY + 1);

    const bool desktopCenter = mode == MapMode::DesktopCenter;
    const double baseCardW = desktopCenter ? 220.0 : 112.0;
    const double baseCardH = desktopCenter ? 138.0 : 72.0;
    const double baseGap = desktopCenter ? 14.0 : 8.0;
    const double padX = desktopCenter ? 20.0 : 12.0;
    const double headerH = desktopCenter ? 36.0 : 26.0;
    const double footerH = desktopCenter ? 34.0 : 24.0;
    const double margin = desktopCenter ? 24.0 : 16.0;
    const double maxPanelW = desktopCenter
        ? std::max(148.0, std::min(area.w - margin * 2.0, area.w * 0.86))
        : std::max(148.0, std::min(area.w - margin * 2.0, std::max(area.w * 0.56, 420.0)));
    const double maxPanelH = desktopCenter
        ? std::max(148.0, std::min(area.h - margin * 2.0, area.h * 0.78))
        : std::max(148.0, std::min(area.h - margin * 2.0, std::max(area.h * 0.42, 240.0)));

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

    const double minPanelW = std::min(maxPanelW, desktopCenter ? 240.0 : 164.0);
    const double panelW = std::min(maxPanelW, std::max(minPanelW, gridW + padX * 2.0));
    const double panelH = std::min(maxPanelH, gridH + headerH + footerH);
    const double panelX = area.x + (area.w - panelW) * 0.5;
    const double panelY = desktopCenter
        ? area.y + (area.h - panelH) * 0.5
        : area.y + area.h - panelH - margin;
    map.panel = {panelX, panelY, panelW, panelH};
    map.cellGap = gap;

    const double gridOriginX = map.panel.x + (map.panel.w - gridW) * 0.5;
    const double gridOriginY = map.panel.y + headerH + (map.panel.h - headerH - footerH - gridH) * 0.5;
    const double previewInset = desktopCenter ? std::max(3.0, 5.0 * scale) : std::max(2.0, 3.0 * scale);
    const double labelStripH = desktopCenter ? std::max(16.0, 24.0 * scale) : 0.0;

    for (auto entry : entries) {
        auto& cell = entry.cell;
        if (entry.x < winMinX || entry.x > winMaxX || entry.y < winMinY || entry.y > winMaxY) {
            if (!cell.create) {
                map.left |= entry.x < winMinX;
                map.right |= entry.x > winMaxX;
                map.up |= entry.y < winMinY;
                map.down |= entry.y > winMaxY;
            }
            continue;
        }
        cell.box = {
            gridOriginX + static_cast<double>(entry.x - minX) * (cardW + gap),
            gridOriginY + static_cast<double>(entry.y - minY) * (cardH + gap),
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
std::optional<Cell> hit(const Map& map, double x, double y) {
    for (const auto& cell : map.cells)
        if (x >= cell.box.x && x < cell.box.x + cell.box.w && y >= cell.box.y && y < cell.box.y + cell.box.h)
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
            const double defaultGap = map.mode == MapMode::DesktopCenter ? 14.0 : 8.0;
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
} // namespace Overview::Minimap
