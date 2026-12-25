/**
 * @file workspace_selector.h
 * @brief Shared conversion from workspace objects to Hyprland dispatcher args.
 */
#pragma once

#include <string>
#include <variant>

#include "hyprland_runtime.h"

namespace KartaCore {

inline std::string workspace_selector(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return {};

    if (!workspace->addressableName().empty())
        return workspace->addressableName();

    const auto id = workspace->id();
    if (const auto* numbered = std::get_if<Workspace::SWorkspaceNumberedID>(&id))
        return std::to_string(numbered->value);

    return {};
}

} // namespace KartaCore
