#pragma once

#include <hyprland/src/desktop/DesktopTypes.hpp>

namespace KartaCore::FocusPointerSync {
enum class Policy { Preserve, Navigation, NewWindow };
void initialize();
void shutdown();
void request(const PHLWINDOW& window, Policy policy);
void requestMonitor(const PHLMONITOR& monitor, Policy policy);
} // namespace KartaCore::FocusPointerSync
