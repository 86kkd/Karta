#pragma once
#include <vector>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprutils/math/Box.hpp>
#include "core/types.h"

namespace KartaModel {

using OverviewActiveProbe = bool (*)();
void set_overview_active_probe(OverviewActiveProbe probe);
bool is_overview_active();

namespace DeckPointer {
struct Card {
    PHLWINDOWREF window;
    Hyprutils::Math::CBox visualBox;
    bool beforeActive = false;
};
void initialize();
void shutdown();
void update(const void* owner, std::vector<Card> cards, Mode mode, const KartaCore::Box& viewport);
void forget(const void* owner);
} // namespace DeckPointer

} // namespace KartaModel
