// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "a1503/assets/construction.hpp"

#include <map>
#include <utility>

namespace a1503::assets::detail {

struct TransportTile {
    int directions;
    int height;
    int component = 0;
};

using RoadComponents = std::map<std::pair<int, int>, TransportTile>;
inline constexpr std::pair<int, int> kRoadDirections[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

template <typename Tiles, typename Iterator, typename Visit>
void visit_road_neighbours(Tiles& tiles, Iterator tile, const Visit& visit) {
    const auto [x, y] = tile->first;
    for (int direction = 0; direction < 4; ++direction) {
        if (!(tile->second.directions & (1 << direction))) continue;
        const auto [dx, dy] = kRoadDirections[direction];
        const auto next = tiles.find({x + dx, y + dy});
        if (next != tiles.end() && (next->second.directions & (1 << ((direction + 2) % 4)))) visit(next);
    }
}

inline RoadComponents transport_tiles(const Island& island, const ObjectLookup& lookup) {
    RoadComponents tiles;
    for (const auto& b : island.buildings) {
        const auto* info = lookup(b.id);
        if (!info) continue;
        if (const int directions = transport_directions(*info, b.rotation)) {
            tiles.try_emplace({b.x, b.y}, TransportTile{directions, b.height});
        }
    }
    return tiles;
}

}  // namespace a1503::assets::detail
