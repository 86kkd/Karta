#include "core.h"

#include <algorithm>

#include "core/window_key.h"
namespace KartaCore {

// Return null if target doesn't carry a window yet.
PHLWINDOW windowFromTarget(const SP<Layout::ITarget>& target) {
    return target ? target->window() : nullptr;
}

// Keyboard commands must follow focus even when pointer warping is disabled.
PHLMONITOR monitorForKeyboardAction() {
    return KartaCore::HyprlandRuntime::monitorForKeyboardAction();
}

// Drop all marks to avoid stale references after disable/reset.
void Marks::reset() {
    marks.clear();
}

// Add or replace bookmark name with the provided window.
void Marks::add(const PHLWINDOW& window, const std::string &name) {
    if (!window || name.empty())
        return;

    marks.insert_or_assign(name, window);
}

// Delete bookmark by name only.
void Marks::del(const std::string &name) {
    if (name.empty())
        return;

    marks.erase(name);
}

// Remove every mark that points at the closed/unmanaged window, pruning
// expired weak references along the way.
void Marks::remove(const PHLWINDOW& window) {
    if (!window)
        return;

    for (auto it = marks.begin(); it != marks.end();) {
        const auto locked = it->second.lock();
        if (!locked || locked == window)
            it = marks.erase(it);
        else
            ++it;
    }
}

// Resolve bookmark name to a live window handle.
PHLWINDOW Marks::visit(const std::string &name) {
    if (name.empty())
        return nullptr;

    const auto mark = marks.find(name);
    if (mark == marks.end())
        return nullptr;

    auto window = mark->second.lock();
    if (!window) {
        marks.erase(mark);
        return nullptr;
    }
    return window;
}

std::vector<std::pair<std::string, uintptr_t>> Marks::snapshot() const {
    std::vector<std::pair<std::string, uintptr_t>> entries;
    entries.reserve(marks.size());
    for (const auto &[name, windowRef] : marks) {
        if (const auto window = windowRef.lock())
            entries.emplace_back(name, KartaCore::window_key(window));
    }
    std::sort(entries.begin(), entries.end(), [](const auto &lhs, const auto &rhs) {
        return lhs.first < rhs.first;
    });
    return entries;
}

ServiceSlot<Marks>& marksSlot() {
    static ServiceSlot<Marks> slot;
    return slot;
}

Marks& marksRegistry() {
    return marksSlot().get();
}

} // namespace KartaCore
