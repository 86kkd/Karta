#pragma once

#include <cmath>

#include "core/linked_list.h"

namespace KartaCore {

// Scale every node in an inclusive range so the combined span matches targetSpan.
template <typename T, typename GetSpanFn, typename SetSpanFn>
bool scale_range_to_span(ListNode<T> *from,
                         ListNode<T> *to,
                         double targetSpan,
                         GetSpanFn &&getSpan,
                         SetSpanFn &&setSpan) {
    if (!from || !to || !std::isfinite(targetSpan) || targetSpan <= 0.0)
        return false;

    double totalSpan = 0.0;
    bool reachedTo = false;
    for (auto *node = from; node != nullptr; node = node->next()) {
        const double span = getSpan(node);
        if (!std::isfinite(span) || span < 0.0)
            return false;
        totalSpan += span;
        if (node == to) {
            reachedTo = true;
            break;
        }
    }

    if (!reachedTo || !std::isfinite(totalSpan) || totalSpan <= 0.0)
        return false;

    const double scale = targetSpan / totalSpan;
    if (!std::isfinite(scale) || scale <= 0.0)
        return false;

    for (auto *node = from; node != nullptr; node = node->next()) {
        setSpan(node, getSpan(node) * scale);
        if (node == to)
            break;
    }

    return true;
}

} // namespace KartaCore
