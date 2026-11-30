// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "road_network.hpp"

#include <algorithm>
#include <optional>

namespace a1503::assets::detail {

using WalkTile = std::pair<int, int>;

struct FootGround {
    const Island& island;
    const RoadComponents& roads;
    std::vector<bool> blocked;

    std::size_t index(WalkTile tile) const {
        return static_cast<std::size_t>(tile.second) * static_cast<std::size_t>(island.width) +
               static_cast<std::size_t>(tile.first);
    }

    bool walkable(WalkTile tile) const {
        const auto [x, y] = tile;
        if (x < 0 || x >= island.width || y < 0 || y >= island.height) return false;
        const auto at = index(tile);
        return at < blocked.size() && !blocked[at] &&
               (island.heights[at] >= BridgeSpan::deck_height || roads.contains(tile));
    }

    bool can_step(WalkTile from, WalkTile to, std::size_t direction) const {
        if (!walkable(to)) return false;
        const auto a = roads.find(from), b = roads.find(to);
        return (a == roads.end() || (a->second.directions & (1 << direction))) &&
               (b == roads.end() || (b->second.directions & (1 << ((direction + 2) % 4))));
    }

    bool can_step(WalkTile from, WalkTile to) const {
        const WalkTile delta{to.first - from.first, to.second - from.second};
        const auto direction = std::ranges::find(kRoadDirections, delta);
        return direction != std::end(kRoadDirections) &&
               can_step(from, to, static_cast<std::size_t>(direction - std::begin(kRoadDirections)));
    }
};

inline FootGround foot_ground(const Island& island, const RoadComponents& roads, const ObjectLookup& lookup) {
    FootGround ground{island, roads, std::vector<bool>(island.heights.size())};
    for (const auto& b : island.buildings) {
        const auto* info = lookup(b.id);
        if (!info || roads.contains({b.x, b.y}) || info->kind.starts_with("ROHST") || info->kind == "ZIERDE") continue;
        const auto area = footprint(*info, b.x, b.y, b.rotation);
        for (int y = std::max(0, area.y); y < std::min(island.height, area.y + area.height); ++y) {
            for (int x = std::max(0, area.x); x < std::min(island.width, area.x + area.width); ++x) {
                const auto at = ground.index({x, y});
                if (at < ground.blocked.size()) ground.blocked[at] = true;
            }
        }
    }
    return ground;
}

inline std::vector<WalkTile> foot_access(const FootGround& ground, const Footprint& area,
                                        const AnlageInfo* object = nullptr, int rotation = 0) {
    std::vector<WalkTile> access;
    const auto add = [&](WalkTile tile) {
        if (ground.walkable(tile)) access.push_back(tile);
    };
    if (object && !object->exits.empty()) {
        for (const auto& raw : object->exits) {
            const auto exit = turn_exit(*object, raw, rotation);
            const WalkTile tile{area.x + exit.x + exit.dx, area.y + exit.y + exit.dy};
            const auto road = ground.roads.find(tile);
            if (road == ground.roads.end() || (road->second.directions & exit.inward_mask())) add(tile);
        }
        return access;
    }
    for (int x = area.x; x < area.x + area.width; ++x) {
        add({x, area.y - 1});
        add({x, area.y + area.height});
    }
    for (int y = area.y; y < area.y + area.height; ++y) {
        add({area.x - 1, y});
        add({area.x + area.width, y});
    }
    return access;
}

template <typename Priority>
std::vector<WalkTile> find_foot_route(const FootGround& ground, std::vector<WalkTile> queue, const Priority& priority,
                                     int max_steps = -1) {
    std::map<WalkTile, WalkTile> parent;
    for (const auto tile : queue) parent.emplace(tile, tile);
    std::optional<WalkTile> destination;
    int best = 0;
    std::size_t level_end = queue.size();
    int distance = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        if (i == level_end) {
            level_end = queue.size();
            ++distance;
        }
        const auto current = queue[i];
        const int score = priority(current);
        if (score > best) {
            destination = current;
            best = score;
            if (best == 2) break;
        }
        if (distance == max_steps) continue;
        for (std::size_t d = 0; d < std::size(kRoadDirections); ++d) {
            const auto [dx, dy] = kRoadDirections[d];
            const WalkTile next{current.first + dx, current.second + dy};
            if (ground.can_step(current, next, d) && parent.emplace(next, current).second) queue.push_back(next);
        }
    }
    if (!destination) return {};
    std::vector<WalkTile> route;
    for (auto at = *destination;; at = parent.at(at)) {
        route.push_back(at);
        if (parent.at(at) == at) break;
    }
    std::ranges::reverse(route);
    return route;
}

}  // namespace a1503::assets::detail
