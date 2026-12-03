// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/game.hpp"

#include "a1503/assets/shipyards.hpp"

#include "a1503/assets/chunk_file.hpp"
#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/economy.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdlib>
#include <limits>
#include <map>
#include <set>
#include <sstream>

namespace a1503::assets {

int human_player(const std::vector<Player>& players) {
    for (std::size_t i = 0; i < players.size(); ++i) {
        if (players[i].kind == 8) return static_cast<int>(i);
    }
    return -1;
}

namespace {

bool owns_footprint(const City& city, const Footprint& f) {
    for (int y = f.y; y < f.y + f.height; ++y) {
        for (int x = f.x; x < f.x + f.width; ++x) {
            if (!city.owns(x, y)) return false;
        }
    }
    return true;
}

}  // namespace

// The human player's city on `island` that owns every field of `f`, or -1.
int owning_city(const World& world, int island, const Footprint& f) {
    const int human = human_player(world.players);
    if (human < 0) return -1;
    const int number = world.players[static_cast<std::size_t>(human)].number;
    for (std::size_t c = 0; c < world.cities.size(); ++c) {
        const auto& city = world.cities[c];
        if (city.island == island && city.player == number && owns_footprint(city, f)) return static_cast<int>(c);
    }
    return -1;
}

namespace {

bool is_warehouse(const AnlageInfo& object) { return object.kind == "KONTOR"; }
bool expands_territory(const AnlageInfo& object) { return object.kind == "MARKT" && object.reach > 0; }

void spend_materials(City& city, const Costs& price, const std::array<int, 4>& wares) {
    for (std::size_t i = 0; i < wares.size(); ++i) {
        if (wares[i] >= 0 && static_cast<std::size_t>(wares[i]) < city.stock.size()) {
            city.stock[static_cast<std::size_t>(wares[i])] -= price.materials[i];
        }
    }
}

// A ship's cargo as tons per ware id.
std::vector<int> cargo_stock(const Unit& unit) {
    std::vector<int> stock;
    for (const auto& hold : unit.cargo) {
        if (hold.ware < 0) continue;
        if (stock.size() <= static_cast<std::size_t>(hold.ware)) stock.resize(static_cast<std::size_t>(hold.ware) + 1, 0);
        stock[static_cast<std::size_t>(hold.ware)] += hold.tons;
    }
    return stock;
}

// Whether a warehouse on `f` may found a city of the human player (refusal, else None).
Refusal founding_refusal(const World& world, int island, const Footprint& f) {
    const int human = human_player(world.players);
    if (human < 0) return Refusal::NotYourLand;
    const int number = world.players[static_cast<std::size_t>(human)].number;
    for (const auto& city : world.cities) {
        if (city.island != island) continue;
        if (city.player == number) return Refusal::SecondCity;
        for (int y = f.y; y < f.y + f.height; ++y) {
            for (int x = f.x; x < f.x + f.width; ++x) {
                if (city.owns(x, y)) return Refusal::OthersLand;
            }
        }
    }
    return Refusal::None;
}

void repick_roads_around(Island& island, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids, int x, int y) {
    constexpr int kSteps[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    for (const auto& d : kSteps) {
        const int fx = x + d[0];
        const int fy = y + d[1];
        for (auto& b : island.buildings) {
            if (b.x != fx || b.y != fy) continue;
            const AnlageInfo* o = lookup(b.id);
            if (!o || !is_road(*o)) continue;
            const auto kind = road_kind(b.id, lookup, all_ids);
            if (!kind.complete() || !kind.contains(b.id)) continue;
            const auto piece = road_piece(kind, road_neighbours(island, lookup, fx, fy), fx, fy);
            b.id = piece.id;
            b.rotation = piece.rotation;
        }
    }
}

using TerritoryMasks = std::map<std::pair<int, int>, std::uint64_t>;

void add_field(TerritoryMasks& blocks, int x, int y) {
    const int bx = x & ~7;
    const int by = y & ~7;
    blocks[{bx, by}] |= 1ull << ((y - by) * 8 + (x - bx));
}

void add_blocks(TerritoryMasks& masks, const std::vector<TerritoryBlock>& blocks) {
    for (const auto& block : blocks) {
        if (block.x % 8 == 0 && block.y % 8 == 0) {
            masks[{block.x, block.y}] |= block.mask;
            continue;
        }
        for (auto bits = block.mask; bits; bits &= bits - 1) {
            const int bit = std::countr_zero(bits);
            add_field(masks, block.x + bit % 8, block.y + bit / 8);
        }
    }
}

std::vector<TerritoryBlock> as_blocks(const TerritoryMasks& masks) {
    std::vector<TerritoryBlock> territory;
    territory.reserve(masks.size());
    for (const auto& [at, mask] : masks) {
        if (mask) territory.push_back({at.first, at.second, mask});
    }
    return territory;
}

std::vector<TerritoryBlock> territory_area(const World& world, int island, const Footprint& f, int radius,
                                           const City* own_city = nullptr) {
    const auto& target = world.islands[static_cast<std::size_t>(island)];
    const double cx = f.x + f.width / 2.0;
    const double cy = f.y + f.height / 2.0;
    const double r2 = static_cast<double>(radius) * radius;
    TerritoryMasks occupied;
    for (const auto& city : world.cities) {
        if (city.island == island && &city != own_city) add_blocks(occupied, city.territory);
    }
    TerritoryMasks blocks;
    for (int y = std::max(0, f.y - radius); y < std::min(target.height, f.y + f.height + radius); ++y) {
        for (int x = std::max(0, f.x - radius); x < std::min(target.width, f.x + f.width + radius); ++x) {
            const double dx = x + 0.5 - cx;
            const double dy = y + 0.5 - cy;
            if (dx * dx + dy * dy > r2) continue;
            const auto block = occupied.find({x & ~7, y & ~7});
            if (block != occupied.end() && (block->second & (1ull << ((y % 8) * 8 + x % 8)))) continue;
            add_field(blocks, x, y);
        }
    }
    return as_blocks(blocks);
}

}  // namespace

std::vector<TerritoryBlock> warehouse_territory(const World& world, int island, const Footprint& f) {
    return territory_area(world, island, f, kWarehouseRadius);
}

namespace {

void found_city(const World& world, int island, const AnlageInfo& warehouse, int x, int y, int rotation) {
    const auto& player = world.players[static_cast<std::size_t>(human_player(world.players))];
    City city;
    city.player = player.number;
    for (const auto& other : world.cities) {
        if (other.player == player.number) city.number = std::max(city.number, other.number + 1);
    }
    if (world.city_names) {
        for (const auto& name : *world.city_names) {
            if (name.empty()) continue;
            if (std::none_of(world.cities.begin(), world.cities.end(), [&](const City& c) { return c.name == name; })) {
                city.name = name;
                break;
            }
        }
    }
    if (city.name.empty()) city.name = "City " + std::to_string(world.cities.size() + 1);
    const auto& target = world.islands[static_cast<std::size_t>(island)];
    city.x = target.x + x;
    city.y = target.y + y;
    city.island = island;
    city.territory = warehouse_territory(world, island, footprint(warehouse, x, y, rotation));
    city.stock.assign(world.ware_types.size(), 0);
    city.buildings.push_back(CityBuilding{x, y, 1});
    world.cities.push_back(std::move(city));
}

}  // namespace

bool has_level(const World& world, const ObjectLookup& lookup, const AnlageInfo& object, int city, std::string* missing) {
    if (!world.classes || !world.economy || city < 0 || static_cast<std::size_t>(city) >= world.cities.size()) return true;
    const auto level = world.classes->levels.find(object.infra_min);
    if (level == world.classes->levels.end() || level->second.inhabitants <= 0) return true;
    double have = 0;
    const auto people = city_people(*world.economy, world, lookup, city);
    for (std::size_t i = static_cast<std::size_t>(std::max(0, level->second.people)); i < people.size(); ++i) have += people[i].inhabitants;
    if (have + 1e-6 >= level->second.inhabitants) return true;
    if (missing) {
        const auto& cls = world.classes->classes;
        const std::string name =
            static_cast<std::size_t>(level->second.people) < cls.size() ? cls[static_cast<std::size_t>(level->second.people)].name : "?";
        *missing = std::to_string(level->second.inhabitants) + " " + name + " (" + std::to_string(static_cast<int>(have)) + " now)";
    }
    return false;
}

bool has_level_anywhere(const World& world, const ObjectLookup& lookup, const AnlageInfo& object, std::string* missing) {
    const int human = human_player(world.players);
    if (human < 0) return true;
    int first_city = -1;
    for (std::size_t i = 0; i < world.cities.size(); ++i) {
        if (world.cities[i].player != world.players[static_cast<std::size_t>(human)].number) continue;
        if (first_city < 0) first_city = static_cast<int>(i);
        if (has_level(world, lookup, object, static_cast<int>(i))) return true;
    }
    if (first_city < 0) return true;
    if (missing) has_level(world, lookup, object, first_city, missing);
    return false;
}

namespace {

enum class BuildMode { Current, LegacyReplay, FoundingReplay, MarketReplay };

BuildCheck check_bridge(const World& world, const ObjectLookup& lookup, const AnlageInfo& end, int island, int x, int y,
                        int rotation) {
    BuildCheck check;
    check.id = static_cast<std::uint16_t>(end.id);
    check.placement.refusal = Refusal::Bridge;
    if (end.id == 2516 && (!world.economy || !world.economy->research(ResearchTopic::StoneBridge).complete)) {
        check.placement.refusal = Refusal::NotYet;
        return check;
    }
    const auto* middle = (end.id == 2536 || end.id == 2518 || end.id == 2516) ?
                         lookup(static_cast<std::uint16_t>(end.id + 1)) : nullptr;
    if (!middle || middle->kind != "BRUECKE" || end.size_x != 1 || end.size_y != 1 ||
        middle->size_x != 1 || middle->size_y != 1) return check;

    constexpr int bank_height = BridgeSpan::deck_height;
    constexpr int max_length = 4;
    const auto& target = world.islands[static_cast<std::size_t>(island)];
    const BridgeSpan start{x, y, rotation & 3};
    const int dx = start.dx();
    const int dy = start.dy();
    const auto height = [&](int distance) -> int {
        const int fx = x + dx * distance;
        const int fy = y + dy * distance;
        if (fx < 0 || fy < 0 || fx >= target.width || fy >= target.height) return -1;
        return target.height_at(fx, fy);
    };
    if (height(-1) != bank_height) return check;
    int length = 0;
    while (length < max_length && height(length) >= 0 && height(length) < bank_height) ++length;
    if (length < 2 || height(length) != bank_height) return check;

    const int far_x = x + dx * length;
    const int far_y = y + dy * length;
    const Footprint crossing{std::min(x - dx, far_x), std::min(y - dy, far_y),
                             dx ? length + 2 : 1, dy ? length + 2 : 1};
    check.city = owning_city(world, island, crossing);
    for (int i = 0; i < length; ++i) {
        const auto& piece = i == 0 || i == length - 1 ? end : *middle;
        const int turn = i == length - 1 ? (start.rotation + 2) & 3 : start.rotation;
        check.bridge.push_back({static_cast<std::uint16_t>(piece.id), turn, 0, bank_height, x + dx * i, y + dy * i});
        const auto price = costs(piece);
        check.bridge_cost.gold += price.gold;
        for (std::size_t j = 0; j < price.materials.size(); ++j) check.bridge_cost.materials[j] += price.materials[j];
    }
    if (check.city < 0) {
        check.placement.refusal = Refusal::NotYourLand;
        return check;
    }
    check.placement.refusal = Refusal::None;
    for (const auto& piece : check.bridge) {
        const auto& info = piece.id == end.id ? end : *middle;
        auto placement = check_placement(target, lookup, info, piece.x, piece.y, piece.rotation);
        if (!placement.ok()) {
            check.placement = std::move(placement);
            return check;
        }
        check.placement.cleared.insert(check.placement.cleared.end(), placement.cleared.begin(), placement.cleared.end());
    }
    if (!has_level_anywhere(world, lookup, end, &check.missing)) {
        check.placement.refusal = Refusal::Locked;
    } else {
        const auto& player = world.players[static_cast<std::size_t>(human_player(world.players))];
        const auto& city = world.cities[static_cast<std::size_t>(check.city)];
        check.missing = missing_for(check.bridge_cost, player.money, city.stock, material_wares(world.ware_types));
        if (!check.missing.empty()) check.placement.refusal = Refusal::TooExpensive;
    }
    if (!check.ok()) check.placement.cleared.clear();
    return check;
}

BuildCheck check_build(const World& world, const ObjectLookup& lookup, const AnlageInfo& requested, int island, int x, int y,
                       int rotation, BuildMode mode) {
    BuildCheck check;
    check.id = static_cast<std::uint16_t>(requested.id);
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) {
        check.placement.refusal = Refusal::OutsideIsland;
        return check;
    }
    if (const auto topic = missing_research(world, requested.id)) {
        if (*topic == ResearchTopic::LargeOreMine) check.placement.refusal = Refusal::MiningResearch;
        else if (*topic == ResearchTopic::WeavingMill) check.placement.refusal = Refusal::WeavingResearch;
        else {
            check.placement.refusal = Refusal::CivicResearch;
            check.missing = research_name(*topic);
        }
        return check;
    }
    const auto& target = world.islands[static_cast<std::size_t>(island)];
    if (requested.kind == "BRUECKE") {
        if (mode == BuildMode::Current || mode == BuildMode::LegacyReplay) {
            return check_bridge(world, lookup, requested, island, x, y, rotation);
        }
        check.placement.refusal = Refusal::NotABuilding;
        return check;
    }
    const AnlageInfo* selected = &requested;
    const bool mountain_mines = world.economy && world.economy->economy_rules >= EconomyRules::MountainMines;
    if (mountain_mines && is_ore_mine(requested.id)) {
        std::optional<std::size_t> upgrade;
        if (!ore_mine_upgrade(requested.id)) {
            for (std::size_t i = 0; i < target.buildings.size(); ++i) {
                const auto& b = target.buildings[i];
                if (b.x != x || b.y != y || b.rotation != (rotation & 3)) continue;
                const auto id = ore_mine_upgrade(b.id);
                if (!id) continue;
                const auto* next = lookup(id);
                if (!next || next->size_x != requested.size_x || next->size_y != requested.size_y) continue;
                upgrade = i;
                check.id = id;
                selected = next;
                break;
            }
        }
        check.placement = check_ore_mine_placement(target, lookup, *selected, x, y, rotation, upgrade);
    } else if (world.economy && world.economy->economy_rules >= EconomyRules::MountainResources &&
               mountain_resource(requested.id) != MountainResource::None) {
        check.placement = check_mountain_resource_placement(target, lookup, requested, x, y, rotation);
    } else {
        std::optional<std::size_t> well;
        if (requested.id == 1342 && world.economy && world.economy->economy_rules >= EconomyRules::CivicResearch) {
            const auto it = std::ranges::find_if(target.buildings, [&](const IslandObject& b) { return b.id == 1341 && b.x == x && b.y == y; });
            if (it != target.buildings.end()) well = static_cast<std::size_t>(it - target.buildings.begin());
        }
        check.placement = check_placement(target, lookup, requested, x, y, rotation, well.value_or(target.buildings.size()));
        if (check.placement.ok()) check.placement.replaced_building = well;
    }
    if (mode == BuildMode::Current && check.placement.refusal == Refusal::Water) {
        const auto id = road_pier(requested);
        const auto bridge_id = id == 2529 ? std::uint16_t{2536} :
            id == 2509 && world.economy && world.economy->research(ResearchTopic::StoneBridge).complete ? std::uint16_t{2516} : std::uint16_t{0};
        if (bridge_id) {
            if (const auto* end = lookup(bridge_id); end && end->kind == "BRUECKE") {
                std::optional<BuildCheck> blocked;
                for (int turn = 0; turn < 4; ++turn) {
                    const BridgeSpan direction{x, y, (rotation + turn) & 3};
                    const bool meets_road = std::ranges::any_of(target.buildings, [&](const auto& b) {
                        if (b.x != x - direction.dx() || b.y != y - direction.dy()) return false;
                        const auto* road = lookup(b.id);
                        return road && is_road(*road);
                    });
                    if (!meets_road) continue;
                    auto bridge = check_bridge(world, lookup, *end, island, x, y, direction.rotation);
                    if (bridge.ok()) return bridge;
                    if (!bridge.bridge.empty() && !blocked) blocked = std::move(bridge);
                }
                if (blocked) return std::move(*blocked);
            }
        }
        if (id) {
            if (const auto* pier = lookup(id); pier && pier->kind == "PIER") {
                selected = pier;
                check.id = id;
                check.placement = check_placement(target, lookup, *pier, x, y, rotation);
            }
        }
    }
    if (!check.placement.ok()) return check;
    const auto& object = *selected;
    if (mode == BuildMode::MarketReplay && !expands_territory(object)) {
        check.placement.refusal = Refusal::NotABuilding;
        check.placement.cleared.clear();
        return check;
    }
    // It must stand wholly in a city of the human player, who pays for it; or, a warehouse, found one.
    const Footprint f = footprint(object, x, y, rotation);
    check.city = owning_city(world, island, f);
    if (check.city < 0) {
        const Refusal founding = is_warehouse(object) ? founding_refusal(world, island, f) : Refusal::NotYourLand;
        if (founding != Refusal::None) {
            check.placement.refusal = founding;
            check.placement.cleared.clear();
            return check;
        }
        check.founds = true;
    }
    if (!check.founds && mode == BuildMode::FoundingReplay) {
        check.placement.refusal = Refusal::SecondCity;
        check.placement.cleared.clear();
        return check;
    }
    const int human = human_player(world.players);
    // The level the building needs (see game.hpp).
    if (!check.founds && !has_level_anywhere(world, lookup, object, &check.missing)) {
        check.placement.refusal = Refusal::Locked;
        check.placement.cleared.clear();
        return check;
    }
    const auto gold = world.players[static_cast<std::size_t>(human)].money;
    const auto wares = material_wares(world.ware_types);
    if (check.founds) {
        const bool legacy = mode == BuildMode::LegacyReplay;
        const int number = world.players[static_cast<std::size_t>(human)].number;
        std::string first_missing;
        const auto price = costs(object);
        if (legacy) {
            // Old saves could pay from the first existing city with enough materials.
            for (std::size_t c = 0; c < world.cities.size(); ++c) {
                if (world.cities[c].player != number) continue;
                const auto missing = missing_for(price, gold, world.cities[c].stock, wares);
                if (missing.empty()) {
                    check.city = static_cast<int>(c);
                    break;
                }
                if (first_missing.empty()) first_missing = missing;
            }
        }
        bool far_ship = false;  // a ship would pay, but lies too far away
        if (check.city < 0 && world.units) {
            for (std::size_t u = 0; u < world.units->size(); ++u) {
                const auto& unit = (*world.units)[u];
                if (unit.kind != UnitKind::Ship || unit.player != number || (legacy && unit.cargo.empty())) continue;
                const bool near = distance_to(world, unit, island, f) <= kFoundingDistance;
                if (!near && !legacy) continue;
                if (near && check.nearby_ship < 0) check.nearby_ship = static_cast<int>(u);
                const auto missing = missing_for(price, gold, cargo_stock(unit), wares);
                if (missing.empty() && !near) {
                    far_ship = true;  // legacy: a fully loaded distant ship took priority over a shortfall
                    continue;
                }
                if (missing.empty()) {
                    check.ship = static_cast<int>(u);
                    break;
                }
                if (first_missing.empty()) first_missing = missing;
            }
        }
        if (check.city < 0 && check.ship < 0 && (legacy ? far_ship : check.nearby_ship < 0)) {
            check.placement.refusal = Refusal::NoShip;
            check.placement.cleared.clear();
            return check;
        }
        if (check.city < 0 && check.ship < 0) {
            check.missing = first_missing.empty() ? missing_for(price, gold, {}, wares) : first_missing;
        }
    } else {
        check.missing = missing_for(costs(object), gold, world.cities[static_cast<std::size_t>(check.city)].stock, wares);
    }
    if (!check.missing.empty()) {
        check.placement.refusal = Refusal::TooExpensive;
        check.placement.cleared.clear();
    }
    if (check.ok() && mode != BuildMode::LegacyReplay && expands_territory(object)) {
        const auto& city = world.cities[static_cast<std::size_t>(check.city)];
        check.market_territory = territory_area(world, island, f, object.reach + 1, &city);
    }
    return check;
}

void add_market(City& city, int x, int y, const std::vector<TerritoryBlock>& claim) {
    TerritoryMasks masks;
    add_blocks(masks, city.territory);
    add_blocks(masks, claim);
    auto new_territory = as_blocks(masks);
    if (city.market_claims.empty()) city.territory_before_markets = city.territory;
    city.market_claims.push_back({x, y, claim});
    city.territory = std::move(new_territory);
    int warehouse = 1;
    for (const auto& b : city.buildings) warehouse = std::max(warehouse, b.warehouse + 1);
    city.buildings.push_back({x, y, warehouse});
}

BuildCheck build(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids, std::uint16_t id,
                 int island, int x, int y, int rotation, BuildMode mode) {
    const AnlageInfo* object = lookup(id);
    if (!object) {
        BuildCheck none;
        none.placement.refusal = Refusal::NotABuilding;
        return none;
    }
    const BuildCheck check = check_build(world, lookup, *object, island, x, y, rotation, mode);
    if (!check.ok()) return check;
    if (check.id != id) {
        id = check.id;
        object = lookup(id);
    }
    auto& target = world.islands[static_cast<std::size_t>(island)];
    const RoadKind kind = road_kind(id, lookup, all_ids);
    if (!check.bridge.empty()) {
        place_bridge(target, check.bridge, check.placement);
        const auto& first = check.bridge.front();
        const auto& last = check.bridge.back();
        repick_roads_around(target, lookup, all_ids, first.x, first.y);
        repick_roads_around(target, lookup, all_ids, last.x, last.y);
    } else if (kind.complete()) {
        place_road(target, lookup, kind, x, y, check.placement);
    } else {
        place_building(target, id, x, y, rotation, check.placement);
    }
    // Pay: gold from the human player, materials from the city (or, founding, the ship).
    const Costs c = check.bridge.empty() ? costs(*object) : check.bridge_cost;
    const auto wares = material_wares(world.ware_types);
    world.players[static_cast<std::size_t>(human_player(world.players))].money -= c.gold;
    if (check.city >= 0) spend_materials(world.cities[static_cast<std::size_t>(check.city)], c, wares);
    if (check.ship >= 0) {
        // The ship pays the materials, then unloads the rest into the new warehouse.
        auto& cargo = (*world.units)[static_cast<std::size_t>(check.ship)].cargo;
        for (std::size_t k = 0; k < 4; ++k) {
            int left = c.materials[k];
            for (auto& hold : cargo) {
                if (left <= 0) break;
                if (hold.ware != wares[k]) continue;
                const int take = std::min(left, hold.tons);
                hold.tons -= take;
                left -= take;
            }
        }
    }
    if (check.founds) found_city(world, island, *object, x, y, rotation);
    if (!check.market_territory.empty()) {
        add_market(world.cities[static_cast<std::size_t>(check.city)], x, y, check.market_territory);
    }
    if (check.ship >= 0) {
        auto& cargo = (*world.units)[static_cast<std::size_t>(check.ship)].cargo;
        auto& stock = world.cities.back().stock;
        for (const auto& hold : cargo) {
            if (hold.ware < 0) continue;
            if (stock.size() <= static_cast<std::size_t>(hold.ware)) stock.resize(static_cast<std::size_t>(hold.ware) + 1, 0);
            stock[static_cast<std::size_t>(hold.ware)] += hold.tons;
        }
        cargo.clear();
    }
    return check;
}

}  // namespace

BuildCheck check_build(const World& world, const ObjectLookup& lookup, const AnlageInfo& object, int island, int x, int y,
                       int rotation) {
    return check_build(world, lookup, object, island, x, y, rotation, BuildMode::Current);
}

BuildCheck build(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids, std::uint16_t id,
                 int island, int x, int y, int rotation) {
    return build(world, lookup, all_ids, id, island, x, y, rotation, BuildMode::Current);
}

std::optional<std::size_t> building_covering(const Island& island, const ObjectLookup& lookup, int fx, int fy) {
    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
        const auto& b = island.buildings[i];
        const AnlageInfo* o = lookup(b.id);
        if (o && footprint(*o, b.x, b.y, b.rotation).contains(fx, fy)) return i;
    }
    return std::nullopt;
}

WarehouseUpgrade check_warehouse_upgrade(const World& world, const ObjectLookup& lookup, int island, int x, int y) {
    WarehouseUpgrade check;
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) {
        check.refusal = Refusal::OutsideIsland;
        return check;
    }
    const auto& target = world.islands[static_cast<std::size_t>(island)];
    const auto at = building_covering(target, lookup, x, y);
    if (!at) return check;
    const auto& building = target.buildings[*at];
    const std::uint16_t next_id = building.id == 1302 ? 1304 : building.id == 1304 ? 1306 : 0;
    if (!next_id) return check;
    const auto* current = lookup(building.id);
    const auto* next = lookup(next_id);
    if (!current || !is_warehouse(*current) || !next || !is_warehouse(*next) || next->infra_min.empty() ||
        current->size_x != next->size_x || current->size_y != next->size_y) return check;
    check.city = owning_city(world, island, footprint(*current, building.x, building.y, building.rotation));
    if (check.city < 0) {
        check.refusal = Refusal::NotYourLand;
        return check;
    }
    check.id = next_id;
    const auto old_price = costs(*current);
    const auto new_price = costs(*next);
    check.price.gold = std::max(0, new_price.gold - old_price.gold);
    for (std::size_t i = 0; i < check.price.materials.size(); ++i) {
        check.price.materials[i] = std::max(0, new_price.materials[i] - old_price.materials[i]);
    }
    if (!has_level_anywhere(world, lookup, *next, &check.missing)) {
        check.refusal = Refusal::Locked;
        return check;
    }
    const auto& city = world.cities[static_cast<std::size_t>(check.city)];
    const auto& player = world.players[static_cast<std::size_t>(human_player(world.players))];
    check.missing = missing_for(check.price, player.money, city.stock, material_wares(world.ware_types));
    check.refusal = check.missing.empty() ? Refusal::None : Refusal::TooExpensive;
    return check;
}

WarehouseUpgrade upgrade_warehouse(const World& world, const ObjectLookup& lookup, int island, int x, int y,
                                    std::uint16_t expected_id) {
    auto check = check_warehouse_upgrade(world, lookup, island, x, y);
    if (!check.ok()) return check;
    if (expected_id && expected_id != check.id) {
        check.refusal = Refusal::NotABuilding;
        return check;
    }
    auto& target = world.islands[static_cast<std::size_t>(island)];
    const auto original = target.buildings[*building_covering(target, lookup, x, y)];
    for (auto& building : target.buildings) {
        if (building.id == original.id && building.x == original.x && building.y == original.y &&
            building.rotation == original.rotation) building.id = check.id;
    }
    auto& city = world.cities[static_cast<std::size_t>(check.city)];
    spend_materials(city, check.price, material_wares(world.ware_types));
    world.players[static_cast<std::size_t>(human_player(world.players))].money -= check.price.gold;
    return check;
}

namespace {

DemolishResult check_demolish(const World& world, const ObjectLookup& lookup, int island, int fx, int fy,
                              std::vector<TerritoryBlock>* territory_after) {
    DemolishResult result;
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) {
        result.reason = "not on an island";
        return result;
    }
    const auto& target = world.islands[static_cast<std::size_t>(island)];
    const auto at = building_covering(target, lookup, fx, fy);
    if (!at) {
        for (const auto& plant : target.objects) {
            const auto* info = lookup(plant.id);
            if (!info || !is_clearable_plant(*info)) continue;
            const auto area = footprint(*info, plant.x, plant.y, plant.rotation);
            if (!area.contains(fx, fy)) continue;
            result.id = plant.id;
            result.plant = area;
            result.ok = owning_city(world, island, area) >= 0;
            if (!result.ok) result.reason = "not in a city of yours";
            return result;
        }
        result.reason = "nothing to remove here";
        return result;
    }
    const auto& b = target.buildings[*at];
    result.id = b.id;
    const AnlageInfo* o = lookup(b.id);
    const int city_index = o ? owning_city(world, island, footprint(*o, b.x, b.y, b.rotation)) : -1;
    if (city_index < 0) {
        result.reason = "not in a city of yours";
        return result;
    }
    if (is_warehouse(*o)) {
        result.reason = "warehouses stay";
        return result;
    }
    const auto span = std::ranges::find_if(target.built_bridges, [&](const BridgeSpan& bridge) {
        return bridge.contains(fx, fy);
    });
    if (span != target.built_bridges.end()) result.bridge = *span;
    const auto& city = world.cities[static_cast<std::size_t>(city_index)];
    const auto claim = std::ranges::find_if(city.market_claims, [&](const auto& c) { return c.x == b.x && c.y == b.y; });
    if (claim != city.market_claims.end()) {
        City remaining;
        if (city.market_claims.size() == 1) {
            remaining.territory = city.territory_before_markets;
        } else {
            TerritoryMasks masks;
            add_blocks(masks, city.territory_before_markets);
            for (const auto& c : city.market_claims) {
                if (&c != &*claim) add_blocks(masks, c.territory);
            }
            remaining.territory = as_blocks(masks);
        }
        for (const auto& other : target.buildings) {
            if (other.x == b.x && other.y == b.y && other.id == b.id && other.rotation == b.rotation) continue;
            const auto* info = lookup(other.id);
            const auto f = info ? footprint(*info, other.x, other.y, other.rotation) : Footprint{other.x, other.y, 1, 1};
            if (owns_footprint(city, f) && !owns_footprint(remaining, f)) {
                result.reason = "other buildings still need this market's territory";
                return result;
            }
        }
        result.market_city = city_index;
        if (territory_after) *territory_after = std::move(remaining.territory);
    }
    result.ok = true;
    return result;
}

}  // namespace

DemolishResult check_demolish(const World& world, const ObjectLookup& lookup, int island, int fx, int fy) {
    return check_demolish(world, lookup, island, fx, fy, nullptr);
}

DemolishResult demolish(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids, int island,
                        int fx, int fy) {
    std::vector<TerritoryBlock> territory_after;
    DemolishResult result = check_demolish(world, lookup, island, fx, fy, &territory_after);
    if (!result.ok) return result;
    auto& target = world.islands[static_cast<std::size_t>(island)];
    if (result.plant) {
        const auto& area = *result.plant;
        std::erase_if(target.objects, [&](const IslandObject& b) {
            return b.id == result.id && b.x == area.x && b.y == area.y;
        });
        return result;
    }
    const auto at = *building_covering(target, lookup, fx, fy);
    const IslandObject gone = target.buildings[at];
    target.fires.erase({gone.x, gone.y});
    target.fire_crews.erase({gone.x, gone.y});
    // All its records (objects larger than one field are stored several times).
    std::erase_if(target.buildings, [&](const IslandObject& b) {
        if (result.bridge) return result.bridge->contains(b.x, b.y);
        return b.id == gone.id && b.x == gone.x && b.y == gone.y && b.rotation == gone.rotation;
    });
    if (result.bridge) {
        const auto& span = *result.bridge;
        std::erase_if(target.built_bridges, [&](const BridgeSpan& bridge) { return bridge.contains(fx, fy); });
        repick_roads_around(target, lookup, all_ids, span.x, span.y);
        repick_roads_around(target, lookup, all_ids, span.x + (span.length - 1) * span.dx(),
                           span.y + (span.length - 1) * span.dy());
    }
    const AnlageInfo* o = lookup(gone.id);
    if (o && is_road(*o)) repick_roads_around(target, lookup, all_ids, gone.x, gone.y);
    if (result.market_city >= 0) {
        auto& city = world.cities[static_cast<std::size_t>(result.market_city)];
        std::erase_if(city.market_claims, [&](const auto& c) { return c.x == gone.x && c.y == gone.y; });
        std::erase_if(city.buildings, [&](const auto& b) { return b.x == gone.x && b.y == gone.y; });
        city.territory = std::move(territory_after);
        if (city.market_claims.empty()) city.territory_before_markets.clear();
    }
    return result;
}

std::vector<ClearTarget> preview_clear_area(const World& world, const ObjectLookup& lookup, int island, const Footprint& selection) {
    std::vector<ClearTarget> result;
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) return result;
    const auto& land = world.islands[static_cast<std::size_t>(island)];
    const auto scan = [&](const std::vector<IslandObject>& objects, bool nature) {
        std::set<std::tuple<int, int, int, int>> seen;
        for (const auto& b : objects) {
            if (b.x >= selection.x + selection.width || b.y >= selection.y + selection.height) continue;
            const auto* info = lookup(b.id);
            if (!info) continue;
            const bool road = !nature && is_road(*info);
            if (!road && !is_clearable_plant(*info)) continue;
            const auto area = footprint(*info, b.x, b.y, b.rotation);
            if (area.x + area.width <= selection.x || area.y + area.height <= selection.y ||
                owning_city(world, island, area) < 0 || !seen.emplace(b.x, b.y, b.id, b.rotation).second) continue;
            result.push_back({area, b.id, b.rotation, nature, road});
        }
    };
    scan(land.buildings, false);
    scan(land.objects, true);
    return result;
}

std::vector<ClearTarget> clear_area(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                                    int island, const Footprint& selection) {
    auto targets = preview_clear_area(world, lookup, island, selection);
    if (targets.empty()) return targets;
    auto& land = world.islands[static_cast<std::size_t>(island)];
    std::set<std::tuple<int, int, int, int>> buildings, nature;
    for (const auto& t : targets) {
        (t.nature ? nature : buildings).emplace(t.area.x, t.area.y, t.id, t.rotation);
    }
    const auto remove = [](std::vector<IslandObject>& objects, const auto& selected) {
        if (selected.empty()) return;
        std::erase_if(objects, [&](const IslandObject& b) { return selected.contains({b.x, b.y, b.id, b.rotation}); });
    };
    remove(land.buildings, buildings);
    remove(land.objects, nature);
    for (const auto& t : targets) {
        if (t.road) repick_roads_around(land, lookup, all_ids, t.area.x, t.area.y);
    }
    return targets;
}

const IslandObject* production_site(const World& world, const ObjectLookup& lookup, int island, int x, int y,
                                    std::uint16_t id) {
    if (!world.economy || world.economy->economy_rules < EconomyRules::ProductionControls ||
        island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) return nullptr;
    const auto& land = world.islands[static_cast<std::size_t>(island)];
    const auto building = std::ranges::find_if(land.buildings, [&](const IslandObject& b) {
        return b.x == x && b.y == y && b.id == id;
    });
    if (building == land.buildings.end()) return nullptr;
    const auto* info = lookup(id);
    if (!info || owning_city(world, island, footprint(*info, x, y, building->rotation)) < 0) return nullptr;
    const auto lines = production_lines(*info, world.ware_types, world.economy->economy_rules);
    return lines[0].product >= 0 || lines[1].product >= 0 ? &*building : nullptr;
}

bool set_production(const World& world, const ObjectLookup& lookup, int island, int x, int y, std::uint16_t id,
                    ProductionPolicy policy) {
    const auto* site = production_site(world, lookup, island, x, y, id);
    if (!site) return false;
    const auto lines = production_lines(*lookup(id), world.ware_types, world.economy->economy_rules);
    if (lines[0].product < 0) policy.primary = true;
    if (lines[1].product < 0) policy.secondary = true;
    if (site->production == policy) return true;
    for (auto& building : world.islands[static_cast<std::size_t>(island)].buildings) {
        if (building.id == id && building.x == x && building.y == y) {
            building.production = policy;
            building.production_state = {};
            building.production_issue = {};
        }
    }
    return true;
}

bool set_selling(const World& world, int city, int ware, int keep) {
    const int human = human_player(world.players);
    if (human < 0 || city < 0 || static_cast<std::size_t>(city) >= world.cities.size() || ware < 0 ||
        static_cast<std::size_t>(ware) >= world.ware_types.size()) {
        return false;
    }
    auto& c = world.cities[static_cast<std::size_t>(city)];
    if (c.player != world.players[static_cast<std::size_t>(human)].number) return false;
    if (keep < 0) {
        c.selling.erase(ware);
    } else {
        c.selling[ware] = keep;
        c.buying.erase(ware);
    }
    return true;
}

bool set_buying(const World& world, int city, int ware, int up_to) {
    // The same checks as selling: a city of the human player, a ware of the scenario.
    if (!set_selling(world, city, ware, -1)) return false;
    auto& c = world.cities[static_cast<std::size_t>(city)];
    if (up_to < 0) {
        c.buying.erase(ware);
    } else {
        c.buying[ware] = up_to;
    }
    return true;
}

std::string format_savegame(const std::string& scenario, const std::vector<Action>& actions, EconomyRules economy_rules) {
    std::ostringstream out;
    out << "a1503-save " << static_cast<int>(economy_rules) << "\n";
    out << "scenario " << scenario << "\n";
    for (const auto& a : actions) {
        if (a.kind == Action::Kind::Build || a.kind == Action::Kind::Found || a.kind == Action::Kind::Market) {
            const char* verb = a.kind == Action::Kind::Found ? "found " : a.kind == Action::Kind::Market ? "market " : "build ";
            out << verb
                << a.island << " " << a.id << " " << a.x << " " << a.y << " " << a.rotation << "\n";
        } else if (a.kind == Action::Kind::Wait) {
            out << "wait " << a.seconds << "\n";
        } else if (const auto topic = research_topic(a.kind)) {
            out << research_command(*topic) << " " << a.city << "\n";
        } else if (a.kind == Action::Kind::UpgradeWarehouse) {
            out << "upgrade_warehouse " << a.island << " " << a.id << " " << a.x << " " << a.y << "\n";
        } else if (a.kind == Action::Kind::Sail) {
            out << "sail " << a.unit << " " << a.x << " " << a.y << "\n";
        } else if (a.kind == Action::Kind::Load || a.kind == Action::Kind::Unload) {
            out << (a.kind == Action::Kind::Load ? "load " : "unload ") << a.unit << " " << a.ware << " " << a.keep << "\n";
        } else if (a.kind == Action::Kind::Sell || a.kind == Action::Kind::Buy) {
            out << (a.kind == Action::Kind::Sell ? "sell " : "buy ") << a.city << " " << a.ware << " " << a.keep << "\n";
        } else if (a.kind == Action::Kind::ClearArea) {
            out << "clear_area " << a.island << " " << a.x << " " << a.y << " " << a.end_x << " " << a.end_y << "\n";
        } else if (a.kind == Action::Kind::SetProduction) {
            out << "production " << a.island << " " << a.id << " " << a.x << " " << a.y << " "
                << a.production.paused << " " << a.production.primary << " " << a.production.secondary << "\n";
        } else if (a.kind == Action::Kind::StartTradeRoute) {
            out << "ship_trade " << a.unit << " " << a.trade.source << " " << a.trade.destination << " "
                << a.trade.ware << " " << a.trade.tons << "\n";
        } else if (a.kind == Action::Kind::StartTradePlan) {
            out << "ship_plan " << a.unit << " " << a.plan.size();
            for (const auto& stop : a.plan) {
                std::size_t goods = 0;
                for (const auto& action : stop.actions) goods += action.size();
                out << "  " << stop.city << " " << goods;
                for (std::size_t k = 0; k < stop.actions.size(); ++k) {
                    for (const auto& good : stop.actions[k]) out << " " << k << " " << good.ware << " " << good.tons;
                }
            }
            out << "\n";
        } else if (a.kind == Action::Kind::StopTradeRoute) {
            out << "stop_ship_trade " << a.unit << "\n";
        } else if (a.kind == Action::Kind::BuildShip) {
            out << "build_ship " << a.island << " " << a.x << " " << a.y << " " << a.figure << "\n";
        } else if (a.kind == Action::Kind::CancelShip) {
            out << "cancel_ship " << a.island << " " << a.x << " " << a.y << "\n";
        } else if (a.kind == Action::Kind::Jettison) {
            out << "jettison " << a.unit << "\n";
        } else if (a.kind == Action::Kind::RenameShip) {
            out << "rename_ship " << a.unit << " " << a.name << "\n";
        } else if (a.kind == Action::Kind::PauseTradeRoute || a.kind == Action::Kind::ResumeTradeRoute) {
            out << (a.kind == Action::Kind::PauseTradeRoute ? "pause_ship_trade " : "resume_ship_trade ") << a.unit << "\n";
        } else {
            out << "demolish " << a.island << " " << a.x << " " << a.y << "\n";
        }
    }
    return out.str();
}

namespace {

// The rest of a ship_plan line; the world's limits (cities, wares, holds) are checked when it starts.
bool read_trade_plan(std::istream& words, Action& a) {
    int stops = 0;
    if (!(words >> a.unit >> stops) || a.unit < 0 || stops < 2 || stops > kTradeStops) return false;
    for (int i = 0; i < stops; ++i) {
        TradeStop stop;
        int goods = 0;
        if (!(words >> stop.city >> goods) || stop.city < 0 || goods < 0 || goods > kTradeActions * kTradeGoods) return false;
        for (int g = 0; g < goods; ++g) {
            int action = 0;
            TradeGood good;
            if (!(words >> action >> good.ware >> good.tons) || action < 0 || action >= kTradeActions ||
                good.ware < 0 || good.tons <= 0) return false;
            auto& list = stop.actions[static_cast<std::size_t>(action)];
            if (list.size() >= static_cast<std::size_t>(kTradeGoods)) return false;
            list.push_back(good);
        }
        a.plan.push_back(std::move(stop));
    }
    return true;
}

}  // namespace

std::vector<Action> parse_savegame(std::string_view text, std::string& scenario, EconomyRules* economy_rules) {
    std::istringstream in{std::string(text)};
    std::string line;
    if (!std::getline(in, line)) throw FormatError("not an a1503 savegame");
    if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    constexpr std::string_view prefix = "a1503-save ";
    if (!line.starts_with(prefix) || line.size() == prefix.size() || line[prefix.size()] == '0') {
        throw FormatError("not an a1503 savegame");
    }
    int version = 0;
    const auto [end, error] = std::from_chars(line.data() + prefix.size(), line.data() + line.size(), version);
    if (error != std::errc{} || end != line.data() + line.size()) throw FormatError("invalid a1503 save version");
    if (version < static_cast<int>(EconomyRules::SharedStock) || version > static_cast<int>(EconomyRules::Shipyards)) {
        throw FormatError("unsupported a1503 save version " + std::to_string(version));
    }
    const auto rules = static_cast<EconomyRules>(version);
    std::vector<Action> actions;
    std::string source;
    std::size_t number = 1;
    while (std::getline(in, line)) {
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string word;
        if (!(words >> word) || word.starts_with('#')) continue;
        const auto invalid = [&] {
            return FormatError("savegame line " + std::to_string(number) + ": " + line);
        };
        if (word == "scenario") {
            if (!source.empty() || !actions.empty()) throw invalid();
            std::getline(words >> std::ws, source);
            const auto last = source.find_last_not_of(" \t");
            if (last == std::string::npos) throw invalid();
            source.resize(last + 1);
            continue;
        }
        if (source.empty()) throw invalid();
        Action a;
        int id = 0;
        int paused = 0, primary = 0, secondary = 0;
        if ((word == "build" || word == "found" || word == "market") && (words >> a.island >> id >> a.x >> a.y >> a.rotation)) {
            if (id <= 0 || id > std::numeric_limits<std::uint16_t>::max() || a.island < 0) throw invalid();
            a.kind = word == "found" ? Action::Kind::Found : word == "market" ? Action::Kind::Market : Action::Kind::Build;
            a.id = static_cast<std::uint16_t>(id);
        } else if (word == "demolish" && (words >> a.island >> a.x >> a.y)) {
            a.kind = Action::Kind::Demolish;
        } else if (word == "clear_area" && (words >> a.island >> a.x >> a.y >> a.end_x >> a.end_y)) {
            a.kind = Action::Kind::ClearArea;
        } else if (word == "production" && (words >> a.island >> id >> a.x >> a.y >> paused >> primary >> secondary) &&
                   id > 0 && id <= 65535 && paused >= 0 && paused <= 1 && primary >= 0 && primary <= 1 &&
                   secondary >= 0 && secondary <= 1) {
            a.kind = Action::Kind::SetProduction;
            a.id = static_cast<std::uint16_t>(id);
            a.production = {paused != 0, primary != 0, secondary != 0};
        } else if (word == "sail" && (words >> a.unit >> a.x >> a.y) && a.unit >= 0) {
            a.kind = Action::Kind::Sail;
        } else if (word == "ship_trade" && (words >> a.unit >> a.trade.source >> a.trade.destination >> a.trade.ware >> a.trade.tons) &&
                   a.unit >= 0 && a.trade.source >= 0 && a.trade.destination >= 0 &&
                   a.trade.source != a.trade.destination && a.trade.ware >= 0 && a.trade.tons > 0 && (rules >= EconomyRules::ShipCapacity || a.trade.tons <= kHoldTons)) {
            a.kind = Action::Kind::StartTradeRoute;
        } else if (word == "ship_plan" && rules >= EconomyRules::TradePlans && read_trade_plan(words, a)) {
            a.kind = Action::Kind::StartTradePlan;
        } else if (word == "build_ship" && rules >= EconomyRules::Shipyards && (words >> a.island >> a.x >> a.y >> id) &&
                   a.island >= 0 && id > 0 && id <= 65535) {
            a.kind = Action::Kind::BuildShip;
            a.figure = static_cast<std::uint32_t>(id);
        } else if (word == "cancel_ship" && rules >= EconomyRules::Shipyards && (words >> a.island >> a.x >> a.y) && a.island >= 0) {
            a.kind = Action::Kind::CancelShip;
        } else if (word == "jettison" && rules >= EconomyRules::Shipyards && (words >> a.unit) && a.unit >= 0) {
            a.kind = Action::Kind::Jettison;
        } else if (word == "rename_ship" && rules >= EconomyRules::Shipyards && (words >> a.unit) && a.unit >= 0) {
            a.kind = Action::Kind::RenameShip;
            std::string rest;
            std::getline(words, rest);
            a.name = clean_ship_name(std::string_view(rest).substr(0, rest.find('#')));
            if (a.name.empty()) throw invalid();
            actions.push_back(std::move(a));
            continue;
        } else if (word == "stop_ship_trade" && (words >> a.unit) && a.unit >= 0) {
            a.kind = Action::Kind::StopTradeRoute;
        } else if ((word == "pause_ship_trade" || word == "resume_ship_trade") && (words >> a.unit) &&
                   a.unit >= 0 && rules >= EconomyRules::TradeContinuity) {
            a.kind = word == "pause_ship_trade" ? Action::Kind::PauseTradeRoute : Action::Kind::ResumeTradeRoute;
        } else if ((word == "load" || word == "unload") && (words >> a.unit >> a.ware >> a.keep) && a.unit >= 0 && a.keep > 0) {
            a.kind = word == "load" ? Action::Kind::Load : Action::Kind::Unload;
        } else if (word == "wait" && (words >> a.seconds) && a.seconds >= 0) {
            a.kind = Action::Kind::Wait;
        } else if (word == "upgrade_warehouse" && (words >> a.island >> id >> a.x >> a.y) && (id == 1304 || id == 1306)) {
            a.kind = Action::Kind::UpgradeWarehouse;
            a.id = static_cast<std::uint16_t>(id);
        } else if ((word == "sell" || word == "buy") && (words >> a.city >> a.ware >> a.keep) && a.keep >= -1) {
            a.kind = word == "sell" ? Action::Kind::Sell : Action::Kind::Buy;
        } else {
            const auto topic = research_topic(std::string_view(word));
            if (!topic || !research_available(rules, *topic) || !(words >> a.city) || a.city < 0) {
                throw invalid();
            }
            a.kind = research_action(*topic);
        }
        std::string suffix;
        if (words >> suffix && !suffix.starts_with('#')) throw invalid();
        actions.push_back(a);
    }
    if (source.empty()) throw FormatError("savegame without scenario");
    scenario = std::move(source);
    if (economy_rules) *economy_rules = rules;
    return actions;
}

std::int64_t savegame_seconds(const std::vector<Action>& actions) {
    std::int64_t seconds = 0;
    for (const auto& action : actions) {
        if (action.kind == Action::Kind::Wait) seconds += action.seconds;
    }
    return seconds;
}

std::vector<Action> compact_savegame(const std::vector<Action>& actions) {
    std::vector<Action> compact;
    compact.reserve(actions.size());
    for (const auto& action : actions) {
        if (action.kind == Action::Kind::Wait) {
            if (action.seconds == 0) continue;
            if (!compact.empty() && compact.back().kind == Action::Kind::Wait &&
                action.seconds > 0 && compact.back().seconds >= 0 &&
                action.seconds <= std::numeric_limits<int>::max() - compact.back().seconds) {
                compact.back().seconds += action.seconds;
                continue;
            }
        }
        compact.push_back(action);
    }
    return compact;
}

bool order_sail(const World& world, int unit, float x, float y) {
    if (!world.units || unit < 0 || static_cast<std::size_t>(unit) >= world.units->size()) return false;
    auto& u = (*world.units)[static_cast<std::size_t>(unit)];
    if (u.kind != UnitKind::Ship) return false;
    auto route = find_route(world, u.x, u.y, x, y);
    if (route.empty()) return false;
    u.trade.reset();
    u.route = std::move(route);
    return true;
}

RoadLine build_road_line(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                         std::uint16_t id, int island, int x0, int y0, int x1, int y1, bool alternate_turn,
                         int single_rotation) {
    RoadLine line;
    const auto* road = lookup(id);
    if (!road || !is_road(*road)) {
        line.refusal = Refusal::NotABuilding;
        return line;
    }
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) {
        line.refusal = Refusal::OutsideIsland;
        return line;
    }
    const auto& land = world.islands[static_cast<std::size_t>(island)];
    const auto inside = [&](int x, int y) { return x >= 0 && x < land.width && y >= 0 && y < land.height; };
    if (!inside(x0, y0) || !inside(x1, y1)) {
        line.refusal = Refusal::OutsideIsland;
        return line;
    }
    std::vector<std::pair<int, int>> path{{x0, y0}};
    const auto leg = [&](bool across) {
        auto [x, y] = path.back();
        while (across ? x != x1 : y != y1) {
            if (across) x += x < x1 ? 1 : -1;
            else y += y < y1 ? 1 : -1;
            path.emplace_back(x, y);
        }
    };
    const bool x_first = (std::abs(x1 - x0) >= std::abs(y1 - y0)) != alternate_turn;
    leg(x_first);
    leg(!x_first);

    std::set<std::pair<int, int>> finished;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto [x, y] = path[i];
        if (finished.contains(path[i])) continue;
        if (line.refusal != Refusal::None) {
            line.fields.push_back({x, y, -1, RoadLineState::Blocked});
            continue;
        }
        // Look both ways so a bridge is reused only along its deck.
        const auto along_bridge = [&](int rotation) {
            const auto along = [&](std::pair<int, int> other) {
                return rotation & 1 ? other.first == x : other.second == y;
            };
            return (i == 0 || along(path[i - 1])) && (i + 1 == path.size() || along(path[i + 1]));
        };
        if (const auto at = building_covering(land, lookup, x, y)) {
            const auto& existing = land.buildings[*at];
            const auto* info = lookup(existing.id);
            if (info && (is_road(*info) || info->kind == "PIER" ||
                         (info->kind == "BRUECKE" && along_bridge(existing.rotation)))) {
                line.fields.push_back({x, y, is_road(*info) ? -1 : existing.height, RoadLineState::Existing});
                continue;
            }
        }
        const auto [nx, ny] = i + 1 < path.size() ? path[i + 1] : std::pair{x, y};
        const auto [px, py] = i > 0 ? path[i - 1] : std::pair{x, y};
        const int dx = i + 1 < path.size() ? nx - x : x - px;
        const int dy = i + 1 < path.size() ? ny - y : y - py;
        const int direction = path.size() == 1 ? single_rotation & 3 : dx > 0 ? 2 : dy > 0 ? 1 : dy < 0 ? 3 : 0;
        if (path.size() > 1 && land.height_at(x, y) < BridgeSpan::deck_height) {
            const auto crossing = check_build(world, lookup, *road, island, x, y, direction);
            if (crossing.ok() && !crossing.bridge.empty()) {
                const auto rotation = crossing.bridge.front().rotation;
                const auto turn_in_water = std::ranges::any_of(crossing.bridge, [&](const IslandObject& piece) {
                    const auto at = std::find(path.begin() + static_cast<std::ptrdiff_t>(i), path.end(), std::pair{piece.x, piece.y});
                    if (at == path.end()) return false;
                    const auto along = [&](std::pair<int, int> next) {
                        return rotation & 1 ? next.first == piece.x : next.second == piece.y;
                    };
                    return (at != path.begin() && !along(*(at - 1))) ||
                           (at + 1 != path.end() && !along(*(at + 1)));
                });
                if (turn_in_water) {
                    line.refusal = Refusal::Bridge;
                    line.fields.push_back({x, y, -1, RoadLineState::Blocked});
                    continue;
                }
            }
        }
        const auto check = build(world, lookup, all_ids, id, island, x, y, direction);
        if (!check.ok()) {
            line.refusal = check.placement.refusal;
            line.missing = check.missing;
            line.fields.push_back({x, y, -1, RoadLineState::Blocked});
            continue;
        }
        const int rotation = !check.bridge.empty() ? check.bridge.front().rotation :
                             check.placement.pier_rotation >= 0 ? check.placement.pier_rotation : direction;
        line.actions.push_back({Action::Kind::Build, check.id, island, x, y, rotation});
        const auto price = check.bridge.empty() ? costs(*lookup(check.id)) : check.bridge_cost;
        line.cost.gold += price.gold;
        for (std::size_t k = 0; k < price.materials.size(); ++k) line.cost.materials[k] += price.materials[k];
        if (check.bridge.empty()) {
            line.fields.push_back({x, y, check.placement.pier_rotation < 0 ? -1 : BridgeSpan::deck_height});
        } else {
            for (const auto& piece : check.bridge) {
                line.fields.push_back({piece.x, piece.y, piece.height});
                finished.emplace(piece.x, piece.y);
            }
        }
    }
    return line;
}

namespace {

std::vector<Island> preview_islands(const World& world, int island) {
    // Only the island receiving the road needs terrain and plants. Other cities supply population
    // for unlock rules through their existing buildings.
    std::vector<Island> islands(world.islands.size());
    for (std::size_t i = 0; i < islands.size(); ++i) {
        if (static_cast<int>(i) == island) islands[i] = world.islands[i];
        else islands[i].buildings = world.islands[i].buildings;
    }
    return islands;
}

}  // namespace

RoadLine preview_road_line(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                           std::uint16_t id, int island, int x0, int y0, int x1, int y1, bool alternate_turn,
                           int single_rotation) {
    auto islands = preview_islands(world, island);
    auto cities = world.cities;
    auto players = world.players;
    const World preview{islands, cities, players, world.ware_types, world.city_names, nullptr,
                        world.classes, world.object_ids, world.economy, world.width, world.height};
    return build_road_line(preview, lookup, all_ids, id, island, x0, y0, x1, y1, alternate_turn, single_rotation);
}

bool is_planting_tool(const AnlageInfo& object) {
    return object.kind == "ROHSTWACHS" && object.id != 10 && object.size_x == 1 && object.size_y == 1;
}

PlantArea plant_area(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                     std::uint16_t id, int island, const Footprint& area) {
    PlantArea result;
    const auto* plant = lookup(id);
    if (!plant || !is_planting_tool(*plant)) {
        result.refusal = Refusal::NotABuilding;
        return result;
    }
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) {
        result.refusal = Refusal::OutsideIsland;
        return result;
    }
    const auto& ground = world.islands[static_cast<std::size_t>(island)];
    if (area.x < 0 || area.y < 0 || area.width < 1 || area.height < 1 ||
        area.width > ground.width - area.x || area.height > ground.height - area.y) {
        result.refusal = Refusal::OutsideIsland;
        return result;
    }
    const auto price = costs(*plant);
    for (int y = area.y; y < area.y + area.height; ++y) {
        for (int x = area.x; x < area.x + area.width; ++x) {
            const auto refusal = owning_city(world, island, {x, y, 1, 1}) < 0 ? Refusal::NotYourLand :
                build(world, lookup, all_ids, id, island, x, y, 0).placement.refusal;
            if (refusal != Refusal::None) {
                ++result.skipped;
                if (result.refusal == Refusal::None) result.refusal = refusal;
                continue;
            }
            result.actions.push_back({Action::Kind::Build, id, island, x, y});
            result.cost.gold += price.gold;
            for (std::size_t k = 0; k < price.materials.size(); ++k) result.cost.materials[k] += price.materials[k];
        }
    }
    return result;
}

PlantArea preview_plant_area(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                             std::uint16_t id, int island, const Footprint& area) {
    auto islands = preview_islands(world, island);
    auto cities = world.cities;
    auto players = world.players;
    const World preview{islands, cities, players, world.ware_types, world.city_names, nullptr,
                        world.classes, world.object_ids, world.economy, world.width, world.height};
    return plant_area(preview, lookup, all_ids, id, island, area);
}

std::size_t replay(const World& scenario, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                   const std::vector<Action>& actions, Economy* economy, StepReport* last_step) {
    World world = scenario;
    if (economy) world.economy = economy;
    for (const auto& a : actions) {
        if (a.kind == Action::Kind::BuildShip && !find_ship_type(world, a.figure)) {
            throw FormatError("the savegame builds ship type " + std::to_string(a.figure) + ", which Figuren.dat does not have");
        }
    }
    std::size_t done = 0;
    // The scenario's houses are full before the player does anything.
    if (economy && !economy->settled) settle(*economy, world, lookup);
    for (const auto& a : actions) {
        if (a.kind == Action::Kind::Wait) {
            if (!economy) continue;
            for (int s = 0; s < a.seconds; ++s) {
                const auto report = step(*economy, world, lookup);
                if (last_step) *last_step = report;
            }
            ++done;
            continue;
        }
        if (a.kind == Action::Kind::Sail) {
            if (order_sail(world, a.unit, static_cast<float>(a.x) + 0.5f, static_cast<float>(a.y) + 0.5f)) ++done;
            continue;
        }
        if (a.kind == Action::Kind::StartTradeRoute || a.kind == Action::Kind::StopTradeRoute) {
            const bool ok = a.kind == Action::Kind::StartTradeRoute
                ? start_trade_route(world, lookup, a.unit, a.trade) == TradeRouteResult::Started
                : stop_trade_route(world, a.unit);
            if (ok) ++done;
            continue;
        }
        if (a.kind == Action::Kind::StartTradePlan) {
            if (start_trade_plan(world, lookup, a.unit, a.plan) == TradeRouteResult::Started) ++done;
            continue;
        }
        if (a.kind == Action::Kind::BuildShip || a.kind == Action::Kind::CancelShip) {
            const bool ok = economy && (a.kind == Action::Kind::BuildShip
                ? order_ship(*economy, world, lookup, a.island, a.x, a.y, a.figure)
                : cancel_ship(*economy, world, lookup, a.island, a.x, a.y));
            if (ok) ++done;
            continue;
        }
        if (a.kind == Action::Kind::Jettison || a.kind == Action::Kind::RenameShip) {
            if (a.kind == Action::Kind::Jettison ? jettison(world, a.unit) > 0 : rename_ship(world, a.unit, a.name)) ++done;
            continue;
        }
        if (a.kind == Action::Kind::PauseTradeRoute || a.kind == Action::Kind::ResumeTradeRoute) {
            const bool ok = a.kind == Action::Kind::PauseTradeRoute ? pause_trade_route(world, a.unit) : resume_trade_route(world, a.unit);
            if (ok) ++done;
            continue;
        }
        if (const auto research = research_topic(a.kind)) {
            if (economy && start_research(*economy, world, lookup, a.city, *research)) ++done;
            continue;
        }
        if (a.kind == Action::Kind::UpgradeWarehouse) {
            if (a.id && upgrade_warehouse(world, lookup, a.island, a.x, a.y, a.id).ok()) ++done;
            continue;
        }
        if (a.kind == Action::Kind::ClearArea) {
            if (a.island < 0 || static_cast<std::size_t>(a.island) >= world.islands.size()) continue;
            const auto& island = world.islands[static_cast<std::size_t>(a.island)];
            const int left = std::min(a.x, a.end_x), top = std::min(a.y, a.end_y);
            const int right = std::max(a.x, a.end_x), bottom = std::max(a.y, a.end_y);
            if (left < 0 || top < 0 || right >= island.width || bottom >= island.height) continue;
            if (!clear_area(world, lookup, all_ids, a.island, {left, top, right - left + 1, bottom - top + 1}).empty()) ++done;
            continue;
        }
        if (a.kind == Action::Kind::SetProduction) {
            if (set_production(world, lookup, a.island, a.x, a.y, a.id, a.production)) ++done;
            continue;
        }
        if (a.kind == Action::Kind::Load || a.kind == Action::Kind::Unload) {
            const int moved = a.kind == Action::Kind::Load ? load(world, lookup, a.unit, a.ware, a.keep) : unload(world, lookup, a.unit, a.ware, a.keep);
            if (moved > 0) ++done;
            continue;
        }
        if (a.kind == Action::Kind::Build || a.kind == Action::Kind::Found || a.kind == Action::Kind::Market) {
            const auto mode = a.kind == Action::Kind::Found ? BuildMode::FoundingReplay :
                              a.kind == Action::Kind::Market ? BuildMode::MarketReplay : BuildMode::LegacyReplay;
            if (build(world, lookup, all_ids, a.id, a.island, a.x, a.y, a.rotation, mode).ok()) ++done;
            continue;
        }
        const bool ok = a.kind == Action::Kind::Sell    ? set_selling(world, a.city, a.ware, a.keep)
                        : a.kind == Action::Kind::Buy   ? set_buying(world, a.city, a.ware, a.keep)
                                                        : demolish(world, lookup, all_ids, a.island, a.x, a.y).ok;
        if (ok) ++done;
    }
    return done;
}

}  // namespace a1503::assets
