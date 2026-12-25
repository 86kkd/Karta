/**
 * @file core.h
 * @brief Shared geometry/model utilities used by karta modules.
 *
 * Centralized helpers for window/monitor adaptation, geometry utilities, and
 * mark storage are kept here so layout and model layers share the same
 * low-level behavior.
 */
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/layout/target/Target.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>

#include "core/hyprland_runtime.h"
#include "core/service_slot.h"

namespace KartaCore {

// Convert the generic tiled target used by Hyprland into a concrete window pointer.
PHLWINDOW windowFromTarget(const SP<Layout::ITarget>& target);

// Resolve keyboard action context from focus, falling back to the pointer.
PHLMONITOR monitorForKeyboardAction();

// Cross-workspace bookmark table used by marks:* dispatchers.
class Marks {
public:
    Marks() = default;
    ~Marks() { reset(); }

    // Remove all marks.
    void reset();
    // Add/replace a mark for the given name.
    void add(const PHLWINDOW& window, const std::string &name);
    // Delete a mark by name.
    void del(const std::string &name);
    // Remove all marks that refer to a dying window.
    void remove(const PHLWINDOW& window);
    // Resolve a name to window pointer, or null if missing.
    PHLWINDOW visit(const std::string &name);
    // Snapshot live bookmark names paired with each window's stable key.
    std::vector<std::pair<std::string, uintptr_t>> snapshot() const;

private:
    std::unordered_map<std::string, PHLWINDOWREF> marks;
};

ServiceSlot<Marks>& marksSlot();
Marks& marksRegistry();

} // namespace KartaCore
