// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/shipyards.hpp"

#include "a1503/assets/economy.hpp"
#include "a1503/assets/figuren_file.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <set>

namespace a1503::assets {

namespace {

int ware_index(const World& world, std::string_view name) {
    const auto it = std::ranges::find(world.ware_types, name);
    return it == world.ware_types.end() ? -1 : static_cast<int>(it - world.ware_types.begin());
}

std::optional<ResearchTopic> ship_research(std::string_view name) {
    if (name == "MITTLERES_HANDEL") return ResearchTopic::MediumTrader;
    if (name == "GROSSES_HANDEL") return ResearchTopic::LargeTrader;
    return std::nullopt;
}

// Adds `sign` times the type's materials to the stock.
void move_materials(const World& world, const ShipType& type, std::vector<int>& stock, int sign) {
    for (const auto& [name, tons] : type.materials) {
        const int ware = ware_index(world, name);
        if (tons <= 0 || ware < 0) continue;
        if (stock.size() <= static_cast<std::size_t>(ware)) stock.resize(static_cast<std::size_t>(ware) + 1, 0);
        stock[static_cast<std::size_t>(ware)] += sign*tons;
    }
}

Unit* own_ship(const World& world, int unit) {
    const int human = human_player(world.players);
    if (human < 0 || !world.units || unit < 0 || static_cast<std::size_t>(unit) >= world.units->size()) return nullptr;
    auto& ship = (*world.units)[static_cast<std::size_t>(unit)];
    return ship.kind == UnitKind::Ship && ship.player == world.players[static_cast<std::size_t>(human)].number ? &ship : nullptr;
}

// The water field for a new ship, in world fields. The island's surroundings are the open sea; a
// field counts if ships' steps lead from there to it.
std::optional<std::pair<int, int>> launch_field(const World& world, const ObjectLookup& lookup, int island_index, const Footprint& yard) {
    const auto& island = world.islands[static_cast<std::size_t>(island_index)];
    const int x0 = island.x - 1, y0 = island.y - 1;
    const int w = island.width + 2, h = island.height + 2;
    std::vector<std::uint8_t> state(static_cast<std::size_t>(w)*static_cast<std::size_t>(h));  // 1 water, 2 open sea
    const auto at = [&](int x, int y) -> std::uint8_t& {
        return state[static_cast<std::size_t>(y)*static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) at(x, y) = is_water(world, x0 + x, y0 + y) ? 1 : 0;
    }
    std::queue<std::pair<int, int>> open;
    const auto reach = [&](int x, int y) {
        if (at(x, y) != 1) return;
        at(x, y) = 2;
        open.emplace(x, y);
    };
    for (int x = 0; x < w; ++x) { reach(x, 0); reach(x, h - 1); }
    for (int y = 0; y < h; ++y) { reach(0, y); reach(w - 1, y); }
    while (!open.empty()) {
        const auto [x, y] = open.front();
        open.pop();
        for (const auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            if (x + dx >= 0 && y + dy >= 0 && x + dx < w && y + dy < h) reach(x + dx, y + dy);
        }
    }
    std::set<std::pair<int, int>> taken;
    for (const auto& unit : *world.units) {
        if (unit.kind == UnitKind::Ship) taken.emplace(static_cast<int>(std::floor(unit.x)), static_cast<int>(std::floor(unit.y)));
    }
    std::optional<std::pair<int, int>> best;
    float off_best = kLaunchDistance;  // how far from the wanted distance
    Unit place;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (at(x, y) != 2 || taken.contains({x0 + x, y0 + y})) continue;
            place.x = static_cast<float>(x0 + x) + 0.5f;
            place.y = static_cast<float>(y0 + y) + 0.5f;
            const float distance = distance_to(world, place, island_index, yard);
            const float off = std::abs(distance - kLaunchClearance);
            if (distance > kLaunchDistance || (best ? off >= off_best : off > off_best)) continue;
            // Not under the part of a building that stands in the water, the shipyard's own included.
            if (building_covering(island, lookup, x - 1, y - 1)) continue;
            off_best = off;
            best = {x0 + x, y0 + y};
        }
    }
    return best;
}

std::string new_ship_name(const World& world) {
    const auto used = [&](const std::string& name) {
        return std::ranges::any_of(*world.units, [&](const Unit& unit) { return unit.kind == UnitKind::Ship && unit.name == name; });
    };
    if (world.ship_names) {
        for (const auto& line : *world.ship_names) {
            auto name = clean_ship_name(line);
            if (!name.empty() && !used(name)) return name;
        }
    }
    for (int number = 1;; ++number) {
        auto name = "Ship " + std::to_string(number);
        if (!used(name)) return name;
    }
}

}  // namespace

std::vector<ShipType> load_ship_types(const FigurenFile& figuren) {
    std::vector<ShipType> types;
    std::set<std::string> wares;
    for (const auto& [id, figure] : figuren.figures()) {
        const bool trader = figure.ware.starts_with("HANDELSCHIFF");
        if (!trader && !figure.ware.starts_with("KRIEGSCHIFF")) continue;
        const char last = figure.ware.back();
        // A few figures repeat a ship's ware without being one (no price) or after it.
        if (last < '1' || last > '9' || figure.gold <= 0 || figure.holds <= 0 || !wares.insert(figure.ware).second) continue;
        types.push_back({id, figuren.relative_speed(id, kSmallTrader), figure.holds, figure.gold, figure.upkeep,
                         last - '0', trader, figure.materials, figure.research});
    }
    std::ranges::stable_sort(types, {}, [](const ShipType& type) { return std::pair{!type.trader, type.size}; });
    return types;
}

const ShipType* find_ship_type(const World& world, std::uint32_t figure) {
    if (!world.ship_types) return nullptr;
    const auto it = std::ranges::find(*world.ship_types, figure, &ShipType::figure);
    return it == world.ship_types->end() ? nullptr : &*it;
}

int ship_build_seconds(const ShipType& type) {
    return std::max(1, static_cast<int>(std::lround(type.gold*kShipBuildSecondsPerGold)));
}

Shipyard shipyard_at(const World& world, const ObjectLookup& lookup, int island, int x, int y) {
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) return {};
    for (const auto& b : world.islands[static_cast<std::size_t>(island)].buildings) {
        if (b.x != x || b.y != y || (b.id != kSmallShipyard && b.id != kLargeShipyard)) continue;
        const auto* info = lookup(b.id);
        if (!info || !info->kind.starts_with("WERFT")) continue;
        const auto area = footprint(*info, b.x, b.y, b.rotation);
        const int city = owning_city(world, island, area);
        if (city >= 0) return {city, b.id, area};
    }
    return {};
}

std::vector<const ShipType*> shipyard_types(const World& world, std::uint16_t shipyard) {
    std::vector<const ShipType*> result;
    if (!world.ship_types) return result;
    for (const auto& type : *world.ship_types) {
        if (type.trader && (shipyard == kLargeShipyard || (shipyard == kSmallShipyard && type.size == 1))) result.push_back(&type);
    }
    return result;
}

ShipOrderCheck check_ship_order(const Economy& economy, const World& world, const ObjectLookup& lookup,
                                int island, int x, int y, std::uint32_t figure) {
    ShipOrderCheck check;
    const auto* type = find_ship_type(world, figure);
    if (economy.economy_rules < EconomyRules::Shipyards || !type || !world.units) return check;
    const auto yard = shipyard_at(world, lookup, island, x, y);
    if (!yard) { check.state = ShipOrderState::NoShipyard; return check; }
    const auto types = shipyard_types(world, yard.id);
    if (std::ranges::find(types, type) == types.end()) {
        check.state = ShipOrderState::WrongShipyard;
        return check;
    }
    if (economy.ship_orders.contains({island, x, y})) { check.state = ShipOrderState::Busy; return check; }
    if (!type->research.empty()) {
        check.research = ship_research(type->research);
        if (!check.research) return check;
        if (!economy.research(*check.research).complete) { check.state = ShipOrderState::NeedsResearch; return check; }
    }
    const auto& stock = world.cities[static_cast<std::size_t>(yard.city)].stock;
    const auto missing = [&](long long amount, const std::string& what) {
        if (amount <= 0) return;
        if (!check.missing.empty()) check.missing += ", ";
        check.missing += std::to_string(amount) + " " + what;
    };
    missing(type->gold - world.players[static_cast<std::size_t>(human_player(world.players))].money, "gold");
    for (const auto& [name, tons] : type->materials) {
        const int ware = ware_index(world, name);
        const int held = ware >= 0 && static_cast<std::size_t>(ware) < stock.size() ? stock[static_cast<std::size_t>(ware)] : 0;
        missing(tons - held, name);
    }
    check.state = check.missing.empty() ? ShipOrderState::Ready : ShipOrderState::MissingCosts;
    return check;
}

bool order_ship(Economy& economy, const World& world, const ObjectLookup& lookup, int island, int x, int y, std::uint32_t figure) {
    if (!check_ship_order(economy, world, lookup, island, x, y, figure).ok()) return false;
    const auto& type = *find_ship_type(world, figure);
    auto& city = world.cities[static_cast<std::size_t>(shipyard_at(world, lookup, island, x, y).city)];
    world.players[static_cast<std::size_t>(human_player(world.players))].money -= type.gold;
    move_materials(world, type, city.stock, -1);
    const int seconds = ship_build_seconds(type);
    economy.ship_orders[{island, x, y}] = {figure, seconds, seconds};
    return true;
}

bool cancel_ship(Economy& economy, const World& world, const ObjectLookup& lookup, int island, int x, int y) {
    const auto found = economy.ship_orders.find({island, x, y});
    if (found == economy.ship_orders.end()) return false;
    const auto yard = shipyard_at(world, lookup, island, x, y);
    const auto* type = find_ship_type(world, found->second.figure);
    if (!yard || !type) return false;
    world.players[static_cast<std::size_t>(human_player(world.players))].money += type->gold;
    move_materials(world, *type, world.cities[static_cast<std::size_t>(yard.city)].stock, 1);
    economy.ship_orders.erase(found);
    return true;
}

int step_shipyards(Economy& economy, const World& world, const ObjectLookup& lookup) {
    if (economy.economy_rules < EconomyRules::Shipyards || !world.units) return 0;
    int launched = 0;
    for (auto it = economy.ship_orders.begin(); it != economy.ship_orders.end();) {
        const auto [island, x, y] = it->first;
        auto& order = it->second;
        const auto yard = shipyard_at(world, lookup, island, x, y);
        const auto* type = find_ship_type(world, order.figure);
        if (!yard || !type) {
            it = economy.ship_orders.erase(it);
            continue;
        }
        if (order.seconds_left > 0) --order.seconds_left;
        const auto field = order.seconds_left > 0 ? std::nullopt : launch_field(world, lookup, island, yard.area);
        if (!field) {
            ++it;
            continue;
        }
        const auto& land = world.islands[static_cast<std::size_t>(island)];
        Unit ship;
        ship.player = world.cities[static_cast<std::size_t>(yard.city)].player;
        ship.figure = static_cast<std::uint16_t>(type->figure);
        ship.x = static_cast<float>(field->first) + 0.5f;
        ship.y = static_cast<float>(field->second) + 0.5f;
        ship.direction = ship_direction(ship.x - static_cast<float>(land.x + yard.area.x) - static_cast<float>(yard.area.width)/2,
                                        ship.y - static_cast<float>(land.y + yard.area.y) - static_cast<float>(yard.area.height)/2);
        ship.holds = type->holds;
        ship.speed = type->speed;
        ship.name = new_ship_name(world);
        world.units->push_back(std::move(ship));
        ++launched;
        it = economy.ship_orders.erase(it);
    }
    return launched;
}

int ship_upkeep(const World& world) {
    const int human = human_player(world.players);
    if (human < 0 || !world.units) return 0;
    int sum = 0;
    for (const auto& unit : *world.units) {
        if (unit.kind != UnitKind::Ship || unit.player != world.players[static_cast<std::size_t>(human)].number) continue;
        if (const auto* type = find_ship_type(world, unit.figure)) sum += type->upkeep;
    }
    return sum;
}

int jettison(const World& world, int unit) {
    auto* ship = own_ship(world, unit);
    if (!ship || ship->trade) return 0;
    int tons = 0;
    for (const auto& hold : ship->cargo) tons += std::max(0, hold.tons);
    ship->cargo.clear();
    return tons;
}

std::string clean_ship_name(std::string_view text) {
    std::string name;
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte >= 32 && byte != 127 && character != '#') name += character;
    }
    const auto first = name.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    name.erase(0, first);
    if (name.size() > kShipNameBytes) {
        std::size_t end = kShipNameBytes;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xc0) == 0x80) --end;
        name.resize(end);
    }
    name.resize(name.find_last_not_of(' ') + 1);
    return name;
}

bool rename_ship(const World& world, int unit, std::string_view name) {
    auto* ship = own_ship(world, unit);
    auto cleaned = clean_ship_name(name);
    if (!ship || cleaned.empty() || ship->name == cleaned) return false;
    ship->name = std::move(cleaned);
    return true;
}

}  // namespace a1503::assets
