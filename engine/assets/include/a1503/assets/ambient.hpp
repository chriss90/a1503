// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "a1503/assets/construction.hpp"
#include "a1503/assets/scenario_file.hpp"

#include <span>

namespace a1503::assets {

struct AmbientTile {
    int x, y, height;   // local fields, HEIGHT units
};

struct AmbientActor {
    std::vector<AmbientTile> route;
    std::uint16_t figure = 0;
    int idle_action = 0;
    int step_ms = 1000;
    int rest_ms = 0;
    std::uint32_t phase_ms = 0;
};

struct AmbientPose {
    float x, y, height; // island-local fields, HEIGHT units
    int dx, dy;         // heading in world axes
    int action;
};

std::vector<AmbientActor> plan_ambient(const Island& island, const ObjectLookup& lookup, std::span<const City> cities,
                                      int island_index);
// Sampling requires a route of at least two tiles and a positive step duration.
AmbientPose ambient_pose(const AmbientActor& actor, std::uint64_t elapsed_ms);

}  // namespace a1503::assets
