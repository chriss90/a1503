// SPDX-License-Identifier: GPL-3.0-or-later
// Choices shared by the two trade route editors (ship_route.cpp, ship_plan.cpp).
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace a1503::app {

inline std::vector<int> trade_wares(const std::vector<std::string>& types) {
    std::vector<int> result;
    for (std::size_t i = 0; i < types.size(); ++i) {
        if (types[i] != "UNUSED") result.push_back(static_cast<int>(i));
    }
    return result;
}

// The choice next to `selected`, going round; the first or last one if it is not among them.
inline int cycle_choice(const std::vector<int>& choices, int selected, int direction) {
    if (choices.empty()) return -1;
    const auto at = std::ranges::find(choices, selected);
    if (at == choices.end()) return direction < 0 ? choices.back() : choices.front();
    const auto count = static_cast<int>(choices.size());
    const int next = (static_cast<int>(at - choices.begin()) + direction + count) % count;
    return choices[static_cast<std::size_t>(next)];
}

}  // namespace a1503::app
