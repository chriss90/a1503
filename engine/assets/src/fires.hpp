// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "a1503/assets/economy.hpp"

namespace a1503::assets::detail {

void step_fires(Economy& economy, const World& world, const ObjectLookup& lookup, int player, StepReport& report);

}  // namespace a1503::assets::detail
