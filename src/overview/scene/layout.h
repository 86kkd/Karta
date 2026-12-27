/**
 * @file overview/scene/layout.h
 * @brief Pure projection helpers for overview scene construction.
 */
#pragma once

#include <span>
#include <vector>

#include "core/types.h"

namespace Overview {

KartaCore::Box              localizeGlobalBox(const KartaCore::Box& box, double originX, double originY);
std::vector<KartaCore::Box> projectBoxesToContent(std::span<const KartaCore::Box> sourceBoxes,
                                                     const KartaCore::Box& contentBox);
std::vector<KartaCore::Box> projectGlobalBoxesToContent(std::span<const KartaCore::Box> sourceBoxes,
                                                           const KartaCore::Box& contentBox,
                                                           double originX,
                                                           double originY);

} // namespace Overview
