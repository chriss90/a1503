// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/ambient.hpp"

#include "road_network.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>

namespace a1503::assets {
namespace {

using Tile = std::pair<int, int>;

std::uint32_t phase(int x, int y) {
    auto hash = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u;
    hash = (hash ^ (hash >> 13)) * 0x5bd1e995u;
    return hash ^ (hash >> 15);
}

void plan_walkers(const Island& island, const ObjectLookup& lookup, std::span<const City> cities, int island_index,
                  std::vector<AmbientActor>& actors) {
    std::vector<const City*> towns;
    for (const auto& city : cities) {
        if (city.island == island_index) towns.push_back(&city);
    }
    if (towns.empty()) return;
    const auto roads = detail::transport_tiles(island, lookup);
    constexpr std::uint16_t figures[] = {298, 299, 301, 302, 304};
    std::set<Tile> patches;
    for (auto seed = roads.begin(); seed != roads.end(); ++seed) {
        const auto [x, y] = seed->first;
        const Tile patch{x / 12, y / 12};
        if (patches.contains(patch) || std::ranges::none_of(towns, [&](const City* city) { return city->owns(x, y); })) continue;
        const auto offset = phase(island.x + x, island.y + y);
        AmbientActor walker{{{x, y, seed->second.height}}, figures[offset % std::size(figures)], 7, 540, 900, offset};
        auto tile = seed;
        while (walker.route.size() < 8) {
            auto best = roads.end();
            std::uint32_t score = 0;
            detail::visit_road_neighbours(roads, tile, [&](auto next) {
                const auto [nx, ny] = next->first;
                if (std::ranges::any_of(walker.route, [&](const AmbientTile& p) { return p.x == nx && p.y == ny; })) return;
                const auto rank = phase(island.x + nx, island.y + ny) ^ offset;
                if (best == roads.end() || rank > score) {
                    best = next;
                    score = rank;
                }
            });
            if (best == roads.end()) break;
            const auto [nx, ny] = best->first;
            walker.route.push_back({nx, ny, best->second.height});
            tile = best;
        }
        if (walker.route.size() < 3) continue;
        patches.insert(patch);
        actors.push_back(std::move(walker));
    }
}

struct Ground {
    const Island& island;
    std::vector<bool> occupied;

    std::size_t index(int x, int y) const { return static_cast<std::size_t>(y * island.width + x); }
    bool free(int x, int y) const {
        return x >= 0 && y >= 0 && x < island.width && y < island.height &&
               index(x, y) < occupied.size() && !occupied[index(x, y)];
    }

    void block(const std::vector<IslandObject>& objects, const ObjectLookup& lookup) {
        for (const auto& object : objects) {
            const auto* info = lookup(object.id);
            const auto area = info ? footprint(*info, object.x, object.y, object.rotation) : Footprint{object.x, object.y};
            for (int y = std::max(0, area.y); y < std::min(island.height, area.y + area.height); ++y) {
                for (int x = std::max(0, area.x); x < std::min(island.width, area.x + area.width); ++x) {
                    const auto cell = index(x, y);
                    if (cell < occupied.size()) occupied[cell] = true;
                }
            }
        }
    }
};

void plan_wildlife(const Ground& ground, std::vector<AmbientActor>& actors) {
    const auto& island = ground.island;
    constexpr std::uint16_t figures[] = {516, 514, 501, 502, 531, 507};
    if (island.climate < 0 || static_cast<std::size_t>(island.climate) >= std::size(figures)) return;
    const auto figure = figures[island.climate];
    std::set<Tile> patches;
    for (std::size_t index = 0; index < island.wildlife.size(); ++index) {
        const auto& marker = island.wildlife[index];
        const Tile patch{marker.x / 16, marker.y / 16};
        if (patches.contains(patch)) continue;
        const auto offset = phase(island.x + marker.x, island.y + marker.y);
        const Tile corners[] = {{marker.x - 1, marker.y - 1}, {marker.x, marker.y - 1}, {marker.x, marker.y}, {marker.x - 1, marker.y}};
        for (const auto& [x, y] : corners) {
            if (!ground.free(x, y) || island.height_at(x, y) < 48) continue;
            AmbientActor animal{{{x, y, island.height_at(x, y)}}, figure, 7, 1450, 3300, offset, AmbientKind::Wildlife};
            while (animal.route.size() < 4) {
                const auto p = animal.route.back();
                for (std::size_t i = 0; i < 4; ++i) {
                    const auto [dx, dy] = detail::kRoadDirections[(i + offset) % 4];
                    const int nx = p.x + dx, ny = p.y + dy;
                    if (!ground.free(nx, ny) || std::abs(nx - marker.x) > 3 || std::abs(ny - marker.y) > 3) continue;
                    const int height = island.height_at(nx, ny);
                    if (height < 48 || std::abs(height - p.height) > 8) continue;
                    if (std::ranges::any_of(animal.route, [&](const AmbientTile& t) { return t.x == nx && t.y == ny; })) continue;
                    animal.route.push_back({nx, ny, height});
                    break;
                }
                if (animal.route.back().x == p.x && animal.route.back().y == p.y) break;
            }
            if (animal.route.size() < 2) continue;
            animal.marker_index = index;
            actors.push_back(std::move(animal));
            patches.insert(patch);
            break;
        }
    }
}

void plan_whales(const Ground& ground, std::vector<AmbientActor>& actors) {
    const auto& island = ground.island;
    constexpr int radius = 12;
    for (std::size_t index = 0; index < island.whales.size(); ++index) {
        const auto& marker = island.whales[index];
        if (!(marker.x >= 0 && marker.x < static_cast<float>(island.width) &&
              marker.y >= 0 && marker.y < static_cast<float>(island.height))) continue;
        const Tile start{static_cast<int>(marker.x), static_cast<int>(marker.y)};
        const auto water = [&](Tile p) { return ground.free(p.first, p.second) && island.height_at(p.first, p.second) < 48; };
        if (!water(start)) continue;
        std::set<Tile> targets;
        for (const auto& offset : marker.offsets) {
            const Tile goal{start.first + offset.dx, start.second + offset.dy};
            if (goal != start && std::abs(offset.dx) <= radius && std::abs(offset.dy) <= radius && water(goal)) targets.insert(goal);
        }
        constexpr int local_radius = 2;
        const int limit = targets.empty() ? local_radius : radius;
        std::map<Tile, Tile> parent{{start, start}};
        std::deque<Tile> queue{start};
        std::vector<Tile> reached;
        std::optional<Tile> local_goal;
        while (!queue.empty()) {
            const auto p = queue.front();
            queue.pop_front();
            if (targets.erase(p)) {
                reached.push_back(p);
                if (targets.empty()) break;
            }
            if (p != start && std::abs(p.first - start.first) <= local_radius &&
                std::abs(p.second - start.second) <= local_radius) local_goal = p;
            for (const auto& [dx, dy] : detail::kRoadDirections) {
                const Tile q{p.first + dx, p.second + dy};
                if (std::abs(q.first - start.first) > limit || std::abs(q.second - start.second) > limit || !water(q)) continue;
                if (parent.emplace(q, p).second) queue.push_back(q);
            }
        }
        // Some records contain only the centre, or all their endpoints are cut off by land.
        if (reached.empty() && local_goal) reached.push_back(*local_goal);
        if (reached.empty()) continue;
        const auto route_to = [&](Tile goal) {
            std::vector<AmbientTile> route;
            for (Tile p = goal; p != start; p = parent.at(p)) route.push_back({p.first, p.second, 0});
            route.push_back({start.first, start.second, 0});
            std::ranges::reverse(route);
            return route;
        };
        AmbientActor whale{route_to(reached.back()), 1202, 0, 1100, 850,
                           phase(island.x + start.first, island.y + start.second), AmbientKind::Whale};
        reached.pop_back();
        for (const auto goal : reached) whale.alternate_routes.push_back(route_to(goal));
        whale.marker_index = index;
        actors.push_back(std::move(whale));
    }
}

}  // namespace

const char* ambient_kind_name(AmbientKind kind) {
    switch (kind) {
    case AmbientKind::Walker: return "Walkers";
    case AmbientKind::Wildlife: return "Wildlife";
    case AmbientKind::Whale: return "Whales";
    }
    return "";
}

std::vector<AmbientActor> plan_ambient(const Island& island, const ObjectLookup& lookup, std::span<const City> cities,
                                      int island_index) {
    std::vector<AmbientActor> actors;
    plan_walkers(island, lookup, cities, island_index, actors);
    if (island.wildlife.empty() && island.whales.empty()) return actors;
    Ground ground{island, std::vector<bool>(island.heights.size())};
    ground.block(island.buildings, lookup);
    plan_whales(ground, actors);
    ground.block(island.objects, lookup);
    plan_wildlife(ground, actors);
    return actors;
}

AmbientPose ambient_pose(const AmbientActor& actor, std::uint64_t elapsed_ms) {
    if (actor.route.empty()) return {0, 0, 0, 0, 1, actor.idle_action};
    if (actor.route.size() < 2 || actor.step_ms <= 0) {
        const auto& tile = actor.route.front();
        return {static_cast<float>(tile.x) + 0.5f, static_cast<float>(tile.y) + 0.5f, static_cast<float>(tile.height),
                0, 1, actor.idle_action};
    }
    const auto step = static_cast<std::uint64_t>(actor.step_ms);
    const auto rest = static_cast<std::uint64_t>(std::max(0, actor.rest_ms));
    const auto duration = [&](const auto& route) { return route.size() > 1 ? 2 * (step * (route.size() - 1) + rest) : 0; };
    const auto main_duration = duration(actor.route);
    auto period = main_duration;
    for (const auto& route : actor.alternate_routes) period += duration(route);
    auto t = (elapsed_ms % period + actor.phase_ms % period) % period;
    const auto* route = &actor.route;
    if (t >= main_duration) {
        t -= main_duration;
        for (const auto& option : actor.alternate_routes) {
            const auto length = duration(option);
            if (t < length) {
                route = &option;
                break;
            }
            t -= length;
        }
    }
    const auto segments = route->size() - 1;
    const auto travel = step * segments;
    const auto leg = travel + rest;
    const bool returning = t >= leg;
    const auto elapsed = t % leg;
    const auto segment = std::min(static_cast<std::size_t>(elapsed / step), segments - 1);
    const auto from = returning ? segments - segment : segment;
    const auto to = returning ? from - 1 : from + 1;
    const auto& a = (*route)[from];
    const auto& b = (*route)[to];
    const bool moving = elapsed < travel;
    const float fraction = moving ? static_cast<float>(elapsed % step) / static_cast<float>(step) : 1.0f;
    const int dx = b.x - a.x, dy = b.y - a.y;
    return {static_cast<float>(a.x) + 0.5f + static_cast<float>(dx) * fraction,
            static_cast<float>(a.y) + 0.5f + static_cast<float>(dy) * fraction,
            std::lerp(static_cast<float>(a.height), static_cast<float>(b.height), fraction),
            dx, dy, moving ? 4 : actor.idle_action};
}

}  // namespace a1503::assets
