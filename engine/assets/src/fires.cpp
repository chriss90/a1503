// SPDX-License-Identifier: GPL-3.0-or-later
#include "fires.hpp"

#include "foot_routes.hpp"

#include <set>

namespace a1503::assets::detail {
namespace {

constexpr int kMinimumTownHouses = 8;
constexpr int kMaxSpreadGeneration = 2;
constexpr int kDispatchEvery = 4;
constexpr int kCrewDetour = 8;

struct FireBuilding {
    Footprint area;
    std::uint16_t id;
    int city;
    int reach;
    bool wooden;
    const AnlageInfo* info;
    int rotation;

    std::vector<WalkTile> access(const FootGround& ground) const { return foot_access(ground, area, info, rotation); }
};

using FireBuildings = std::map<WalkTile, FireBuilding>;

bool share_wall(const Footprint& a, const Footprint& b) {
    const bool same_rows = a.y < b.y + b.height && b.y < a.y + a.height;
    const bool same_columns = a.x < b.x + b.width && b.x < a.x + a.width;
    return (same_rows && (a.x + a.width == b.x || b.x + b.width == a.x)) ||
           (same_columns && (a.y + a.height == b.y || b.y + b.height == a.y));
}

std::uint32_t fire_rank(int x, int y, std::int64_t round) {
    auto value = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u ^
                 static_cast<std::uint32_t>(round) * 83492791u;
    value = (value ^ (value >> 16)) * 0x7feb352du;
    return value ^ (value >> 15);
}

void advance_crews(Island& island, const FootGround& ground, const FireBuildings& stations, StepReport& report) {
    for (auto it = island.fire_crews.begin(); it != island.fire_crews.end();) {
        auto& crew = it->second;
        const auto station = stations.find(it->first);
        const auto current = crew.route[crew.position];
        if (station == stations.end() || !ground.walkable(current)) {
            it = island.fire_crews.erase(it);
            continue;
        }

        crew.waiting = false;
        if (!island.fires.contains(crew.target)) crew.returning = true;
        if (crew.returning && crew.position == 0) {
            it = island.fire_crews.erase(it);
            continue;
        }
        const auto next = crew.returning ? crew.position - 1 : std::min(crew.position + 1, crew.route.size() - 1);
        if (next != crew.position && !ground.can_step(current, crew.route[next])) {
            if (crew.returning) {
                auto detour = find_foot_route(ground, station->second.access(ground), [&](WalkTile tile) {
                    return tile == current ? 2 : 0;
                }, station->second.reach + kCrewDetour);
                if (detour.empty()) crew.waiting = true;
                else {
                    crew.position = detour.size() - 1;
                    crew.route = std::move(detour);
                }
            } else {
                crew.returning = true;
            }
            ++it;
            continue;
        }
        crew.position = next;
        if (!crew.returning && crew.position + 1 == crew.route.size()) {
            auto fire = island.fires.find(crew.target);
            if (++fire->second.effort >= kFireCrewEffort) {
                island.fires.erase(fire);
                crew.returning = true;
                ++report.fires_extinguished;
            }
        }
        ++it;
    }
}

void dispatch_crews(Island& island, const FootGround& ground, const FireBuildings& houses, const FireBuildings& stations) {
    std::set<WalkTile> assigned;
    for (const auto& [station, crew] : island.fire_crews) {
        if (!crew.returning) assigned.insert(crew.target);
    }
    for (const auto& [site, station] : stations) {
        if (island.fire_crews.contains(site)) continue;
        std::map<WalkTile, WalkTile> destinations;
        for (const auto& [target, fire] : island.fires) {
            const auto& home = houses.at(target);
            if (home.city != station.city || assigned.contains(target) || !in_reach(station.area, station.reach, home.area)) continue;
            for (const auto tile : home.access(ground)) destinations.try_emplace(tile, target);
        }
        if (destinations.empty()) continue;
        auto route = find_foot_route(ground, station.access(ground), [&](WalkTile tile) {
            return destinations.contains(tile) ? 2 : 0;
        }, station.reach + kCrewDetour);
        if (route.empty()) continue;
        const auto target = destinations.at(route.back());
        assigned.insert(target);
        island.fire_crews.emplace(site, FireCrew{target, std::move(route)});
    }
}

void burn_houses(Island& island, FireBuildings& houses, int island_index, Economy& economy,
                 const World& world, StepReport& report) {
    std::map<WalkTile, int> spreading;
    for (auto it = island.fires.begin(); it != island.fires.end();) {
        auto& [tile, fire] = *it;
        const auto& home = houses.at(tile);
        const auto [x, y] = tile;
        const auto residents = economy.inhabitants.find({island_index, x, y, home.id});
        ++fire.age;
        if (fire.age % 10 == 0 && residents != economy.inhabitants.end()) {
            residents->second = std::max(0.0, residents->second - 1);
        }
        if (fire.age == kFireSpreadAge && fire.effort == 0 && fire.generation < kMaxSpreadGeneration) {
            for (const auto& [neighbour, other] : houses) {
                if (other.city != home.city || island.fires.contains(neighbour) || spreading.contains(neighbour) ||
                    !share_wall(home.area, other.area)) continue;
                spreading.emplace(neighbour, fire.generation + 1);
                break;
            }
        }
        if (fire.age < kFireBurnAge) {
            ++it;
            continue;
        }

        std::erase_if(island.buildings, [&](const auto& b) { return b.x == x && b.y == y && b.id == home.id; });
        auto& city = world.cities[static_cast<std::size_t>(home.city)];
        std::erase_if(city.buildings, [&](const auto& b) { return b.x == x && b.y == y && b.warehouse == 0; });
        if (residents != economy.inhabitants.end()) economy.inhabitants.erase(residents);
        houses.erase(tile);
        it = island.fires.erase(it);
        ++report.houses_burned;
    }
    for (const auto& [tile, generation] : spreading) {
        if (island.fires.emplace(tile, HouseFire{0, 0, generation}).second) ++report.fires_started;
    }
}

}  // namespace

void step_fires(Economy& economy, const World& world, const ObjectLookup& lookup, int player, StepReport& report) {
    const bool periodic = economy.seconds % kFireInterval == 0;
    const bool entrances = economy.economy_rules >= EconomyRules::BuildingEntrances;
    const bool ongoing = std::ranges::any_of(world.islands, [](const auto& island) { return !island.fires.empty(); });
    std::optional<std::pair<std::size_t, WalkTile>> ignition;
    std::uint32_t best = 0;
    for (std::size_t i = 0; i < world.islands.size(); ++i) {
        auto& island = world.islands[i];
        const bool may_ignite = periodic && !ongoing;
        if (!may_ignite && island.fires.empty() && island.fire_crews.empty()) continue;
        std::vector<int> cities;
        for (std::size_t c = 0; c < world.cities.size(); ++c) {
            const auto& city = world.cities[c];
            if (city.player == player && city.island == static_cast<int>(i)) cities.push_back(static_cast<int>(c));
        }
        FireBuildings houses, stations;
        std::map<int, int> house_count;
        for (const auto& b : island.buildings) {
            const auto* info = lookup(b.id);
            if (!info) continue;
            const auto kind = std::string_view(info->kind);
            const bool station = kind == "FEUERWEHR";
            const bool wooden = kind == "PIONIER" || kind == "SIEDLER";
            if (!station && !wooden && kind != "BUERGER" && kind != "KAUFLEUTE" && kind != "ARISTOKRATEN") continue;
            for (const int c : cities) {
                if (!world.cities[static_cast<std::size_t>(c)].owns(b.x, b.y)) continue;
                auto& buildings = station ? stations : houses;
                const FireBuilding building{footprint(*info, b.x, b.y, b.rotation), b.id, c, info->reach, wooden,
                                            entrances ? info : nullptr, b.rotation};
                if (buildings.try_emplace({b.x, b.y}, building).second && !station) ++house_count[c];
                break;
            }
        }
        std::erase_if(island.fires, [&](const auto& entry) { return !houses.contains(entry.first); });
        if (!island.fire_crews.empty() || (!stations.empty() && !island.fires.empty() && economy.seconds % kDispatchEvery == 0)) {
            const auto roads = transport_tiles(island, lookup);
            const auto ground = foot_ground(island, roads, lookup);
            advance_crews(island, ground, stations, report);
            if (economy.seconds % kDispatchEvery == 0) dispatch_crews(island, ground, houses, stations);
        }
        burn_houses(island, houses, static_cast<int>(i), economy, world, report);
        if (!may_ignite) continue;
        for (const auto& [tile, home] : houses) {
            if (!home.wooden || house_count[home.city] < kMinimumTownHouses) continue;
            const auto rank = fire_rank(island.x + tile.first, island.y + tile.second, economy.seconds / kFireInterval);
            if (!ignition || rank > best) {
                ignition = {i, tile};
                best = rank;
            }
        }
    }
    if (ignition) {
        const auto& [island, tile] = *ignition;
        if (world.islands[island].fires.try_emplace(tile).second) ++report.fires_started;
    }
}

}  // namespace a1503::assets::detail
