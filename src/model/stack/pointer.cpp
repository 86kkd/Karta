#include "model/stack/pointer.h"
#include "model/stack/logic.h"
#include "core/hyprland_runtime.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/layout/target/Target.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/render/WindowRenderPresentation.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

namespace KartaModel {
namespace {
OverviewActiveProbe overviewActiveProbe = nullptr;
} // namespace

void set_overview_active_probe(OverviewActiveProbe probe) {
    overviewActiveProbe = probe;
}

bool is_overview_active() {
    return overviewActiveProbe != nullptr && overviewActiveProbe();
}

namespace DeckPointer {
namespace {
struct TrackedCard {
    Card                card;
    std::optional<CBox> appliedLogicalBox;
};

struct Deck {
    std::vector<TrackedCard> cards;
    Mode                     mode;
    KartaCore::Box           viewport;
};

struct DeckEntry {
    const void* owner = nullptr;
    Deck        deck;
};

struct UpdatingGuard {
    bool& flag;
    bool  previous;
    explicit UpdatingGuard(bool& f) : flag(f), previous(std::exchange(f, true)) {}
    ~UpdatingGuard() {
        flag = previous;
    }
    UpdatingGuard(const UpdatingGuard&) = delete;
    UpdatingGuard& operator=(const UpdatingGuard&) = delete;
};

std::vector<DeckEntry> decks;
CHyprSignalListener    mouseMove;
CHyprSignalListener    renderPre;
bool                   updating = false;

bool boxesEqual(const CBox& a, const CBox& b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

auto findDeck(const void* owner) {
    return std::find_if(decks.begin(), decks.end(), [owner](const DeckEntry& entry) {
        return entry.owner == owner;
    });
}

void recordAppliedHitBox(const void* owner, size_t index, const PHLWINDOW& window, const CBox& hitBox) {
    const auto it = findDeck(owner);
    if (it == decks.end() || index >= it->deck.cards.size())
        return;
    if (it->deck.cards[index].card.window.lock() == window)
        it->deck.cards[index].appliedLogicalBox = hitBox;
}

void restoreDeck(const Deck& deck) {
    for (const auto& tracked : deck.cards) {
        if (!tracked.appliedLogicalBox)
            continue;
        const auto window = tracked.card.window.lock();
        if (!window || !window->mapped() || window->isFloating() ||
            KartaCore::HyprlandRuntime::windowIsFullscreen(window))
            continue;
        const auto target = window->layoutTarget();
        if (!target)
            continue;
        const auto current = target->position();
        // Only restore when the target still holds the deck hitbox we wrote;
        // if another stack or Hyprland already committed a newer box, keep it.
        if (!boxesEqual(current, *tracked.appliedLogicalBox) ||
            boxesEqual(current, tracked.card.visualBox))
            continue;
        target->setPositionGlobal(
            Layout::STargetBox{.logicalBox = tracked.card.visualBox, .visualBox = tracked.card.visualBox},
            Layout::TARGET_UPDATE_NO_CLIENT_CONFIGURE);
    }
}

bool deckReadyForRefresh(const Deck& deck, const PHLMONITOR& filterMonitor) {
    bool hasLiveCard = false;
    for (const auto& tracked : deck.cards) {
        const auto window = tracked.card.window.lock();
        if (!window || !window->mapped() || window->isFloating())
            continue;
        const auto workspace = window->m_workspace;
        if (!workspace || !workspace->visible())
            return false;
        if (filterMonitor && window->monitorID() != filterMonitor->m_id)
            return false;
        if (KartaCore::HyprlandRuntime::windowIsFullscreen(window) ||
            KartaCore::HyprlandRuntime::workspaceHasFullscreen(workspace))
            return false;
        hasLiveCard = true;
    }
    return hasLiveCard;
}

void refresh(const void* owner, const Deck& deck, const PHLMONITOR& filterMonitor = nullptr) {
    if (is_overview_active() || !deckReadyForRefresh(deck, filterMonitor))
        return;

    std::vector<KartaCore::Box> boxes;
    boxes.reserve(deck.cards.size());
    for (const auto& tracked : deck.cards) {
        const auto window = tracked.card.window.lock();
        if (!window || !window->mapped() || window->isFloating() ||
            KartaCore::HyprlandRuntime::windowIsFullscreen(window) ||
            !window->m_workspace || !window->m_workspace->visible()) {
            boxes.emplace_back();
            continue;
        }
        auto box = window->geometricBox(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
        const auto presentation = window->presentation().renderPresentation();
        box.expand(window->presentation().borderSize());
        box.translate(presentation.workspaceOffset + presentation.floatingOffset);
        boxes.emplace_back(box.x, box.y, box.w, box.h);
    }
    for (size_t i = 0; i < deck.cards.size(); ++i) {
        const auto& card = deck.cards[i].card;
        const auto window = card.window.lock();
        if (!window || !window->mapped() || window->isFloating() ||
            KartaCore::HyprlandRuntime::windowIsFullscreen(window) ||
            !window->m_workspace || !window->m_workspace->visible())
            continue;
        const auto target = window->layoutTarget();
        if (!target)
            continue;
        const auto visible = StackLogic::deck_hit_box(boxes, i, card.beforeActive, deck.mode, deck.viewport);
        // An empty box must not be enlarged into a hit area by border grabbing.
        const auto x = std::ceil(visible.x);
        const auto y = std::ceil(visible.y);
        const auto width = std::floor(visible.x + visible.w) - x;
        const auto height = std::floor(visible.y + visible.h) - y;
        const CBox hitBox = width > 0.0 && height > 0.0
            ? CBox{x, y, width, height} : CBox{-1e9, -1e9, 0.0, 0.0};
        const auto old = target->position();
        if (boxesEqual(old, hitBox)) {
            if (!boxesEqual(old, card.visualBox))
                recordAppliedHitBox(owner, i, window, hitBox);
            continue;
        }
        // Hyprland tests logicalBox for tiled mouse focus, while visualBox
        // controls client size and its native animation. Do not reconfigure the
        // client on every animation frame or change its visual goal here.
        target->setPositionGlobal(Layout::STargetBox{.logicalBox = hitBox, .visualBox = card.visualBox},
                                  Layout::TARGET_UPDATE_NO_CLIENT_CONFIGURE);
        recordAppliedHitBox(owner, i, window, hitBox);
    }
}

void refreshAll(const PHLMONITOR& filterMonitor = nullptr) {
    if (updating || is_overview_active())
        return;

    UpdatingGuard guard(updating);
    std::vector<const void*> owners;
    owners.reserve(decks.size());
    for (const auto& entry : decks)
        owners.push_back(entry.owner);

    for (const void* owner : owners) {
        const auto it = findDeck(owner);
        if (it == decks.end())
            continue;
        const Deck deckCopy = it->deck;
        refresh(owner, deckCopy, filterMonitor);
    }
}
} // namespace

void initialize() {
    if (!Event::bus())
        return;
    mouseMove = Event::bus()->m_events.input.mouse.move.listen([](Vector2D, Event::SCallbackInfo&) { refreshAll(); });
    renderPre = Event::bus()->m_events.render.pre.listen([](const PHLMONITOR& monitor) { refreshAll(monitor); });
}

void shutdown() {
    set_overview_active_probe(nullptr);
    mouseMove.reset();
    renderPre.reset();
    auto activeDecks = std::move(decks);
    decks.clear();
    UpdatingGuard guard(updating);
    for (const auto& entry : activeDecks)
        restoreDeck(entry.deck);
}

void update(const void* owner, std::vector<Card> cards, Mode mode, const KartaCore::Box& viewport) {
    std::vector<TrackedCard> tracked;
    tracked.reserve(cards.size());
    for (auto& card : cards)
        tracked.push_back({std::move(card), std::nullopt});

    Deck nextDeck{std::move(tracked), mode, viewport};
    if (const auto it = findDeck(owner); it != decks.end())
        it->deck = std::move(nextDeck);
    else
        decks.push_back({owner, std::move(nextDeck)});

    if (!updating && !is_overview_active()) {
        UpdatingGuard guard(updating);
        if (const auto it = findDeck(owner); it != decks.end()) {
            const Deck deckCopy = it->deck;
            refresh(owner, deckCopy);
        }
    }
}

void forget(const void* owner) {
    const auto it = findDeck(owner);
    if (it == decks.end())
        return;
    Deck removed = std::move(it->deck);
    decks.erase(it);
    UpdatingGuard guard(updating);
    restoreDeck(removed);
}
} // namespace DeckPointer
} // namespace KartaModel
