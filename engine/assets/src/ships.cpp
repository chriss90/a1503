// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/ships.hpp"
#include "a1503/assets/economy.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>
#include <queue>

namespace a1503::assets {

namespace {

constexpr int kLand = 48;     // HEIGHT of ordinary land: never water from there up
constexpr int kShallow = 16;  // below this HEIGHT a field is water whatever its texture
constexpr int kMoored = 2;    // a ship this close to water (on a beach) may still set out

// Felder.tex textures drawn as water: those whose fields lie mostly at HEIGHT 0..8 on all the
// islands of the installation (0 is the open sea). Beaches lie at 16..47 too, but with sand textures.
bool water_texture(int texture) {
    switch (texture) {
    case 0: case 22: case 23: case 24: case 26: case 29: case 32: case 33: case 36: case 37: case 38:
    case 39: case 40: case 42: case 52: case 53: case 54: case 55: case 56: case 57: case 58: case 59:
    case 60: case 61: case 62: case 70: case 100: case 101: case 114:
        return true;
    default:
        return false;
    }
}
bool is_water_on_island(const Island& island, int x, int y) {
    const int height = island.height_at(x, y);
    if (height < kShallow) return true;
    if (height >= kLand) return false;
    return island.gfx.size() == island.heights.size() && water_texture(island.gfx_at(x, y) >> 8);
}

constexpr int kSurveyRange = 12;
constexpr int kOutsideSurvey = kSurveyRange*kSurveyRange + 1;

int survey_distance_squared(const Island& island, int ship_x, int ship_y, int best) {
    if (island.width <= 0 || island.height <= 0 ||
        island.heights.size() < static_cast<std::size_t>(island.width)*static_cast<std::size_t>(island.height)) return best;
    const int x = ship_x - island.x, y = ship_y - island.y;
    const int left = std::max(0, x - kSurveyRange), right = std::min(island.width - 1, x + kSurveyRange);
    const int top = std::max(0, y - kSurveyRange), bottom = std::min(island.height - 1, y + kSurveyRange);
    if (left > right || top > bottom) return best;
    for (int fy = top; fy <= bottom; ++fy) {
        for (int fx = left; fx <= right; ++fx) {
            const int dx = fx - x, dy = fy - y;
            const int squared = dx*dx + dy*dy;
            if (squared < best && !is_water_on_island(island, fx, fy)) best = squared;
        }
    }
    return best;
}

constexpr int kMargin = 96;  // fields around start and target the search may go

}  // namespace

bool is_water(const World& world, int x, int y) {
    if (x < 0 || y < 0) return false;
    if (world.width > 0 && (x >= world.width || y >= world.height)) return false;
    for (const auto& island : world.islands) {
        const int fx = x - island.x;
        const int fy = y - island.y;
        if (fx >= 0 && fy >= 0 && fx < island.width && fy < island.height) {
            if (island.heights.size() < static_cast<std::size_t>(island.width * island.height)) return false;
            return is_water_on_island(island, fx, fy);
        }
    }
    return true;
}

namespace {

using Cell = std::pair<int, int>;

std::vector<Waypoint> route_to(const World& world, float from_x, float from_y, float to_x, float to_y,
                               const std::vector<Cell>* berths = nullptr) {
    int sx = static_cast<int>(std::floor(from_x)), sy = static_cast<int>(std::floor(from_y));
    int moored_x = sx, moored_y = sy;
    int tx = static_cast<int>(std::floor(to_x)), ty = static_cast<int>(std::floor(to_y));
    int left = tx, right = tx, top = ty, bottom = ty;
    if (berths) {
        if (berths->empty()) return {};
        left = right = berths->front().first;
        top = bottom = berths->front().second;
        for (const auto& [x, y] : *berths) {
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
    }
    // The box searched.
    int x0 = std::min(sx, left) - kMargin, y0 = std::min(sy, top) - kMargin;
    int x1 = std::max(sx, right) + kMargin, y1 = std::max(sy, bottom) + kMargin;
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    if (world.width > 0) {
        x1 = std::min(world.width - 1, x1);
        y1 = std::min(world.height - 1, y1);
    }
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (w <= 0 || h <= 0) return {};
    std::vector<std::uint8_t> water(static_cast<std::size_t>(w * h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) water[static_cast<std::size_t>(y * w + x)] = is_water(world, x0 + x, y0 + y) ? 1 : 0;
    }
    const auto wet = [&](int x, int y) { return x >= x0 && y >= y0 && x <= x1 && y <= y1 && water[static_cast<std::size_t>((y - y0) * w + (x - x0))]; };
    const auto index = [&](int x, int y) { return static_cast<std::size_t>((y - y0) * w + (x - x0)); };
    // A target on land: the nearest water to it.
    if (berths) {
        for (const auto& [x, y] : *berths) {
            if (wet(x, y)) water[index(x, y)] = 2;
        }
    } else if (!wet(tx, ty)) {
        int best = -1;
        for (int r = 1; r <= 12 && best < 0; ++r) {
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r || !wet(tx + dx, ty + dy)) continue;
                    const int d = dx * dx + dy * dy;
                    if (best < 0 || d < best) {
                        best = d;
                        to_x = static_cast<float>(tx + dx) + 0.5f;
                        to_y = static_cast<float>(ty + dy) + 0.5f;
                    }
                }
            }
        }
        if (best < 0) return {};
        tx = static_cast<int>(std::floor(to_x));
        ty = static_cast<int>(std::floor(to_y));
        left = right = tx;
        top = bottom = ty;
    }
    if (!wet(sx, sy)) {
        // A ship lying on a beach sets out to the nearest water next to it.
        int best = -1;
        for (int dy = -kMoored; dy <= kMoored; ++dy) {
            for (int dx = -kMoored; dx <= kMoored; ++dx) {
                if (!wet(sx + dx, sy + dy)) continue;
                const int d = dx * dx + dy * dy;
                if (best < 0 || d < best) {
                    best = d;
                    moored_x = sx + dx;
                    moored_y = sy + dy;
                }
            }
        }
        if (best < 0) return {};
        sx = moored_x;
        sy = moored_y;
    }
    // A* over the fields, 8 neighbours, no corner of land cut.
    std::vector<float> cost(static_cast<std::size_t>(w * h), 1e30f);
    std::vector<std::int32_t> from(static_cast<std::size_t>(w * h), -1);
    const auto guess = [&](int x, int y) {
        // Distance to the bounding rectangle is a lower bound for every potential berth.
        const float dx = static_cast<float>(std::max({left - x, x - right, 0}));
        const float dy = static_cast<float>(std::max({top - y, y - bottom, 0}));
        return std::max(dx, dy) + (std::numbers::sqrt2_v<float> - 1) * std::min(dx, dy);
    };
    using Open = std::pair<float, std::int32_t>;
    std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
    cost[index(sx, sy)] = 0;
    open.push({guess(sx, sy), static_cast<std::int32_t>(index(sx, sy))});
    bool found = false;
    while (!open.empty()) {
        const auto [f, at] = open.top();
        open.pop();
        const int x = x0 + at % w, y = y0 + at / w;
        if (f - guess(x, y) > cost[static_cast<std::size_t>(at)] + 1e-3f) continue;  // an old entry
        if (berths ? water[static_cast<std::size_t>(at)] == 2 : x == tx && y == ty) {
            if (berths) {
                tx = x;
                ty = y;
                to_x = static_cast<float>(x) + 0.5f;
                to_y = static_cast<float>(y) + 0.5f;
            }
            found = true;
            break;
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if ((!dx && !dy) || !wet(x + dx, y + dy)) continue;
                if (dx && dy && (!wet(x + dx, y) || !wet(x, y + dy))) continue;
                const float step = dx && dy ? std::numbers::sqrt2_v<float> : 1.0f;
                const auto next = index(x + dx, y + dy);
                if (cost[static_cast<std::size_t>(at)] + step < cost[next]) {
                    cost[next] = cost[static_cast<std::size_t>(at)] + step;
                    from[next] = at;
                    open.push({cost[next] + guess(x + dx, y + dy), static_cast<std::int32_t>(next)});
                }
            }
        }
    }
    if (!found) return {};
    if (berths && sx == tx && sy == ty) return {{to_x, to_y}};
    std::vector<Waypoint> fields;
    for (auto at = static_cast<std::int32_t>(index(tx, ty)); at >= 0; at = from[static_cast<std::size_t>(at)]) {
        fields.push_back(Waypoint{static_cast<float>(x0 + at % w) + 0.5f, static_cast<float>(y0 + at / w) + 0.5f});
    }
    std::reverse(fields.begin(), fields.end());
    if (static_cast<int>(std::floor(from_x)) == sx && static_cast<int>(std::floor(from_y)) == sy) {
        fields.front() = Waypoint{from_x, from_y};
    } else {
        fields.insert(fields.begin(), Waypoint{from_x, from_y});  // off the beach first
    }
    fields.back() = Waypoint{to_x, to_y};
    // Straightened: from each point straight to the farthest one the water allows.
    const auto clear = [&](Waypoint a, Waypoint b) {
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        const int n = std::max(1, static_cast<int>(len * 4));
        for (int k = 0; k <= n; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(n);
            if (!wet(static_cast<int>(std::floor(a.x + (b.x - a.x) * t)), static_cast<int>(std::floor(a.y + (b.y - a.y) * t)))) return false;
        }
        return true;
    };
    std::vector<Waypoint> route;
    std::size_t at = 0;
    while (at + 1 < fields.size()) {
        std::size_t far = at + 1;
        for (std::size_t k = fields.size() - 1; k > at + 1; --k) {
            if (clear(fields[at], fields[k])) {
                far = k;
                break;
            }
        }
        route.push_back(fields[far]);
        at = far;
    }
    return route;
}

}  // namespace

std::vector<Waypoint> find_route(const World& world, float from_x, float from_y, float to_x, float to_y) {
    return route_to(world, from_x, from_y, to_x, to_y);
}

int ship_direction(float dx, float dy) {
    const float sx = dy - dx;          // the unturned view: world x to the lower left, y to the lower right
    const float sy = (dx + dy) * 0.5f;  // fields are twice as wide as high
    const float turns = std::atan2(sy, sx) / (2 * std::numbers::pi_v<float>);
    return ((static_cast<int>(std::lround(turns * 16)) + 2) % 16 + 16) % 16;
}

float cargo_speed_factor(const Unit& ship) {
    const int capacity = ship_capacity(ship);
    if (capacity <= 0) return 1;
    long long tons = 0;
    for (const auto& hold : ship.cargo) tons += std::max(0, hold.tons);
    return 1 - kFullCargoSlowdown * std::min(1.0f, static_cast<float>(tons) / static_cast<float>(capacity));
}

float ship_speed(const World& world, const Unit& ship) {
    if (!world.economy || world.economy->economy_rules < EconomyRules::ShipSpeeds) return kShipSpeed;
    const float empty = ship.speed > 0 ? kShipSpeed * ship.speed : kShipSpeed;
    return empty * cargo_speed_factor(ship);
}

int sail(const World& world, float seconds) {
    if (!world.units) return 0;
    int arrived = 0;
    for (auto& unit : *world.units) {
        float left = ship_speed(world, unit) * seconds;
        while (left > 0 && !unit.route.empty()) {
            const Waypoint next = unit.route.front();
            const float dx = next.x - unit.x, dy = next.y - unit.y;
            const float d = std::hypot(dx, dy);
            if (d > 1e-4f) unit.direction = ship_direction(dx, dy);
            if (d <= left) {
                unit.x = next.x;
                unit.y = next.y;
                left -= d;
                unit.route.erase(unit.route.begin());
                if (unit.route.empty()) ++arrived;
            } else {
                unit.x += dx / d * left;
                unit.y += dy / d * left;
                left = 0;
            }
        }
    }
    return arrived;
}

void survey_islands(const World& world, int player) {
    if (!world.units || player < 0 || player >= 16) return;
    const auto flag = static_cast<std::uint16_t>(1u << player);
    for (const auto& ship : *world.units) {
        if (ship.kind != UnitKind::Ship || ship.player != player) continue;
        const int x = static_cast<int>(std::floor(ship.x)), y = static_cast<int>(std::floor(ship.y));
        for (auto& island : world.islands) {
            if (!island.surveyed_by(player) && survey_distance_squared(island, x, y, kOutsideSurvey) < kOutsideSurvey) {
                island.surveyed_players |= flag;
            }
        }
    }
}

int nearest_survey_island(const World& world, const Unit& ship) {
    if (ship.kind != UnitKind::Ship) return -1;
    const int x = static_cast<int>(std::floor(ship.x)), y = static_cast<int>(std::floor(ship.y));
    int best = kOutsideSurvey;
    int nearest = -1;
    for (std::size_t i = 0; i < world.islands.size(); ++i) {
        const int squared = survey_distance_squared(world.islands[i], x, y, best);
        if (squared < best) {
            best = squared;
            nearest = static_cast<int>(i);
        }
    }
    return nearest;
}

namespace {

Unit* owned_ship(const World& world, int unit) {
    if (!world.units || unit < 0 || static_cast<std::size_t>(unit) >= world.units->size()) return nullptr;
    auto& ship = (*world.units)[static_cast<std::size_t>(unit)];
    const int human = human_player(world.players);
    return ship.kind == UnitKind::Ship && human >= 0 && ship.player == world.players[static_cast<std::size_t>(human)].number
        ? &ship : nullptr;
}

template<class Predicate>
bool any_warehouse(const World& world, const ObjectLookup& lookup, int c, int owner, Predicate match) {
    if (c < 0 || static_cast<std::size_t>(c) >= world.cities.size()) return false;
    const auto& city = world.cities[static_cast<std::size_t>(c)];
    if (city.player != owner || city.island < 0 || static_cast<std::size_t>(city.island) >= world.islands.size()) return false;
    for (const auto& b : world.islands[static_cast<std::size_t>(city.island)].buildings) {
        const auto* info = lookup(b.id);
        if (info && info->kind == "KONTOR" && city.owns(b.x, b.y) && match(city.island, footprint(*info, b.x, b.y, b.rotation))) {
            return true;
        }
    }
    return false;
}

std::vector<Footprint> warehouses(const World& world, const ObjectLookup& lookup, int c, int owner) {
    std::vector<Footprint> result;
    any_warehouse(world, lookup, c, owner, [&](int, const Footprint& f) {
        result.push_back(f);
        return false;
    });
    return result;
}

bool in_dock_range(const World& world, const ObjectLookup& lookup, int c, int owner, Waypoint point) {
    Unit at;
    at.x = point.x;
    at.y = point.y;
    return any_warehouse(world, lookup, c, owner, [&](int island, const Footprint& f) {
        return distance_to(world, at, island, f) <= kDockDistance;
    });
}

std::vector<Cell> berth_fields(const World& world, int island_index, const std::vector<Footprint>& docks) {
    std::vector<Cell> result;
    const auto& island = world.islands[static_cast<std::size_t>(island_index)];
    const int r = static_cast<int>(kDockDistance);
    for (const auto& f : docks) {
        Unit at;
        for (int y = island.y + f.y - r; y < island.y + f.y + f.height + r; ++y) {
            for (int x = island.x + f.x - r; x < island.x + f.x + f.width + r; ++x) {
                at.x = static_cast<float>(x) + 0.5f;
                at.y = static_cast<float>(y) + 0.5f;
                if (is_water(world, x, y) && distance_to(world, at, island_index, f) <= kDockDistance) result.emplace_back(x, y);
            }
        }
    }
    return result;
}

int load_from_stock(Unit& ship, std::vector<int>& stock, int ware, int tons) {
    if (static_cast<std::size_t>(ware) >= stock.size()) return 0;
    int left = std::min(tons, stock[static_cast<std::size_t>(ware)]);
    int moved = 0;
    for (auto& hold : ship.cargo) {
        if (hold.ware != ware || left <= 0) continue;
        const int put = std::min(left, kHoldTons - hold.tons);
        hold.tons += put;
        left -= put;
        moved += put;
    }
    while (left > 0 && static_cast<int>(ship.cargo.size()) < ship.holds) {
        const int put = std::min(left, kHoldTons);
        ship.cargo.push_back(Unit::Hold{ware, put});
        left -= put;
        moved += put;
    }
    stock[static_cast<std::size_t>(ware)] -= moved;
    return moved;
}

int unload_to_stock(Unit& ship, std::vector<int>& stock, int ware, int tons) {
    int left = tons;
    int moved = 0;
    // From the last holds of the ware first.
    for (auto it = ship.cargo.rbegin(); it != ship.cargo.rend() && left > 0; ++it) {
        if (it->ware != ware) continue;
        const int take = std::min(left, it->tons);
        it->tons -= take;
        left -= take;
        moved += take;
    }
    std::erase_if(ship.cargo, [](const Unit::Hold& h) { return h.tons <= 0; });
    if (stock.size() <= static_cast<std::size_t>(ware)) stock.resize(static_cast<std::size_t>(ware) + 1, 0);
    stock[static_cast<std::size_t>(ware)] += moved;
    return moved;
}

}  // namespace

int docked_city(const World& world, const ObjectLookup& lookup, int unit) {
    const auto* ship = owned_ship(world, unit);
    if (!ship || !ship->route.empty()) return -1;
    for (std::size_t c = 0; c < world.cities.size(); ++c) {
        if (in_dock_range(world, lookup, static_cast<int>(c), ship->player, {ship->x, ship->y})) return static_cast<int>(c);
    }
    return -1;
}

int load(const World& world, const ObjectLookup& lookup, int unit, int ware, int tons) {
    const int c = docked_city(world, lookup, unit);
    if (c < 0 || ware < 0 || tons <= 0) return 0;
    auto& ship = (*world.units)[static_cast<std::size_t>(unit)];
    if (ship.trade && ship.trade->in_transit > 0) return 0;
    return load_from_stock(ship, world.cities[static_cast<std::size_t>(c)].stock, ware, tons);
}

int unload(const World& world, const ObjectLookup& lookup, int unit, int ware, int tons) {
    const int c = docked_city(world, lookup, unit);
    if (c < 0 || ware < 0 || tons <= 0) return 0;
    auto& ship = (*world.units)[static_cast<std::size_t>(unit)];
    if (ship.trade && ship.trade->in_transit > 0) return 0;
    return unload_to_stock(ship, world.cities[static_cast<std::size_t>(c)].stock, ware, tons);
}

std::vector<int> trade_ports(const World& world, const ObjectLookup& lookup) {
    const int human = human_player(world.players);
    if (human < 0) return {};
    const int owner = world.players[static_cast<std::size_t>(human)].number;
    std::vector<int> ports;
    for (std::size_t c = 0; c < world.cities.size(); ++c) {
        if (any_warehouse(world, lookup, static_cast<int>(c), owner, [](int, const Footprint&) { return true; })) {
            ports.push_back(static_cast<int>(c));
        }
    }
    return ports;
}

int ship_capacity(const Unit& ship) {
    return std::clamp(ship.holds, 0, std::numeric_limits<int>::max()/kHoldTons)*kHoldTons;
}

int ship_cargo_room(const Unit& ship, int ware) {
    if (ware < 0) return 0;
    long long room = std::max(0LL, static_cast<long long>(ship.holds) - static_cast<long long>(ship.cargo.size()))*kHoldTons;
    for (const auto& hold : ship.cargo) {
        if (hold.ware == ware) room += std::clamp(kHoldTons - hold.tons, 0, kHoldTons);
    }
    return static_cast<int>(std::min(room, static_cast<long long>(std::numeric_limits<int>::max())));
}

namespace {
int travel_seconds(float from_x, float from_y, const std::vector<Waypoint>& route, float speed) {
    double distance = 0, x = from_x, y = from_y;
    for (const auto& point : route) {
        distance += std::hypot(static_cast<double>(point.x) - x, static_cast<double>(point.y) - y);
        x = point.x; y = point.y;
    }
    if (!std::isfinite(distance)) return -1;
    return static_cast<int>(std::min(std::ceil(distance/speed), static_cast<double>(std::numeric_limits<int>::max())));
}

} // namespace

int ship_travel_seconds(const Unit& ship, float speed) { return travel_seconds(ship.x, ship.y, ship.route, speed); }

std::optional<ShipTradeStatus> ship_trade_status(const World& world, const ObjectLookup& lookup, int unit) {
    const auto* ship = owned_ship(world, unit);
    if (!ship || !ship->trade) return std::nullopt;
    ShipTradeStatus status;
    const auto& run = *ship->trade;
    const auto& order = run.order;
    status.seconds_left = travel_seconds(ship->x, ship->y, run.paused || run.pause_requested ? run.resume_route : ship->route,
                                         ship_speed(world, *ship));
    if (run.plan) {
        const auto& plan = *run.plan;
        for (std::size_t i = 0; i < plan.plan.size(); ++i) {
            if (!in_dock_range(world, lookup, plan.plan[i].city, ship->player, plan.berths[i])) ++status.missing_berths;
        }
        status.source_available = status.destination_available = status.missing_berths == 0;
        status.phase = run.paused ? ShipTradePhase::Paused : run.pause_requested ? ShipTradePhase::Pausing :
            ship->route.empty() ? ShipTradePhase::AtStop : ShipTradePhase::ToStop;
        status.attention = status.missing_berths > 0 || run.failed_pickups >= 3;
        return status;
    }
    if (ship->holds <= 0 || order.source < 0 || order.destination < 0 || order.source == order.destination ||
        static_cast<std::size_t>(order.source) >= world.cities.size() ||
        static_cast<std::size_t>(order.destination) >= world.cities.size() || order.ware < 0 ||
        static_cast<std::size_t>(order.ware) >= world.ware_types.size() ||
        world.ware_types[static_cast<std::size_t>(order.ware)] == "UNUSED" || order.tons <= 0) return status;
    status.source_available = in_dock_range(world, lookup, order.source, ship->player, run.pickup);
    status.destination_available = in_dock_range(world, lookup, order.destination, ship->player, run.dropoff);
    const auto stock = [&](int city) {
        const auto& stored = world.cities[static_cast<std::size_t>(city)].stock;
        return static_cast<std::size_t>(order.ware) < stored.size() ? std::max(0, stored[static_cast<std::size_t>(order.ware)]) : 0;
    };
    status.source_stock = stock(order.source);
    status.destination_stock = stock(order.destination);
    status.cargo_room = ship_cargo_room(*ship, order.ware);
    status.loadable_now = std::min({order.tons, status.source_stock, status.cargo_room});
    if (run.paused) status.phase = ShipTradePhase::Paused;
    else if (run.pause_requested) status.phase = ShipTradePhase::Pausing;
    else if (!ship->route.empty()) status.phase = run.in_transit > 0 ? ShipTradePhase::Delivering :
        run.outbound_leg ? ShipTradePhase::EmptyToDestination : ShipTradePhase::ToSource;
    else if (run.in_transit > 0 && status.destination_available) status.phase = ShipTradePhase::ReadyToUnload;
    else if (!status.source_available && !status.destination_available) status.phase = ShipTradePhase::MissingBoth;
    else if (!status.destination_available) status.phase = ShipTradePhase::MissingDestination;
    else if (!status.source_available) status.phase = ShipTradePhase::MissingSource;
    else if (Waypoint{ship->x, ship->y} == run.dropoff) status.phase = ShipTradePhase::Returning;
    else if (status.source_stock == 0) status.phase = ShipTradePhase::WaitingForGoods;
    else if (status.cargo_room == 0) status.phase = ShipTradePhase::NoCargoRoom;
    else status.phase = ShipTradePhase::ReadyToLoad;
    status.attention = !status.source_available || !status.destination_available || run.failed_pickups >= 3 ||
        status.phase == ShipTradePhase::WaitingForGoods || status.phase == ShipTradePhase::NoCargoRoom;
    return status;
}

bool ship_trade_berth(const World& world, const ObjectLookup& lookup, int unit, int stop) {
    const auto* ship = owned_ship(world, unit);
    if (!ship || !ship->trade || !ship->trade->plan || stop < 0) return false;
    const auto& plan = *ship->trade->plan;
    const auto at = static_cast<std::size_t>(stop);
    return at < plan.plan.size() && in_dock_range(world, lookup, plan.plan[at].city, ship->player, plan.berths[at]);
}

const char* ship_trade_phase_name(ShipTradePhase phase) {
    switch (phase) {
    case ShipTradePhase::ToSource: return "Sailing to load";
    case ShipTradePhase::Delivering: return "Delivering cargo";
    case ShipTradePhase::ReadyToUnload: return "Ready to unload";
    case ShipTradePhase::Returning: return "Returning to load";
    case ShipTradePhase::ReadyToLoad: return "Ready to load";
    case ShipTradePhase::WaitingForGoods: return "Waiting for goods";
    case ShipTradePhase::NoCargoRoom: return "No room for this ware";
    case ShipTradePhase::MissingSource: return "Source berth unavailable";
    case ShipTradePhase::MissingDestination: return "Destination berth unavailable";
    case ShipTradePhase::MissingBoth: return "Both berths unavailable";
    case ShipTradePhase::InvalidOrder: return "Invalid trade order";
    case ShipTradePhase::EmptyToDestination: return "Sailing without shipment";
    case ShipTradePhase::Pausing: return "Pausing at next waypoint";
    case ShipTradePhase::Paused: return "Trade route paused";
    case ShipTradePhase::ToStop: return "Sailing to next port";
    case ShipTradePhase::AtStop: return "At a port";
    }
    return "Invalid trade order";
}

TradeRouteResult start_trade_route(const World& world, const ObjectLookup& lookup, int unit, ShipTradeOrder order) {
    auto* ship = owned_ship(world, unit);
    if (!ship || ship->trade || ship->holds <= 0 || order.source == order.destination || order.tons < 1 || order.tons > (world.economy && world.economy->economy_rules < EconomyRules::ShipCapacity
            ? kHoldTons : ship_capacity(*ship)) ||
        order.ware < 0 || static_cast<std::size_t>(order.ware) >= world.ware_types.size() ||
        world.ware_types[static_cast<std::size_t>(order.ware)] == "UNUSED") return TradeRouteResult::InvalidOrder;
    const auto source_docks = warehouses(world, lookup, order.source, ship->player);
    const auto destination_docks = warehouses(world, lookup, order.destination, ship->player);
    if (source_docks.empty() || destination_docks.empty()) return TradeRouteResult::MissingWarehouse;
    const auto pickup_fields = berth_fields(world, world.cities[static_cast<std::size_t>(order.source)].island, source_docks);
    auto first_leg = route_to(world, ship->x, ship->y, 0, 0, &pickup_fields);
    if (first_leg.empty()) return TradeRouteResult::NoWaterRoute;
    const Waypoint pickup = first_leg.back();
    auto dropoff_fields = berth_fields(world, world.cities[static_cast<std::size_t>(order.destination)].island, destination_docks);
    std::erase(dropoff_fields, Cell{static_cast<int>(pickup.x), static_cast<int>(pickup.y)});
    auto outbound = route_to(world, pickup.x, pickup.y, 0, 0, &dropoff_fields);
    if (outbound.empty()) return TradeRouteResult::NoWaterRoute;
    const Waypoint dropoff = outbound.back();
    std::vector<Waypoint> inbound(outbound.rbegin() + 1, outbound.rend());
    inbound.push_back(pickup);
    ship->trade = ShipTradeRun{order, pickup, dropoff, std::move(outbound), std::move(inbound)};
    ship->route = std::move(first_leg);
    return TradeRouteResult::Started;
}

bool valid_trade_plan(const World& world, const Unit& ship, const TradePlan& plan) {
    if (plan.size() < 2 || plan.size() > static_cast<std::size_t>(kTradeStops)) return false;
    bool any = false;
    for (std::size_t i = 0; i < plan.size(); ++i) {
        const auto& stop = plan[i];
        if (stop.city < 0 || static_cast<std::size_t>(stop.city) >= world.cities.size() ||
            stop.city == plan[(i + 1) % plan.size()].city) return false;
        std::vector<int> wares;
        for (const auto& goods : stop.actions) {
            if (goods.size() > static_cast<std::size_t>(kTradeGoods)) return false;
            for (const auto& good : goods) {
                if (good.ware < 0 || static_cast<std::size_t>(good.ware) >= world.ware_types.size() ||
                    world.ware_types[static_cast<std::size_t>(good.ware)] == "UNUSED" ||
                    good.tons < 1 || good.tons > ship_capacity(ship) ||
                    std::ranges::find(wares, good.ware) != wares.end()) return false;
                wares.push_back(good.ware);
                any = true;
            }
        }
    }
    return any;
}

TradeRouteResult start_trade_plan(const World& world, const ObjectLookup& lookup, int unit, const TradePlan& plan) {
    auto* ship = owned_ship(world, unit);
    if (!world.economy || world.economy->economy_rules < EconomyRules::TradePlans || !ship || ship->trade ||
        !valid_trade_plan(world, *ship, plan)) return TradeRouteResult::InvalidOrder;
    std::vector<std::vector<Cell>> fields;
    for (const auto& stop : plan) {
        const auto docks = warehouses(world, lookup, stop.city, ship->player);
        if (docks.empty()) return TradeRouteResult::MissingWarehouse;
        fields.push_back(berth_fields(world, world.cities[static_cast<std::size_t>(stop.city)].island, docks));
    }
    const auto cell = [](Waypoint p) { return Cell{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y))}; };
    TradePlanRun run;
    run.plan = plan;
    auto first_leg = route_to(world, ship->x, ship->y, 0, 0, &fields.front());
    if (first_leg.empty()) return TradeRouteResult::NoWaterRoute;
    run.berths.push_back(first_leg.back());
    for (std::size_t i = 1; i < plan.size(); ++i) {
        // Neighbouring stops never share a berth, so every leg has a length.
        std::erase(fields[i], cell(run.berths.back()));
        if (i + 1 == plan.size()) std::erase(fields[i], cell(run.berths.front()));
        auto leg = route_to(world, run.berths.back().x, run.berths.back().y, 0, 0, &fields[i]);
        if (leg.empty()) return TradeRouteResult::NoWaterRoute;
        run.berths.push_back(leg.back());
        run.legs.push_back(std::move(leg));
    }
    const std::vector<Cell> home{cell(run.berths.front())};
    auto last_leg = route_to(world, run.berths.back().x, run.berths.back().y, 0, 0, &home);
    if (last_leg.empty()) return TradeRouteResult::NoWaterRoute;
    last_leg.back() = run.berths.front();
    run.legs.push_back(std::move(last_leg));
    run.failures.resize(plan.size());
    ShipTradeRun trade;
    trade.plan = std::move(run);
    ship->trade = std::move(trade);
    ship->route = std::move(first_leg);
    return TradeRouteResult::Started;
}

bool stop_trade_route(const World& world, int unit) {
    auto* ship = owned_ship(world, unit);
    if (!ship || !ship->trade) return false;
    ship->trade.reset();
    ship->route.clear();
    return true;
}

bool pause_trade_route(const World& world, int unit) {
    auto* ship = owned_ship(world, unit);
    if (!world.economy || world.economy->economy_rules < EconomyRules::TradeContinuity ||
        !ship || !ship->trade || ship->trade->paused || ship->trade->pause_requested) return false;
    auto& run = *ship->trade;
    run.resume_route = ship->route;
    run.pause_requested = !ship->route.empty();
    run.paused = ship->route.empty();
    if (!ship->route.empty()) ship->route.resize(1);
    return true;
}

bool resume_trade_route(const World& world, int unit) {
    auto* ship = owned_ship(world, unit);
    if (!world.economy || world.economy->economy_rules < EconomyRules::TradeContinuity ||
        !ship || !ship->trade || (!ship->trade->paused && !ship->trade->pause_requested)) return false;
    auto& run = *ship->trade;
    ship->route = std::move(run.resume_route);
    run.resume_route.clear();
    run.pause_requested = run.paused = false;
    return true;
}

namespace {

// The ship lies at its next stop: its actions, then off to the one after it.
void service_stop(const World& world, const ObjectLookup& lookup, Unit& ship) {
    auto& run = *ship.trade;
    auto& plan = *run.plan;
    const auto at = static_cast<std::size_t>(plan.next);
    const auto& stop = plan.plan[at];
    run.blocked = !in_dock_range(world, lookup, stop.city, ship.player, plan.berths[at]);
    run.last_loaded = run.last_unloaded = 0;
    const auto act = [&](int action) {
        const auto& goods = stop.actions[static_cast<std::size_t>(action)];
        if (goods.empty()) return;
        const bool loads = action < kTradeLoadActions;
        int moved = 0;
        if (!run.blocked) {
            auto& stock = world.cities[static_cast<std::size_t>(stop.city)].stock;
            for (const auto& good : goods) {
                moved += loads ? load_from_stock(ship, stock, good.ware, good.tons)
                               : unload_to_stock(ship, stock, good.ware, good.tons);
            }
        }
        (loads ? run.last_loaded : run.last_unloaded) += moved;
        auto& failures = plan.failures[at][static_cast<std::size_t>(action)];
        if (moved > 0) failures = 0;
        else if (failures < std::numeric_limits<int>::max() && ++failures == 3) ++run.warnings;
    };
    for (int action = kTradeLoadActions; action < kTradeActions; ++action) act(action);
    for (int action = 0; action < kTradeLoadActions; ++action) act(action);
    run.failed_pickups = 0;
    for (const auto& stop_failures : plan.failures) {
        run.failed_pickups = std::max(run.failed_pickups, *std::ranges::max_element(stop_failures));
    }
    ship.route = plan.legs[at];
    plan.next = static_cast<int>((at + 1) % plan.plan.size());
}

}  // namespace

bool service_trade_routes(const World& world, const ObjectLookup& lookup) {
    if (!world.units) return false;
    bool departed = false;
    for (auto& ship : *world.units) {
        if (!ship.trade || !ship.route.empty()) continue;
        auto& run = *ship.trade;
        if (run.pause_requested) { run.pause_requested = false; run.paused = true; }
        if (run.paused) continue;
        if (run.plan) {
            service_stop(world, lookup, ship);
            departed = true;
            continue;
        }
        const bool continuity = world.economy && world.economy->economy_rules >= EconomyRules::TradeContinuity;
        const auto& order = run.order;
        const bool can_drop_off = in_dock_range(world, lookup, order.destination, ship.player, run.dropoff);
        const bool can_pick_up = in_dock_range(world, lookup, order.source, ship.player, run.pickup);
        run.blocked = !can_drop_off || !can_pick_up;
        // A shipment can still be delivered when its source is gone. In that case stay
        // at the destination until the route is stopped or that berth is restored.
        if (run.in_transit > 0) {
            if (!can_drop_off) continue;
            auto& stock = world.cities[static_cast<std::size_t>(order.destination)].stock;
            run.last_unloaded = unload_to_stock(ship, stock, order.ware, run.in_transit);
            run.in_transit = 0;
            run.outbound_leg = false;
        }
        if (run.blocked) continue;
        if (Waypoint{ship.x, ship.y} == run.dropoff) {
            if (run.outbound_leg) run.last_unloaded = 0;
            run.outbound_leg = false;
            ship.route = run.inbound;
        } else {
            auto& stock = world.cities[static_cast<std::size_t>(order.source)].stock;
            run.in_transit = load_from_stock(ship, stock, order.ware, order.tons);
            run.last_loaded = run.in_transit;
            if (run.in_transit == 0) {
                if (!continuity) continue;
                if (run.failed_pickups < std::numeric_limits<int>::max() && ++run.failed_pickups == 3) ++run.warnings;
            } else run.failed_pickups = 0;
            run.outbound_leg = true;
            ship.route = run.outbound;
        }
        departed = true;
    }
    return departed;
}

float distance_to(const World& world, const Unit& unit, int island, const Footprint& f) {
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) return 1e9f;
    const auto& i = world.islands[static_cast<std::size_t>(island)];
    const float x = unit.x - static_cast<float>(i.x), y = unit.y - static_cast<float>(i.y);
    const float dx = std::max({0.0f, static_cast<float>(f.x) - x, x - static_cast<float>(f.x + f.width)});
    const float dy = std::max({0.0f, static_cast<float>(f.y) - y, y - static_cast<float>(f.y + f.height)});
    return std::hypot(dx, dy);
}

}  // namespace a1503::assets
