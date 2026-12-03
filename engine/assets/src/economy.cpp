// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/economy.hpp"

#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/shipyards.hpp"
#include "a1503/assets/terrain.hpp"
#include "foot_routes.hpp"
#include "fires.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>
#include <string_view>

namespace a1503::assets {

bool is_research_building(const AnlageInfo& object) { return object.kind == "SCHULE" || object.kind == "HOCHSCHULE"; }

namespace {

struct ResearchDefinition {
    const char* name;
    EconomyRules since;
    Action::Kind action;
    std::string_view command;
    ResearchCost cost;
    bool university = false;
    std::optional<ResearchTopic> prerequisite = std::nullopt;
};

constexpr std::array<ResearchDefinition, kResearchTopics.size()> kResearch{{
    {"Stone bridge", EconomyRules::SharedStock, Action::Kind::ResearchStoneBridge, "research_stone_bridge",
     {kStoneBridgeKnowledge, kStoneBridgeResearchGold, kStoneBridgeResearchSeconds}},
    {"Weaving mill", EconomyRules::ResearchUnlocks, Action::Kind::ResearchWeavingMill, "research_weaving_mill", {20, 300, 60}},
    {"Large ore mine", EconomyRules::MiningResearch, Action::Kind::ResearchLargeOreMine, "research_large_ore_mine", {40, 500, 60}},
    {"Well", EconomyRules::CivicResearch, Action::Kind::ResearchWell, "research_well", {5, 50, 60}},
    {"Deep well", EconomyRules::CivicResearch, Action::Kind::ResearchDeepWell, "research_deep_well", {20, 200, 60}, true, ResearchTopic::Well},
    {"Fire brigade", EconomyRules::CivicResearch, Action::Kind::ResearchFireBrigade, "research_fire_brigade", {5, 50, 60}, false, ResearchTopic::Well},
    {"Library", EconomyRules::CivicResearch, Action::Kind::ResearchLibrary, "research_library", {60, 2000, 60}, true},
    {"Doctor", EconomyRules::CityHealth, Action::Kind::ResearchDoctor, "research_doctor", {50, 200, 60}},
    {"Faster healing", EconomyRules::CityHealth, Action::Kind::ResearchFasterHealing, "research_faster_healing",
     {60, 500, 60}, true, ResearchTopic::Doctor},
    {"Medium trader", EconomyRules::Shipyards, Action::Kind::ResearchMediumTrader, "research_medium_trader", {25, 400, 60}},
    {"Large trader", EconomyRules::Shipyards, Action::Kind::ResearchLargeTrader, "research_large_trader",
     {50, 800, 60}, false, ResearchTopic::MediumTrader},
}};

const ResearchDefinition& research_definition(ResearchTopic topic) {
    return kResearch[static_cast<std::size_t>(topic)];
}

// A single completed building grants the bonus across the player's settlements.
bool has_library(const World& world, const ObjectLookup& lookup) {
    const int human = human_player(world.players);
    if (human < 0) return false;
    const int player = world.players[static_cast<std::size_t>(human)].number;
    for (const auto& city : world.cities) {
        if (city.player != player || city.island < 0 || static_cast<std::size_t>(city.island) >= world.islands.size()) continue;
        for (const auto& b : world.islands[static_cast<std::size_t>(city.island)].buildings) {
            if (b.id == 1378 && city.owns(b.x, b.y)) {
                const auto* info = lookup(b.id);
                if (info && info->kind == "BIBLIOTHEK") return true;
            }
        }
    }
    return false;
}

int knowledge_capacity(const BGruppen& classes, const std::vector<double>& inhabitants, bool university, bool library) {
    int capacity = 0;
    for (const auto& [name, points] : classes.knowledge_caps) {
        if (!university && points > 50) continue;
        const auto level = classes.levels.find(name);
        if (level == classes.levels.end() || level->second.people < 0) continue;
        double population = 0;
        for (auto i = static_cast<std::size_t>(level->second.people); i < inhabitants.size(); ++i) {
            if (classes.classes[i].name != "ARISTOKRATEN") population += inhabitants[i];
        }
        if (population + 1e-6 >= level->second.inhabitants) capacity = std::max(capacity, points);
    }
    return library && capacity > 0 ? capacity + 10 : capacity;
}

int ware_id(std::string_view name, const std::vector<std::string>& ware_types) {
    if (name.empty() || name == "UNUSED" || name == "ALL") return -1;
    const auto it = std::find(ware_types.begin(), ware_types.end(), name);
    return it == ware_types.end() ? -1 : static_cast<int>(it - ware_types.begin());
}

using HouseKey = std::tuple<int, int, int, int>;

// Taxes per inhabitant per minute (our rule, see economy.hpp).
double tax_rate(std::string_view people) {
    if (people == "PIONIER") return 0.4;
    if (people == "SIEDLER") return 0.7;
    if (people == "BUERGER") return 1.1;
    if (people == "KAUFLEUTE") return 2.0;
    if (people == "ARISTOKRATEN") return 2.5;
    return 0;
}

// Whether a building of PRODTYPE `kind` meets the need for building `need`.
bool meets(std::string_view need, std::string_view kind) {
    if (need == "WIRTSHAUS") return kind == "WIRT";
    if (need == "THEATER") return kind == "BADEHAUS";  // the theatre's PRODTYPE
    if (need == "PARK") return kind == "PAVILLION" || kind == "ZIERDE";
    return need == kind;
}

int mood_from(const std::vector<int>& table, double share) {
    if (table.empty()) return 0;
    const auto at = static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(share * 20)), 0, 20));
    return std::clamp(table[std::min(at, table.size() - 1)], -2, 2);
}

struct House {
    HouseKey key;
    const PeopleClass* people;
};

// Houses in city `city`, each once.
std::vector<House> houses_of(const World& world, const ObjectLookup& lookup, int city) {
    std::vector<House> out;
    if (!world.classes || city < 0 || static_cast<std::size_t>(city) >= world.cities.size()) return out;
    const auto& c = world.cities[static_cast<std::size_t>(city)];
    if (c.island < 0 || static_cast<std::size_t>(c.island) >= world.islands.size()) return out;
    std::set<HouseKey> seen;
    for (const auto& b : world.islands[static_cast<std::size_t>(c.island)].buildings) {
        const AnlageInfo* object = lookup(b.id);
        if (!object || !c.owns(b.x, b.y)) continue;
        const auto* people = world.classes->find_class(object->kind);
        if (!people) continue;
        const HouseKey key{c.island, b.x, b.y, b.id};
        if (seen.insert(key).second) out.push_back(House{key, people});
    }
    return out;
}

std::vector<int> human_cities(const World& world) {
    std::vector<int> out;
    const int human = human_player(world.players);
    if (human < 0) return out;
    for (std::size_t i = 0; i < world.cities.size(); ++i) {
        if (world.cities[i].player == world.players[static_cast<std::size_t>(human)].number) out.push_back(static_cast<int>(i));
    }
    return out;
}

// What rising to the next class costs (tools, wood, bricks): the game's published figures.
struct Rise {
    const char* from;
    const char* to;
    int tools, wood, bricks;
};
constexpr Rise kRises[] = {
    {"PIONIER", "SIEDLER", 1, 4, 0}, {"SIEDLER", "BUERGER", 2, 2, 4}, {"BUERGER", "KAUFLEUTE", 5, 5, 4}};

const Rise* rise_from(std::string_view name) {
    const auto rule = std::ranges::find_if(kRises, [&](const Rise& rise) { return name == rise.from; });
    return rule == std::end(kRises) ? nullptr : rule;
}

std::array<int, 4> rise_cost(const Rise& rule) { return {rule.tools, rule.wood, rule.bricks, 0}; }

std::array<int, 4> rise_shortage(const City& city, const Rise& rule, const std::array<int, 4>& wares) {
    auto shortage = rise_cost(rule);
    for (std::size_t i = 0; i < shortage.size(); ++i) {
        const int ware = wares[i];
        const int held = ware >= 0 && static_cast<std::size_t>(ware) < city.stock.size() ? city.stock[static_cast<std::size_t>(ware)] : 0;
        shortage[i] = std::max(0, shortage[i] - std::max(0, held));
    }
    return shortage;
}

bool meets_upgrade_need(std::optional<double> supply) { return supply && *supply >= 0.5; }

std::optional<double> city_supply(const Economy& economy, int city, const std::string& name) {
    const auto it = economy.supply.find({city, name});
    return it == economy.supply.end() ? std::nullopt : std::optional{it->second};
}

bool full_house(double residents, int capacity) { return residents >= capacity - 1e-6; }

// Turns the house `key` into one of class `kind` (the European 4x4 houses of Anlagen.dat, ids below
// 3000; which one by its place), keeping its inhabitants. False if the class has no such house.
bool rebuild(Economy& economy, const World& world, const ObjectLookup& lookup, const HouseKey& key, std::string_view kind) {
    const auto [island, x, y, old_id] = key;
    if (world.islands[static_cast<std::size_t>(island)].fires.contains({x, y})) return false;
    const auto& buildings = world.islands[static_cast<std::size_t>(island)].buildings;
    if (economy.economy_rules >= EconomyRules::CityHealth &&
        std::ranges::any_of(buildings, [&](const IslandObject& b) {
            return b.x == x && b.y == y && b.id == old_id && b.illness_seconds > 0;
        })) return false;
    std::vector<std::uint16_t> houses;
    for (const auto id : *world.object_ids) {
        const AnlageInfo* o = lookup(id);
        if (o && o->kind == kind && id < 3000 && o->size_x == 4 && o->size_y == 4) houses.push_back(id);
    }
    if (houses.empty()) return false;
    const auto id = houses[static_cast<std::size_t>(x * 7 + y * 13) % houses.size()];
    for (auto& b : world.islands[static_cast<std::size_t>(island)].buildings) {
        if (b.x == x && b.y == y && b.id == old_id) b.id = id;
    }
    double people = 1;
    if (const auto it = economy.inhabitants.find(key); it != economy.inhabitants.end()) {
        people = it->second;
        economy.inhabitants.erase(it);
    }
    economy.inhabitants[{island, x, y, static_cast<int>(id)}] = people;
    return true;
}

// At most one house of a furious class (mood -2) that has lost so many inhabitants that they fit
// the class below falls back to it (economy.hpp).
void fall(Economy& economy, const World& world, const ObjectLookup& lookup, const std::vector<House>& houses,
          const std::map<const PeopleClass*, int>& moods, StepReport& report) {
    if (!world.object_ids) return;
    for (const auto& h : houses) {
        if (h.people->no_downgrade) continue;
        const Rise* r = nullptr;
        for (const auto& candidate : kRises) {
            if (h.people->name == candidate.to) r = &candidate;
        }
        const PeopleClass* below = r ? world.classes->find_class(r->from) : nullptr;
        if (!below) continue;
        const auto mood = moods.find(h.people);
        if (mood == moods.end() || mood->second > -2) continue;
        const auto count = economy.inhabitants.find(h.key);
        if (count == economy.inhabitants.end() || count->second > below->max_inhabitants + 1e-6) continue;
        if (!rebuild(economy, world, lookup, h.key, r->from)) continue;
        ++report.fallen;
        return;  // one a second
    }
}

// At most one full, happy house of the city whose class has all it needs rises (economy.hpp).
void rise(Economy& economy, const World& world, const ObjectLookup& lookup, int ci, const std::vector<House>& houses,
          const std::map<const PeopleClass*, int>& moods, StepReport& report) {
    if (!world.object_ids) return;
    auto& city = world.cities[static_cast<std::size_t>(ci)];
    const auto wares = material_wares(world.ware_types);
    for (const auto& h : houses) {
        const auto* r = rise_from(h.people->name);
        if (!r) continue;
        const auto mood = moods.find(h.people);
        if (mood == moods.end() || mood->second < 1) continue;
        const auto count = economy.inhabitants.find(h.key);
        if (count == economy.inhabitants.end() || !full_house(count->second, h.people->max_inhabitants)) continue;
        if (!std::ranges::all_of(h.people->needs, [&](const Need& need) { return meets_upgrade_need(city_supply(economy, ci, need.ware)); })) continue;
        if (rise_shortage(city, *r, wares) != std::array<int, 4>{}) continue;
        if (!rebuild(economy, world, lookup, h.key, r->to)) continue;
        const auto price = rise_cost(*r);
        for (std::size_t i = 0; i < price.size(); ++i) {
            if (price[i] > 0) city.stock[static_cast<std::size_t>(wares[i])] -= price[i];
        }
        ++report.risen;
        return;  // one a second
    }
}

struct PlacedBuilding {
    const AnlageInfo* object;
    Footprint where;
    IslandObject* record;
};

using HouseSites = std::map<HouseKey, std::size_t>;
using detail::ResidentAccess;

ResidentAccess::BuildingKey access_key(const IslandObject& object) {
    return {object.x, object.y, object.id, object.rotation};
}

const ResidentAccess* resident_access(const Economy& economy, const World& world, const ObjectLookup& lookup, int island) {
    if (economy.economy_rules < EconomyRules::ResidentServices) return nullptr;
    const auto& land = world.islands[static_cast<std::size_t>(island)];
    auto& access = economy.resident_access[island];
    if (access.width == land.width && access.height == land.height && access.terrain == land.heights &&
        std::ranges::equal(access.buildings, land.buildings, std::ranges::equal_to{}, std::identity{}, access_key)) {
        return &access;
    }

    const auto roads = detail::transport_tiles(land, lookup);
    const auto ground = detail::foot_ground(land, roads, lookup);
    std::vector<int> components(land.heights.size());
    // Flood each patch of connected walking tiles once.
    std::vector<detail::WalkTile> queue;
    int component = 0;
    for (int y = 0; y < land.height; ++y) {
        for (int x = 0; x < land.width; ++x) {
            const detail::WalkTile start{x, y};
            const auto at = ground.index(start);
            if (!ground.walkable(start) || components[at] != 0) continue;
            components[at] = ++component;
            queue.clear();
            queue.push_back(start);
            for (std::size_t i = 0; i < queue.size(); ++i) {
                const auto [tx, ty] = queue[i];
                for (std::size_t d = 0; d < std::size(detail::kRoadDirections); ++d) {
                    const auto [dx, dy] = detail::kRoadDirections[d];
                    const detail::WalkTile next{tx + dx, ty + dy};
                    if (!ground.can_step(queue[i], next, d)) continue;
                    auto& label = components[ground.index(next)];
                    if (label != 0) continue;
                    label = component;
                    queue.push_back(next);
                }
            }
        }
    }
    access.width = land.width;
    access.height = land.height;
    access.terrain = land.heights;
    access.buildings.clear();
    access.buildings.reserve(land.buildings.size());
    access.door_components.clear();
    for (const auto& b : land.buildings) {
        const auto key = access_key(b);
        access.buildings.push_back(key);
        const auto* info = lookup(b.id);
        if (!info) continue;
        auto& labels = access.door_components[key];
        const auto area = footprint(*info, b.x, b.y, b.rotation);
        for (const auto tile : detail::foot_access(ground, area, info, b.rotation)) {
            const int label = components[ground.index(tile)];
            if (std::ranges::find(labels, label) == labels.end()) labels.push_back(label);
        }
    }
    return &access;
}

bool has_walk(const ResidentAccess* access, const IslandObject& from, const IslandObject& to) {
    if (!access) return true;
    const auto a = access->door_components.find(access_key(from));
    const auto b = access->door_components.find(access_key(to));
    return a != access->door_components.end() && b != access->door_components.end() &&
           std::ranges::any_of(a->second, [&](int label) {
               return std::ranges::find(b->second, label) != b->second.end();
           });
}

bool sells_ware(const AnlageInfo& site, std::string_view ware) {
    if (ware == "WIRTSHAUS" || ware == "ALKOHOL") return site.kind == "WIRT";
    return site.kind == "MARKTSTAND" && (site.ware == ware || site.secondary_ware == ware);
}

using NeedSupply = std::map<std::string, double, std::less<>>;

int retail_price(const World& world, const std::string& ware, int climate) {
    const auto base = world.classes->prices.find(ware);
    int price = base == world.classes->prices.end() ? 0 : base->second;
    const auto bonus = world.classes->retail_bonuses.find(ware);
    if (bonus != world.classes->retail_bonuses.end() && climate >= 0 &&
        static_cast<std::size_t>(climate) < bonus->second.size()) {
        price += bonus->second[static_cast<std::size_t>(climate)];
    }
    return std::max(0, price);
}

struct TavernSupply {
    const PlacedBuilding* building;
    std::vector<IslandObject*> sources;
    bool market = false;
    bool stocked = false;
    double demand = 0;
};

NeedSupply sell_to_residents(Economy& economy, const World& world, int ci,
                            const std::vector<House>& houses, const std::vector<PlacedBuilding>& buildings,
                            const HouseSites& house_sites, const ResidentAccess* access, StepReport& report) {
    auto& city = world.cities[static_cast<std::size_t>(ci)];
    const int climate = world.islands[static_cast<std::size_t>(city.island)].climate;
    const int alcohol = ware_id("ALKOHOL", world.ware_types);
    const bool direct_delivery = economy.economy_rules >= EconomyRules::CropGrowthAndTaverns;
    const bool tavern_stock = economy.economy_rules >= EconomyRules::TavernDeliveries;
    int no_alcohol = 0;
    auto& city_alcohol = alcohol >= 0 && static_cast<std::size_t>(alcohol) < city.stock.size()
        ? city.stock[static_cast<std::size_t>(alcohol)] : no_alcohol;
    std::vector<TavernSupply> taverns;
    std::set<HouseKey> seen_taverns;
    std::vector<const PlacedBuilding*> alcohol_producers;
    if (direct_delivery && !tavern_stock && alcohol >= 0) {
        for (const auto& b : buildings) {
            if (b.object->ware == "ALKOHOL" && production_wares(*b.object, world.ware_types).product == alcohol) {
                alcohol_producers.push_back(&b);
            }
        }
    }
    std::map<int, std::vector<const PlacedBuilding*>> outlets;
    const auto add_outlet = [&](int ware, const PlacedBuilding& building) {
        if (ware >= 0) outlets[ware].push_back(&building);
    };
    for (const auto& b : buildings) {
        if (b.object->kind == "MARKTSTAND") {
            add_outlet(ware_id(b.object->ware, world.ware_types), b);
            add_outlet(ware_id(b.object->secondary_ware, world.ware_types), b);
        } else if (b.object->kind == "WIRT" && alcohol >= 0) {
            if (tavern_stock) {
                const HouseKey key{city.island, b.record->x, b.record->y, b.record->id};
                if (seen_taverns.insert(key).second) {
                    taverns.push_back({&b, {}, false, b.record->local_stock > 0});
                }
                continue;
            }
            const bool supplied = std::ranges::any_of(buildings, [&](const auto& market) {
                return (market.object->kind == "MARKT" || market.object->kind == "KONTOR") &&
                    in_reach(b.where, std::max(1, b.object->reach), market.where);
            });
            if (!direct_delivery) {
                if (supplied) add_outlet(alcohol, b);
                continue;
            }
            const HouseKey key{city.island, b.record->x, b.record->y, b.record->id};
            if (!seen_taverns.insert(key).second) continue;
            TavernSupply tavern{&b, {}, supplied, supplied && city_alcohol > 0};
            for (const auto* source : alcohol_producers) {
                if (source->record->local_stock <= 0 ||
                    !in_reach(b.where, std::max(1, b.object->reach), source->where)) continue;
                tavern.sources.push_back(source->record);
                tavern.stocked = true;
            }
            taverns.push_back(std::move(tavern));
        }
    }

    struct Demand {
        double total = 0;
        double covered = 0;
    };
    std::map<int, Demand> demand;
    for (const auto& h : houses) {
        const auto& home = buildings[house_sites.at(h.key)];
        const auto can_visit = [&](const PlacedBuilding& site) {
            return in_reach(home.where, std::max(1, home.object->reach), site.where) &&
                   has_walk(access, *home.record, *site.record);
        };
        const auto count = economy.inhabitants.at(h.key);
        for (const auto& need : h.people->needs) {
            const int ware = need.ware == "WIRTSHAUS" ? alcohol : ware_id(need.ware, world.ware_types);
            if (ware < 0) continue;
            const double tons = count * need.amount / 100 / 60;
            auto& entry = demand[ware];
            entry.total += tons;
            if (direct_delivery && ware == alcohol) {
                const auto tavern = std::ranges::find_if(taverns, [&](const TavernSupply& candidate) {
                    return candidate.stocked && can_visit(*candidate.building);
                });
                if (tavern != taverns.end()) tavern->demand += tons;
                continue;
            }
            const auto it = outlets.find(ware);
            if (it != outlets.end() && std::ranges::any_of(it->second, [&](const auto& shop) {
                    return can_visit(*shop);
                })) entry.covered += tons;
        }
    }

    NeedSupply met;
    if (alcohol < 0) met["WIRTSHAUS"] = 0;
    std::int64_t revenue = 0;
    for (const auto& [ware, entry] : demand) {
        const auto w = static_cast<std::size_t>(ware);
        const auto& name = world.ware_types[w];
        double supplied = 0;
        if (direct_delivery && ware == alcohol) {
            double served = 0;
            int sold_total = 0;
            for (const auto& tavern : taverns) {
                if (tavern.demand <= 0) continue;
                auto& tavern_stockpile = *tavern.building->record;
                auto& owed = tavern_stockpile.tavern_demand;
                owed += tavern.demand;
                const int wanted = static_cast<int>(std::floor(owed + 1e-9));
                int sold = 0;
                bool available = (tavern_stock && tavern_stockpile.local_stock > 0) || (tavern.market && city_alcohol > 0);
                if (tavern_stock) {
                    sold = std::min(wanted, tavern_stockpile.local_stock);
                    tavern_stockpile.local_stock -= sold;
                }
                for (auto* source : tavern.sources) {
                    available = available || source->local_stock > 0;
                    const int delivered = std::min(wanted - sold, source->local_stock);
                    source->local_stock -= delivered;
                    sold += delivered;
                    if (sold == wanted && wanted > 0) break;
                }
                if (tavern.market && city_alcohol > 0) {
                    const int delivered = std::min(wanted - sold, city_alcohol);
                    city_alcohol -= delivered;
                    sold += delivered;
                }
                owed = std::clamp(owed - sold, 0.0, 1.0);
                const double fraction = wanted > 0 ? static_cast<double>(sold) / wanted : (available ? 1.0 : 0.0);
                served += tavern.demand * fraction;
                sold_total += sold;
            }
            const double coverage = entry.total > 0 ? served / entry.total : 0;
            met[name] = coverage;
            met["WIRTSHAUS"] = coverage;
            revenue += static_cast<std::int64_t>(sold_total) * retail_price(world, name, climate);
            continue;
        }
        if (entry.covered > 0) {
            auto& owed = economy.eaten[{ci, ware}];
            owed += entry.covered;
            const int wanted = static_cast<int>(std::floor(owed + 1e-9));
            const int available = w < city.stock.size() ? std::max(0, city.stock[w]) : 0;
            const int sold = std::min(wanted, available);
            owed = std::clamp(owed - sold, 0.0, 1.0);
            const double fulfillment = wanted > 0 ? static_cast<double>(sold) / wanted : (available > 0 ? 1.0 : 0.0);
            supplied = entry.covered / entry.total * fulfillment;
            if (sold > 0) {
                city.stock[w] -= sold;
                revenue += static_cast<std::int64_t>(sold) * retail_price(world, name, climate);
            }
        }
        met[name] = supplied;
        if (ware == alcohol) met["WIRTSHAUS"] = supplied;
    }
    if (revenue > 0) {
        auto& sales = economy.resident_sales[ci];
        sales.gold_by_second[static_cast<std::size_t>(economy.seconds % 60)] = revenue;
        sales.last_minute += revenue;
        report.resident_gold += revenue;
    }
    return met;
}

// Inhabitants: they eat, their mood follows what they lack, they move in or out, they pay.
void step_health(Economy& economy, const World& world, int ci, const std::vector<House>& houses,
                   const std::vector<PlacedBuilding>& buildings, const HouseSites& sites, const ResidentAccess* access) {
    auto& city = world.cities[static_cast<std::size_t>(ci)];
    std::vector<const PlacedBuilding*> patients;
    double population = 0;
    for (const auto& house : houses) {
        const auto& home = buildings[sites.at(house.key)];
        auto& residents = economy.inhabitants.at(house.key);
        population += residents;
        if (home.record->illness_seconds > 0) patients.push_back(&home);
    }

    // One deterministic outbreak check every 15 game minutes, staggered by city.
    constexpr int outbreak_interval = 900;
    if (patients.empty() && population >= 50 && economy.seconds >= outbreak_interval &&
        (economy.seconds + 37LL * ci) % outbreak_interval == 0) {
        const auto start = static_cast<std::size_t>(economy.seconds / outbreak_interval) % houses.size();
        for (std::size_t n = 0; n < houses.size() && patients.size() < (population >= 100 ? 2u : 1u); ++n) {
            const auto& house = houses[(start + n) % houses.size()];
            if (economy.inhabitants.at(house.key) < 1) continue;
            const auto& home = buildings[sites.at(house.key)];
            home.record->illness_seconds = 120;
            patients.push_back(&home);
        }
    }

    const int herbs = ware_id("HEILKRAEUTER", world.ware_types);
    if (!patients.empty() && herbs >= 0 && economy.seconds % 10 == 0) {
        for (const auto& clinic : buildings) {
            if (clinic.object->kind != "ARZT") continue;
            const auto reachable = [&](const PlacedBuilding& target) {
                return in_reach(clinic.where, clinic.object->reach, target.where) &&
                       has_walk(access, *clinic.record, *target.record);
            };
            std::vector<IslandObject*> visits;
            const std::size_t capacity = economy.research(ResearchTopic::FasterHealing).complete ? 2 : 1;
            for (const auto* patient : patients) {
                if (patient->record->illness_seconds > 0 && reachable(*patient)) visits.push_back(patient->record);
                if (visits.size() == capacity) break;
            }
            if (visits.empty()) continue;
            const auto source = std::ranges::find_if(buildings, [&](const PlacedBuilding& b) {
                return b.object->ware == "HEILKRAEUTER" && b.record->local_stock > 0 && reachable(b);
            });
            if (source != buildings.end()) {
                --source->record->local_stock;
            } else {
                const auto stock = static_cast<std::size_t>(herbs);
                if (stock >= city.stock.size() || city.stock[stock] <= 0 ||
                    std::ranges::none_of(buildings, [&](const PlacedBuilding& b) {
                        return (b.object->kind == "MARKT" || b.object->kind == "KONTOR") && reachable(b);
                    })) continue;
                --city.stock[stock];
            }
            for (auto* patient : visits) patient->illness_seconds = 0;
        }
    }
}

void live(Economy& economy, const World& world, const ObjectLookup& lookup, StepReport& report) {
    if (!world.classes) return;
    const bool retail = economy.economy_rules >= EconomyRules::ResidentSales;
    const bool library = economy.economy_rules >= EconomyRules::CivicResearch && has_library(world, lookup);
    for (const int ci : human_cities(world)) {
        auto& city = world.cities[static_cast<std::size_t>(ci)];
        const auto houses = houses_of(world, lookup, ci);
        if (houses.empty()) continue;
        // Inhabitants per class; buildings of the city by kind.
        std::map<const PeopleClass*, double> people;
        for (const auto& h : houses) {
            auto [it, added] = economy.inhabitants.try_emplace(h.key, 1.0);  // built since the start: one
            people[h.people] += it->second;
        }
        // The city's buildings, where they stand.
        std::vector<PlacedBuilding> placed;
        HouseSites house_sites;
        bool school = false;
        bool university = false;
        for (auto& b : world.islands[static_cast<std::size_t>(city.island)].buildings) {
            const AnlageInfo* object = lookup(b.id);
            if (!object || !city.owns(b.x, b.y)) continue;
            house_sites.try_emplace(HouseKey{city.island, b.x, b.y, b.id}, placed.size());
            placed.push_back({object, footprint(*object, b.x, b.y, b.rotation), &b});
            school = school || is_research_building(*object);
            university = university || object->kind == "HOCHSCHULE";
        }
        if (school) {
            std::vector<double> population;
            population.reserve(world.classes->classes.size());
            for (const auto& cls : world.classes->classes) {
                const auto it = people.find(&cls);
                population.push_back(it == people.end() ? 0.0 : it->second);
            }
            const auto capacity = static_cast<std::int64_t>(knowledge_capacity(*world.classes, population, university, library));
            if (capacity > 0 || economy.study_seconds.contains(ci)) {
                auto& progress = economy.study_seconds[ci];
                progress = std::min(progress + 1, capacity * kKnowledgeSecondsPerPoint);
            }
            for (const auto topic : kResearchTopics) {
                auto& project = economy.research(topic);
                if (project.city != ci || project.seconds_left <= 0 || (research_definition(topic).university && !university)) continue;
                if (--project.seconds_left == 0) {
                    project.complete = true;
                    project.city = -1;
                    report.research_finished = true;
                }
            }
        }
        // A building need is measured by the share of homes that can visit.
        const auto* access = resident_access(economy, world, lookup, city.island);
        if (economy.economy_rules >= EconomyRules::CityHealth) {
            step_health(economy, world, ci, houses, placed, house_sites, access);
        }
        const auto reached = [&](const std::string& need) {
            std::vector<const PlacedBuilding*> there;
            for (const auto& p : placed) {
                if (meets(need, p.object->kind)) there.push_back(&p);
            }
            int needing = 0, served = 0;
            for (const auto& h : houses) {
                if (std::none_of(h.people->needs.begin(), h.people->needs.end(), [&](const Need& n) { return n.ware == need; })) continue;
                ++needing;
                const auto& home = placed[house_sites.at(h.key)];
                const int reach = home.object->reach;
                if (std::ranges::any_of(there, [&](const PlacedBuilding* site) {
                        return (reach <= 0 || in_reach(home.where, reach, site->where)) &&
                               has_walk(access, *home.record, *site->record);
                    })) {
                    ++served;
                }
            }
            return needing ? static_cast<double>(served) / needing : 0.0;
        };
        std::map<std::string, double, std::less<>> served;
        NeedSupply met;
        if (retail) {
            met = sell_to_residents(economy, world, ci, houses, placed, house_sites, access, report);
        } else {
            // Older saves consume goods straight from city stock.
            std::map<int, double> demand;
            for (const auto& [cls, count] : people) {
                for (const auto& need : cls->needs) {
                    const auto it = std::find(world.ware_types.begin(), world.ware_types.end(), need.ware);
                    if (it != world.ware_types.end()) demand[static_cast<int>(it - world.ware_types.begin())] += count * need.amount / 100 / 60;
                }
            }
            for (const auto& [ware, tons] : demand) {
                if (city.stock.size() <= static_cast<std::size_t>(ware)) city.stock.resize(static_cast<std::size_t>(ware) + 1, 0);
                auto& stock = city.stock[static_cast<std::size_t>(ware)];
                auto& owed = economy.eaten[{ci, ware}];
                owed += tons;
                while (owed >= 1 && stock > 0) {
                    owed -= 1;
                    --stock;
                }
                met[world.ware_types[static_cast<std::size_t>(ware)]] = owed < 1 ? 1.0 : 0.0;
                owed = std::min(owed, 1.0);
            }
        }
        const auto share = [&](const Need& need) {
            double now = 1;
            if (const auto it = met.find(need.ware); it != met.end()) {
                now = it->second;
            } else {
                auto [at, added] = served.try_emplace(need.ware, 0.0);
                if (added) at->second = reached(need.ware);
                now = at->second;
            }
            auto [it, added] = economy.supply.try_emplace({ci, need.ware}, 1.0);
            it->second += (now - it->second) / 60;
            return it->second;
        };
        // Moods per class, then growth and taxes per house.
        std::map<const PeopleClass*, int> moods;
        for (const auto& [cls, count] : people) {
            double food = 1, goods = 0, buildings = 0;
            int goods_n = 0, buildings_n = 0;
            for (const auto& need : cls->needs) {
                const double s = share(need);
                if (!need.force) continue;
                const bool is_ware = std::find(world.ware_types.begin(), world.ware_types.end(), need.ware) != world.ware_types.end();
                if (need.ware == "NAHRUNG") {
                    food = s;
                } else if (is_ware) {
                    goods += s;
                    ++goods_n;
                } else {
                    buildings += s;
                    ++buildings_n;
                }
            }
            const int mood = std::min({mood_from(cls->food_moods, food), mood_from(cls->goods_moods, goods_n ? goods / goods_n : 1.0),
                                       mood_from(cls->building_moods, buildings_n ? buildings / buildings_n : 1.0)});
            moods[cls] = mood;
            economy.moods[{ci, cls->name}] = mood;
        }
        rise(economy, world, lookup, ci, houses, moods, report);
        fall(economy, world, lookup, houses_of(world, lookup, ci), moods, report);
        for (const auto& h : houses_of(world, lookup, ci)) {
            auto& count = economy.inhabitants[h.key];
            const int mood = moods[h.people];
            const auto& growth = h.people->growth;
            const auto at = static_cast<std::size_t>(mood + 2);
            const auto [island, x, y, id] = h.key;
            const auto& land = world.islands[static_cast<std::size_t>(island)];
            const auto site = house_sites.find(h.key);
            auto* home = site == house_sites.end() ? nullptr : placed[site->second].record;
            if (home && home->illness_seconds > 0) {
                --home->illness_seconds;
                count -= 0.05;
                if (home->illness_seconds > 0) ++report.sick_houses;
            } else if (at < growth.size() && !land.fires.contains({x, y})) {
                count += growth[at] / 60;
            }
            count = std::clamp(count, 0.0, static_cast<double>(h.people->max_inhabitants));
            if (!retail) {
                economy.income += count * tax_rate(h.people->name) / 60;
                report.taxes_per_minute += count * tax_rate(h.people->name);
            }
            report.inhabitants += count;
        }
    }
}

// The free trader's call (economy.hpp).
void trade(Economy& economy, const World& world, const ObjectLookup& lookup, StepReport& report) {
    for (const int ci : human_cities(world)) {
        auto& city = world.cities[static_cast<std::size_t>(ci)];
        if ((city.selling.empty() && city.buying.empty()) || city.island < 0) continue;
        bool warehouse = false;
        for (const auto& b : world.islands[static_cast<std::size_t>(city.island)].buildings) {
            const AnlageInfo* object = lookup(b.id);
            if (object && object->kind == "KONTOR" && city.owns(b.x, b.y)) warehouse = true;
        }
        if (!warehouse) continue;
        int tons = 0;
        std::int64_t gold = 0;
        for (const auto& [ware, keep] : city.selling) {
            if (static_cast<std::size_t>(ware) >= city.stock.size() || static_cast<std::size_t>(ware) >= world.ware_types.size()) continue;
            const auto price = world.classes->prices.find(world.ware_types[static_cast<std::size_t>(ware)]);
            if (price == world.classes->prices.end()) continue;
            auto& stock = city.stock[static_cast<std::size_t>(ware)];
            const int amount = std::min(stock - keep, kTraderBuysAtMost);
            if (amount <= 0) continue;
            stock -= amount;
            tons += amount;
            gold += static_cast<std::int64_t>(amount) * price->second;
        }
        economy.last_sale[ci] = {tons, gold};
        report.sold += tons;
        report.sales += gold;
        // Buying: paid from the player's gold as it goes (the sales of this call count already).
        auto& money = world.players[static_cast<std::size_t>(human_player(world.players))].money;
        int bought = 0;
        std::int64_t paid = 0;
        for (const auto& [ware, up_to] : city.buying) {
            if (static_cast<std::size_t>(ware) >= world.ware_types.size()) continue;
            const auto price = world.classes->prices.find(world.ware_types[static_cast<std::size_t>(ware)]);
            if (price == world.classes->prices.end()) continue;
            if (city.stock.size() <= static_cast<std::size_t>(ware)) city.stock.resize(static_cast<std::size_t>(ware) + 1, 0);
            auto& stock = city.stock[static_cast<std::size_t>(ware)];
            const std::int64_t each = (price->second * 5 + 3) / 4;
            const std::int64_t affordable = each > 0 ? std::max<std::int64_t>(0, money + report.sales - report.purchases - paid) / each : 0;
            const int amount = static_cast<int>(std::min<std::int64_t>({up_to - stock, kTraderBuysAtMost, affordable}));
            if (amount <= 0) continue;
            stock += amount;
            bought += amount;
            paid += amount * each;
        }
        economy.last_purchase[ci] = {bought, paid};
        report.bought += bought;
        report.purchases += paid;
    }
}

}  // namespace

void settle(Economy& economy, const World& world, const ObjectLookup& lookup) {
    economy.settled = true;
    const int human = human_player(world.players);
    if (human >= 0) survey_islands(world, world.players[static_cast<std::size_t>(human)].number);
    for (const int ci : human_cities(world)) {
        for (const auto& h : houses_of(world, lookup, ci)) economy.inhabitants.try_emplace(h.key, h.people->max_inhabitants);
    }
}

std::vector<ClassPeople> city_people(const Economy& economy, const World& world, const ObjectLookup& lookup, int city) {
    std::vector<ClassPeople> out;
    if (!world.classes) return out;
    for (const auto& cls : world.classes->classes) {
        ClassPeople p;
        p.name = cls.name;
        if (const auto it = economy.moods.find({city, cls.name}); it != economy.moods.end()) p.mood = it->second;
        out.push_back(p);
    }
    for (const auto& h : houses_of(world, lookup, city)) {
        for (auto& p : out) {
            if (p.name != h.people->name) continue;
            ++p.houses;
            const auto it = economy.inhabitants.find(h.key);
            p.inhabitants += it == economy.inhabitants.end() ? 0 : it->second;
        }
    }
    return out;
}

int city_housing_capacity(const World& world, const ObjectLookup& lookup, int city) {
    int capacity = 0;
    for (const auto& house : houses_of(world, lookup, city)) capacity += house.people->max_inhabitants;
    return capacity;
}

std::optional<HouseholdStatus> household_status(const Economy& economy, const World& world, const ObjectLookup& lookup,
                                                int island, int x, int y, std::uint16_t id) {
    if (!world.classes || island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) return std::nullopt;
    const auto* object = lookup(id);
    const auto* cls = object ? world.classes->find_class(object->kind) : nullptr;
    if (!cls) return std::nullopt;
    const auto& buildings = world.islands[static_cast<std::size_t>(island)].buildings;
    const auto house = std::ranges::find_if(buildings, [&](const IslandObject& b) { return b.x == x && b.y == y && b.id == id; });
    if (house == buildings.end()) return std::nullopt;
    const auto cities = human_cities(world);
    const auto owner = std::ranges::find_if(cities, [&](int c) {
        const auto& city = world.cities[static_cast<std::size_t>(c)];
        return city.island == island && city.owns(x, y);
    });
    if (owner == cities.end()) return std::nullopt;
    const int ci = *owner;
    const auto& city = world.cities[static_cast<std::size_t>(ci)];
    const auto area = footprint(*object, x, y, house->rotation);
    const HouseKey key{island, x, y, id};
    HouseholdStatus status;
    status.city = ci;
    status.capacity = cls->max_inhabitants;
    status.illness_seconds = house->illness_seconds;
    const auto residents = economy.inhabitants.find(key);
    status.residents = residents == economy.inhabitants.end() ? 1.0 : residents->second;
    status.full = full_house(status.residents, status.capacity);
    const auto mood = economy.moods.find({ci, cls->name});
    if (mood != economy.moods.end()) status.mood = mood->second;
    if (const auto* rule = rise_from(cls->name)) {
        status.next_class = rule->to;
        status.missing_materials = rise_shortage(city, *rule, material_wares(world.ware_types));
    }
    status.supplied = true;
    const auto* access = resident_access(economy, world, lookup, island);
    for (const auto& need : cls->needs) {
        const auto supply = city_supply(economy, ci, need.ware);
        status.supplied = status.supplied && meets_upgrade_need(supply);
        std::optional<bool> service;
        std::optional<ServiceAccess> walking;
        const bool retail = ware_id(need.ware, world.ware_types) >= 0;
        if (access) {
            const bool shop = retail || need.ware == "WIRTSHAUS";
            const int reach = shop ? std::max(1, object->reach) : object->reach;
            walking = ServiceAccess::Missing;
            for (const auto& b : buildings) {
                if (!city.owns(b.x, b.y)) continue;
                const auto* site = lookup(b.id);
                if (!site || !(shop ? sells_ware(*site, need.ware) : meets(need.ware, site->kind))) continue;
                if (reach > 0 && !in_reach(area, reach, footprint(*site, b.x, b.y, b.rotation))) {
                    if (*walking == ServiceAccess::Missing) walking = ServiceAccess::OutOfRange;
                    continue;
                }
                if (has_walk(access, *house, b)) {
                    walking = ServiceAccess::Reachable;
                    break;
                }
                walking = ServiceAccess::Blocked;
            }
        } else if (!retail) {
            service = std::ranges::any_of(buildings, [&](const IslandObject& b) {
                const auto* site = lookup(b.id);
                return site && meets(need.ware, site->kind) && city.owns(b.x, b.y) &&
                       (object->reach <= 0 || in_reach(area, object->reach, footprint(*site, b.x, b.y, b.rotation)));
            });
        }
        status.needs.push_back({need.ware, need.force, supply, service, walking});
    }
    return status;
}

CashFlow recent_cash_flow(const Economy& economy) {
    CashFlow total;
    for (const auto& entry : economy.cash_by_second) {
        total.resident_sales += entry.resident_sales;
        total.taxes += entry.taxes;
        total.upkeep += entry.upkeep;
        total.trader_sales += entry.trader_sales;
        total.trader_purchases += entry.trader_purchases;
    }
    return total;
}

const char* research_name(ResearchTopic topic) { return research_definition(topic).name; }
bool research_available(EconomyRules rules, ResearchTopic topic) { return rules >= research_definition(topic).since; }
Action::Kind research_action(ResearchTopic topic) { return research_definition(topic).action; }
std::string_view research_command(ResearchTopic topic) { return research_definition(topic).command; }
ResearchCost research_cost(ResearchTopic topic) { return research_definition(topic).cost; }

std::optional<ResearchTopic> research_topic(Action::Kind action) {
    const auto it = std::ranges::find(kResearchTopics, action, research_action);
    return it == kResearchTopics.end() ? std::nullopt : std::optional{*it};
}

std::optional<ResearchTopic> research_topic(std::string_view command) {
    const auto it = std::ranges::find(kResearchTopics, command, research_command);
    return it == kResearchTopics.end() ? std::nullopt : std::optional{*it};
}

ResearchStatus research_status(const Economy& economy, const World& world, const ObjectLookup& lookup, int city, ResearchTopic topic) {
    ResearchStatus status;
    const int human = human_player(world.players);
    if (!world.classes || human < 0 || city < 0 || static_cast<std::size_t>(city) >= world.cities.size()) return status;
    const auto& player = world.players[static_cast<std::size_t>(human)];
    const auto& settlement = world.cities[static_cast<std::size_t>(city)];
    if (settlement.player != player.number || settlement.island < 0 ||
        static_cast<std::size_t>(settlement.island) >= world.islands.size()) return status;
    bool school = false;
    bool university = false;
    for (const auto& b : world.islands[static_cast<std::size_t>(settlement.island)].buildings) {
        const auto* info = lookup(b.id);
        if (!info || !is_research_building(*info) || !settlement.owns(b.x, b.y)) continue;
        school = true;
        university = university || info->kind == "HOCHSCHULE";
    }
    if (!school) return status;
    std::vector<double> population;
    for (const auto& cls : city_people(economy, world, lookup, city)) population.push_back(cls.inhabitants);
    const bool library = economy.economy_rules >= EconomyRules::CivicResearch && has_library(world, lookup);
    status.capacity = knowledge_capacity(*world.classes, population, university, library);
    status.library_bonus = library && status.capacity > 0;
    const auto& definition = research_definition(topic);
    status.needs_university = definition.university && !university;
    if (definition.prerequisite && !economy.research(*definition.prerequisite).complete) {
        status.missing_prerequisite = definition.prerequisite;
    }
    if (const auto it = economy.study_seconds.find(city); it != economy.study_seconds.end()) {
        status.knowledge = std::min(status.capacity, static_cast<int>(it->second / kKnowledgeSecondsPerPoint));
    }
    const auto cost = research_cost(topic);
    status.busy = std::ranges::any_of(economy.projects, [](const auto& project) { return project.seconds_left > 0; });
    status.missing_knowledge = std::max(0, cost.knowledge - status.knowledge);
    status.missing_gold = std::max<std::int64_t>(0, static_cast<std::int64_t>(cost.gold) - player.money);
    status.can_start = research_available(economy.economy_rules, topic) && !economy.research(topic).complete && !status.busy &&
                       !status.needs_university && !status.missing_prerequisite &&
                       status.knowledge >= cost.knowledge && player.money >= cost.gold;
    return status;
}

bool start_research(Economy& economy, const World& world, const ObjectLookup& lookup, int city, ResearchTopic topic) {
    if (!research_status(economy, world, lookup, city, topic).can_start) return false;
    const auto cost = research_cost(topic);
    economy.study_seconds.at(city) -= cost.knowledge * kKnowledgeSecondsPerPoint;
    world.players[static_cast<std::size_t>(human_player(world.players))].money -= cost.gold;
    economy.research(topic) = {city, cost.seconds, false};
    return true;
}

std::optional<ResearchSite> research_site(const World& world, const ObjectLookup& lookup,
    int island, int x, int y, std::uint16_t id) {
    if (island < 0 || static_cast<std::size_t>(island) >= world.islands.size()) return std::nullopt;
    const auto* info = lookup(id);
    if (!info || !is_research_building(*info)) return std::nullopt;
    const auto& land = world.islands[static_cast<std::size_t>(island)];
    const auto building = std::ranges::find_if(land.buildings, [&](const auto& b) { return b.id == id && b.x == x && b.y == y; });
    if (building == land.buildings.end()) return std::nullopt;
    const auto area = footprint(*info, x, y, building->rotation);
    const int city = owning_city(world, island, area);
    if (city < 0) return std::nullopt;
    ResearchSite result{city, info->kind == "HOCHSCHULE", false, std::nullopt};
    const auto& settlement = world.cities[static_cast<std::size_t>(city)];
    bool best_covers = false;
    double best_distance = 0;
    for (const auto& other : land.buildings) {
        const auto* university = lookup(other.id);
        if (!university || university->kind != "HOCHSCHULE") continue;
        const auto bounds = footprint(*university, other.x, other.y, other.rotation);
        if (owning_city(world, island, bounds) != city || !settlement.owns(other.x, other.y)) continue;
        const bool covers = in_reach(bounds, std::max(1, university->reach), area);
        const double dx = bounds.x + bounds.width/2.0 - area.x - area.width/2.0;
        const double dy = bounds.y + bounds.height/2.0 - area.y - area.height/2.0;
        const double distance = dx*dx + dy*dy;
        const auto key = std::tuple{other.x, other.y, other.id};
        if (!result.linked_university || (covers && !best_covers) ||
            (covers == best_covers && (distance < best_distance || (distance == best_distance && key < *result.linked_university)))) {
            result.linked_university = key;
            best_covers = covers;
            best_distance = distance;
        }
        result.university_access = result.university_access || covers;
    }
    result.university_access = result.university_access || result.is_university;
    return result;
}

ResearchStatus research_status_at(const Economy& economy, const World& world, const ObjectLookup& lookup,
    int island, int x, int y, std::uint16_t id, ResearchTopic topic) {
    const auto site = research_site(world, lookup, island, x, y, id);
    if (!site) return {};
    auto status = research_status(economy, world, lookup, site->city, topic);
    status.needs_university = research_definition(topic).university && !site->university_access;
    status.can_start = status.can_start && !status.needs_university;
    return status;
}

bool start_research_at(Economy& economy, const World& world, const ObjectLookup& lookup,
    int island, int x, int y, std::uint16_t id, ResearchTopic topic) {
    const auto site = research_site(world, lookup, island, x, y, id);
    return site && research_status_at(economy, world, lookup, island, x, y, id, topic).can_start &&
        start_research(economy, world, lookup, site->city, topic);
}

ResearchProgress research_progress(const Economy& economy, const World& world, const ObjectLookup& lookup, ResearchTopic topic) {
    const auto& project = economy.research(topic);
    ResearchProgress result{project.complete ? ResearchPhase::Complete : ResearchPhase::NotStarted,
                            project.city, project.seconds_left, project.complete ? 100 : 0};
    if (project.complete || project.seconds_left <= 0) return result;
    const auto duration = research_cost(topic).seconds;
    result.percent = duration > 0 ? static_cast<int>(100*std::clamp(1.0 - static_cast<double>(project.seconds_left)/duration, 0.0, 1.0)) : 0;
    const int human = human_player(world.players);
    if (human < 0 || project.city < 0 || static_cast<std::size_t>(project.city) >= world.cities.size()) {
        result.phase = ResearchPhase::NoCity; return result;
    }
    const auto& city = world.cities[static_cast<std::size_t>(project.city)];
    if (city.player != world.players[static_cast<std::size_t>(human)].number || city.island < 0 ||
        static_cast<std::size_t>(city.island) >= world.islands.size()) { result.phase = ResearchPhase::NoCity; return result; }
    if (!world.classes) { result.phase = ResearchPhase::NoData; return result; }
    if (houses_of(world, lookup, project.city).empty()) { result.phase = ResearchPhase::NoHousing; return result; }
    bool school = false, university = false;
    for (const auto& building : world.islands[static_cast<std::size_t>(city.island)].buildings) {
        const auto* info = lookup(building.id);
        if (!info || !city.owns(building.x, building.y) || !is_research_building(*info)) continue;
        school = true;
        university = university || info->kind == "HOCHSCHULE";
    }
    result.phase = !school ? ResearchPhase::NoSchool : research_definition(topic).university && !university ?
        ResearchPhase::NoUniversity : ResearchPhase::Active;
    return result;
}

const char* research_pause_reason(ResearchPhase phase) {
    switch (phase) {
    case ResearchPhase::NoSchool: return "Restore a school";
    case ResearchPhase::NoUniversity: return "Restore the university";
    case ResearchPhase::NoHousing: return "Restore city housing";
    case ResearchPhase::NoCity: return "Research city unavailable";
    case ResearchPhase::NoData: return "Research data unavailable";
    default: return "";
    }
}

ProductionActivity production_activity(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules) {
    const bool controls = rules >= EconomyRules::ProductionControls;
    if (controls && site.production.paused) return ProductionActivity::Paused;
    const auto lines = production_lines(object, wares, rules);
    const std::array active{lines[0].product >= 0 && (!controls || site.production.primary),
                            lines[1].product >= 0 && (!controls || site.production.secondary)};
    if (!active[0] && !active[1]) return ProductionActivity::Disabled;
    for (std::size_t i = 0; i < active.size(); ++i) {
        if (active[i] && site.production_state[i] == ProductionState::Working) return ProductionActivity::Working;
    }
    for (std::size_t i = 0; i < active.size(); ++i) {
        if (active[i] && site.production_state[i] == ProductionState::Waiting) return ProductionActivity::Waiting;
    }
    return ProductionActivity::Enabled;
}

const char* production_activity_name(ProductionActivity state) {
    switch (state) {
    case ProductionActivity::Enabled: return "Production enabled";
    case ProductionActivity::Working: return "Producing";
    case ProductionActivity::Waiting: return "Waiting for supply";
    case ProductionActivity::Paused: return "Production paused";
    case ProductionActivity::Disabled: return "No products enabled";
    }
    return "";
}

const char* production_issue_name(ProductionIssue issue) {
    switch (issue) {
    case ProductionIssue::None: return "";
    case ProductionIssue::MissingInput: return "Missing input";
    case ProductionIssue::StockOutOfReach: return "City stock out of reach";
    case ProductionIssue::NoResources: return "No usable resources";
    case ProductionIssue::InfertileFields: return "Fields have zero fertility";
    case ProductionIssue::NoPasture: return "No usable pasture";
    case ProductionIssue::DepletedOre: return "Ore deposit depleted";
    case ProductionIssue::ResourcesGrowing: return "Waiting for growth";
    case ProductionIssue::ResourcesDormant: return "Resources not growing";
    }
    return "";
}

const char* collection_state_name(CollectionState state) {
    switch (state) {
    case CollectionState::Unknown: return "Not assessed yet";
    case CollectionState::NoStock: return "No goods to collect";
    case CollectionState::NoMarket: return "No depot in range";
    case CollectionState::NoRoad: return "No road to depot";
    case CollectionState::AwaitingCollection: return "Awaiting collection";
    case CollectionState::CartEnRoute: return "Collection cart en route";
    }
    return "";
}

std::array<int, 2> production_cycle_percent(const Economy& economy, int island,
    const AnlageInfo& object, const IslandObject& site, const std::vector<std::string>& wares) {
    const auto lines = production_lines(object, wares, economy.economy_rules);
    auto progress = site.production_progress;
    if (economy.economy_rules < EconomyRules::ProductionControls) {
        progress = {};
        const auto found = economy.progress.find({island, site.x, site.y, site.id});
        if (found != economy.progress.end()) progress = found->second;
    }
    std::array<int, 2> result{};
    for (std::size_t line = 0; line < lines.size(); ++line) {
        const double seconds = line ? object.secondary_production_seconds : object.production_seconds;
        if (lines[line].product >= 0 && seconds > 0 && std::isfinite(progress[line]))
            result[line] = static_cast<int>(std::clamp(progress[line]/seconds, 0.0, 1.0)*100);
    }
    return result;
}

bool production_has_problem(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules) {
    const auto lines = production_lines(object, wares, rules);
    for (std::size_t line = 0; line < lines.size(); ++line) {
        if (lines[line].product < 0) continue;
        if (site.collection_state[line] == CollectionState::NoMarket ||
            site.collection_state[line] == CollectionState::NoRoad) return true;
        const bool active = rules < EconomyRules::ProductionControls ||
            (!site.production.paused && (line ? site.production.secondary : site.production.primary));
        if (active && site.production_issue[line] != ProductionIssue::None &&
            site.production_issue[line] != ProductionIssue::ResourcesGrowing) return true;
    }
    return false;
}

int production_issue_line(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules) {
    const bool controls = rules >= EconomyRules::ProductionControls;
    if (controls && site.production.paused) return -1;
    const auto lines = production_lines(object, wares, rules);
    int selected = -1;
    for (int line = 0; line < 2; ++line) {
        const auto i = static_cast<std::size_t>(line);
        if (lines[i].product < 0 || (controls && !(line ? site.production.secondary : site.production.primary)) ||
            site.production_issue[i] == ProductionIssue::None) continue;
        if (selected < 0 || (site.production_issue[static_cast<std::size_t>(selected)] == ProductionIssue::ResourcesGrowing &&
                            site.production_issue[i] != ProductionIssue::ResourcesGrowing)) selected = line;
    }
    return selected;
}

std::string production_description(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules) {
    const auto activity = production_activity(object, site, wares, rules);
    if (activity == ProductionActivity::Paused || activity == ProductionActivity::Disabled ||
        activity == ProductionActivity::Enabled) return production_activity_name(activity);
    const int line = production_issue_line(object, site, wares, rules);
    if (line >= 0) return (activity == ProductionActivity::Working ? std::string("Partial: ") : std::string{}) +
        production_issue_name(site.production_issue[static_cast<std::size_t>(line)]);
    return production_activity_name(activity);
}

int irrigation_bonus(std::uint32_t id) {
    if (id == 1341) return 20;
    if (id == 1342) return 40;
    return 0;
}

std::optional<ResearchTopic> missing_research(const World& world, std::uint32_t id) {
    if (!world.economy) return std::nullopt;
    ResearchTopic topic;
    switch (id) {
    case 1005: topic = ResearchTopic::WeavingMill; break;
    case 1341: topic = ResearchTopic::Well; break;
    case 1342: topic = ResearchTopic::DeepWell; break;
    case 1350: topic = ResearchTopic::FireBrigade; break;
    case 1378: topic = ResearchTopic::Library; break;
    case 744:  // Medicinal herb field
    case 823:  // Medicinal herb plantation
    case 1337: topic = ResearchTopic::Doctor; break;
    case 1216:
    case 1217: topic = ResearchTopic::LargeOreMine; break;
    default: return std::nullopt;
    }
    if (research_available(world.economy->economy_rules, topic) && !world.economy->research(topic).complete) return topic;
    return std::nullopt;
}

ProductionWares production_wares(const AnlageInfo& object, const std::vector<std::string>& ware_types) {
    ProductionWares wares;
    // Market stalls name the ware they sell; houses (also the native peoples') hold their people.
    static const std::set<std::string, std::less<>> kNotProducing = {"MARKTSTAND", "PIONIER", "SIEDLER", "BUERGER",
                                                                     "KAUFLEUTE", "ARISTOKRATEN"};
    if (object.production_seconds <= 0 || kNotProducing.count(object.kind)) return wares;
    wares.product = ware_id(object.ware, ware_types);
    if (wares.product >= 0) wares.input = ware_id(object.raw, ware_types);
    return wares;
}

std::array<ProductionWares, 2> production_lines(const AnlageInfo& object, const std::vector<std::string>& ware_types,
                                               EconomyRules rules) {
    if ((rules >= EconomyRules::TavernDeliveries && object.kind == "WIRT") ||
        (rules >= EconomyRules::HarvestCycles && object.kind.starts_with("ROHST"))) return {};
    std::array<ProductionWares, 2> lines{production_wares(object, ware_types), {}};
    if (rules >= EconomyRules::Pastures && object.kind == "UNIVERSAL" && object.secondary_raw == "GRAS" &&
        object.secondary_production_seconds > 0) {
        const int food = ware_id(object.secondary_ware, ware_types);
        if (food >= 0 && food != lines[0].product) lines[1] = {food, -1};
    }
    return lines;
}

namespace {

using detail::RoadComponents;
using detail::transport_tiles;
using detail::visit_road_neighbours;

struct HarvestSource {
    const AnlageInfo* growing;
    int tons_per_cycle;
    std::vector<IslandObject*> records;
    bool mature = true;
    int fertility = 100;
};

struct ObservedResource {
    const IslandObject* record;
    const AnlageInfo* mature;
    const AnlageInfo* growing;
    int fertility;
};

struct Workplace {
    IslandObject* building;
    const AnlageInfo* info;
    City* city;
    ProductionWares wares;
    Footprint area;
    bool produced = false;
    int resources = 1;
    int full_yield = 1;
    std::vector<RoadComponents::const_iterator> road_access{};
    std::vector<HarvestSource*> harvest_sources{};
    std::vector<ObservedResource> observed_resources{};
    bool natural_assessed = false;
    bool secondary = false;
    bool enabled = true;
    double effort = 1;
    OreReserve* ore = nullptr;

    std::string_view raw() const { return secondary ? info->secondary_raw : info->raw; }
    int& stock() const { return secondary ? building->secondary_stock : building->local_stock; }
    double production_seconds() const { return secondary ? info->secondary_production_seconds : info->production_seconds; }
};

RoadComponents road_components(const Island& island, const ObjectLookup& lookup) {
    auto tiles = transport_tiles(island, lookup);
    std::vector<RoadComponents::iterator> pending;
    int component = 0;
    for (auto it = tiles.begin(); it != tiles.end(); ++it) {
        if (it->second.component) continue;
        it->second.component = ++component;
        pending.push_back(it);
        while (!pending.empty()) {
            const auto current = pending.back();
            pending.pop_back();
            visit_road_neighbours(tiles, current, [&](auto next) {
                if (next->second.component) return;
                next->second.component = component;
                pending.push_back(next);
            });
        }
    }
    return tiles;
}

std::vector<RoadComponents::const_iterator> adjoining_roads(const RoadComponents& roads, const Workplace& work, bool entrances) {
    const auto& area = work.area;
    std::vector<RoadComponents::const_iterator> result;
    const auto add = [&](int x, int y, int toward_building) {
        const auto tile = roads.find({x, y});
        if (tile == roads.end() || !(tile->second.directions & toward_building)) return;
        result.push_back(tile);
    };
    if (entrances && !work.info->exits.empty()) {
        for (const auto& raw : work.info->exits) {
            const auto exit = turn_exit(*work.info, raw, work.building->rotation);
            add(area.x + exit.x + exit.dx, area.y + exit.y + exit.dy, exit.inward_mask());
        }
        return result;
    }
    for (int x = area.x; x < area.x + area.width; ++x) {
        add(x, area.y - 1, 0b0010);
        add(x, area.y + area.height, 0b1000);
    }
    for (int y = area.y; y < area.y + area.height; ++y) {
        add(area.x - 1, y, 0b0001);
        add(area.x + area.width, y, 0b0100);
    }
    return result;
}

int full_yield_fields(std::string_view raw) {
    // Rounded effective field counts from the production tables. Woodcutters still need one tree.
    static const std::map<std::string_view, int> fields{
        {"BAUM", 1}, {"FARBBAUM", 52}, {"FLACHSBAUM", 39}, {"KARTOFFEL", 25}, {"GETREIDE", 22},
        {"WEINTRAUBEN", 49}, {"HOPFENBAUM", 48}, {"ZUCKERROHR", 52}, {"BAUMWOLLE", 52},
        {"GEWUERZBAUM", 47}, {"TABAKBAUM", 50}, {"SEIDENRAUPE", 52}, {"KR\xC4UTER", 21},
    };
    const auto it = fields.find(raw);
    return it == fields.end() ? 0 : it->second;
}

const AnlageInfo* mature_crop(const AnlageInfo* info, const ObjectLookup& lookup) {
    if (!info || info->kind != "ROHSTWACHS" || info->id < 700 || info->id >= 760) return nullptr;
    const auto* mature = lookup(static_cast<std::uint16_t>(info->id + 1));
    return mature && mature->kind == "ROHSTOFF" && full_yield_fields(mature->ware) > 1 ? mature : nullptr;
}

const AnlageInfo* mature_tree(const AnlageInfo* info, const ObjectLookup& lookup) {
    // 260 is a steppe sapling with ROHSTOFF instead of ROHSTWACHS.
    if (!info || (info->kind != "ROHSTWACHS" && info->id != 260)) return nullptr;
    const auto* mature = lookup(static_cast<std::uint16_t>(info->id + 1));
    return mature && mature->kind == "ROHSTOFF" && mature->ware == "BAUM" ? mature : nullptr;
}

bool grow_plants(Island& island, const ObjectLookup& lookup, bool harvest_cycles, bool grow_planted_trees) {
    bool changed = false;
    const auto grow = [&](IslandObject& object, bool planted) {
        const bool crop = object.id >= 700 && object.id < 760;
        // Scenario trees retain their initial appearance until a woodcutter starts a new cycle.
        const bool planted_tree = grow_planted_trees && planted && object.id >= 100 && object.id <= 423;
        if (!crop && (!harvest_cycles || (object.growth_seconds < 0 && !planted_tree))) return;
        const auto* info = lookup(object.id);
        const auto* mature = crop ? mature_crop(info, lookup) : mature_tree(info, lookup);
        if (!mature || info->production_seconds <= 0) return;
        const double duration = info->production_seconds;
        if (object.growth_seconds < 0) object.growth_seconds = duration * std::clamp(object.counter, 0, 19) / 20;
        object.growth_seconds += 1;
        if (object.growth_seconds >= duration) {
            object.id = static_cast<std::uint16_t>(mature->id);
            object.counter = 19;
            object.growth_seconds = -1;
            changed = true;
        } else {
            const int counter = static_cast<int>(20 * object.growth_seconds / duration);
            for (const auto& set : info->sets) {
                if (set.type == kSetPlant && growth_stage(set.frames, object.counter) != growth_stage(set.frames, counter)) {
                    changed = true;
                    break;
                }
            }
            object.counter = counter;
        }
    };
    for (auto& object : island.objects) grow(object, false);
    for (auto& building : island.buildings) grow(building, true);
    return changed;
}

NaturalInputStatus natural_input_status(const Workplace& work) {
    NaturalInputStatus result;
    if (!work.natural_assessed) return result;
    result.required = full_yield_fields(work.raw());
    if (!result.required) return result;
    for (const auto& source : work.observed_resources) {
        if (source.fertility == 0) { ++result.infertile; continue; }
        if (source.record->id == source.mature->id) { ++result.ready; continue; }
        if (!source.growing || source.record->id != source.growing->id || source.record->growth_seconds < 0 ||
            source.growing->production_seconds <= 0) { ++result.dormant; continue; }
        ++result.growing;
        const int seconds = std::max(1, static_cast<int>(std::ceil(source.growing->production_seconds - source.record->growth_seconds)));
        if (result.next_ready_seconds < 0 || seconds < result.next_ready_seconds) {
            result.next_ready_seconds = seconds;
            result.next_x = source.record->x;
            result.next_y = source.record->y;
        }
    }
    return result;
}

void find_natural_inputs(Island& island, const ObjectLookup& lookup, std::vector<Workplace>& workplaces,
                         bool crop_growth, std::deque<HarvestSource>* harvest, bool irrigation, bool suitability) {
    std::map<std::string_view, std::vector<Workplace*>> by_input;
    for (auto& work : workplaces) {
        if (work.wares.product < 0) continue;
        const int required = full_yield_fields(work.raw());
        if (required == 0) continue;
        work.wares.input = -1;
        work.resources = 0;
        work.full_yield = crop_growth ? required : 1;
        by_input[work.raw()].push_back(&work);
        work.natural_assessed = harvest != nullptr;
    }
    if (by_input.empty()) return;
    struct Well {
        Footprint area;
        int reach;
        int bonus;
    };
    std::vector<Well> wells;
    if (irrigation && !island.fertility.empty()) {
        for (const auto& building : island.buildings) {
            const int bonus = irrigation_bonus(building.id);
            if (bonus == 0) continue;
            if (const auto* info = lookup(building.id)) {
                wells.push_back({footprint(*info, building.x, building.y, building.rotation), info->reach, bonus});
            }
        }
    }
    std::set<std::tuple<int, int, int>> observed;
    const auto observe_resource = [&](const IslandObject& record) {
        if (!harvest) return;
        const auto* original = lookup(record.id);
        if (!original) return;
        const auto* resource = original;
        const AnlageInfo* growing = nullptr;
        if (original->kind == "ROHSTWACHS") {
            resource = mature_crop(original, lookup);
            if (!resource) resource = mature_tree(original, lookup);
            if (!resource) return;
            growing = original;
        }
        if (resource->kind != "ROHSTOFF") return;
        const auto users = by_input.find(resource->ware);
        if (users == by_input.end()) return;
        const bool tree = resource->ware == "BAUM";
        const auto key = std::tuple{record.x, record.y, static_cast<int>(record.id)};
        if (observed.contains(key)) return;
        bool used = false;
        if (!growing && resource->id > 0) {
            const auto* candidate = lookup(static_cast<std::uint16_t>(resource->id - 1));
            if ((tree ? mature_tree(candidate, lookup) : mature_crop(candidate, lookup)) == resource) growing = candidate;
        }
        const auto area = footprint(*resource, record.x, record.y, record.rotation);
        for (auto* work : users->second) {
            if ((!tree && !work->city->owns(record.x, record.y)) ||
                !in_reach(work->area, std::max(1, work->info->reach), area)) continue;
            int fertility = irrigation && !tree ? island.fertility_at(record.x, record.y) : 100;
            int bonus = 0;
            if (fertility < 100) {
                for (const auto& well : wells) {
                    if (well.bonus > bonus && work->city->owns(well.area.x, well.area.y) &&
                        in_reach(well.area, well.reach, record.x, record.y)) bonus = well.bonus;
                }
                fertility = std::min(100, fertility + bonus);
            }
            if (suitability && !tree) fertility = effective_crop_fertility(island, resource->ware, record.x, record.y, bonus);
            work->observed_resources.push_back({&record, resource, growing, fertility});
            used = true;
        }
        if (used) observed.insert(key);
    };

    std::map<std::tuple<int, int, int>, HarvestSource*> seen;
    const auto use_resource = [&](IslandObject& object) {
        observe_resource(object);
        const auto* resource = lookup(object.id);
        if (!crop_growth && resource && resource->kind == "ROHSTWACHS") resource = mature_crop(resource, lookup);
        if (!resource || resource->kind != "ROHSTOFF") return;
        const auto users = by_input.find(resource->ware);
        if (users == by_input.end()) return;
        const bool tree = resource->ware == "BAUM";
        const auto key = std::tuple{object.x, object.y, static_cast<int>(resource->id)};
        const bool group = harvest || (crop_growth && !tree);
        HarvestSource* source = nullptr;
        if (group) {
            if (const auto prior = seen.find(key); prior != seen.end()) {
                if (prior->second) prior->second->records.push_back(&object);
                return;
            }
        }
        const auto area = footprint(*resource, object.x, object.y, object.rotation);
        bool used = false;
        for (auto* work : users->second) {
            if ((!harvest && work->resources >= work->full_yield) || (!tree && !work->city->owns(object.x, object.y))) continue;
            if (!in_reach(work->area, std::max(1, work->info->reach), area)) continue;
            if (harvest && !source) {
                const auto* candidate = resource->id > 0 ? lookup(static_cast<std::uint16_t>(resource->id - 1)) : nullptr;
                const auto* mature = tree ? mature_tree(candidate, lookup) : mature_crop(candidate, lookup);
                const auto* growing = mature == resource && candidate->production_seconds > 0 ? candidate : nullptr;
                const int tons = tree || resource->ware == "ZUCKERROHR" ? 1 : 3;
                int fertility = irrigation && !tree ? island.fertility_at(object.x, object.y) : 100;
                int bonus = 0;
                if (fertility < 100) {
                    for (const auto& well : wells) {
                        if (well.bonus > bonus && work->city->owns(well.area.x, well.area.y) &&
                            in_reach(well.area, well.reach, object.x, object.y)) bonus = well.bonus;
                    }
                    fertility = std::min(100, fertility + bonus);
                }
                if (suitability && !tree) {
                    fertility = effective_crop_fertility(island, resource->ware, object.x, object.y, bonus);
                }
                source = &harvest->emplace_back(HarvestSource{growing, tons, {&object}, true, fertility});
            }
            if (source) work->harvest_sources.push_back(source);
            else ++work->resources;
            used = true;
        }
        if (used && group) seen.emplace(key, source);
    };
    for (auto& object : island.objects) use_resource(object);
    for (auto& building : island.buildings) use_resource(building);
}

bool harvest_ton(HarvestSource& source) {
    if (!source.growing) return false;
    const int tons = source.records.front()->harvested_tons + 1;
    if (tons < source.tons_per_cycle) {
        for (auto* record : source.records) record->harvested_tons = tons;
        return false;
    }
    for (auto* record : source.records) {
        record->id = static_cast<std::uint16_t>(source.growing->id);
        record->counter = 0;
        record->growth_seconds = 0;
        record->harvested_tons = 0;
    }
    source.mature = false;
    return true;
}

int pasture_needed(const Workplace& work) {
    if (work.raw() != "GRAS" || work.wares.product < 0) return 0;
    if (work.secondary) return 34;
    if (work.info->kind == "SCHAFFARM") return 73;
    if (work.info->ware == "FLEISCH") return 46;
    return 0;
}

bool grass_texture(std::uint16_t texture) {
    // Wiese, Sandwiese and Gras variants in Felder.tex, including the climate transitions.
    return (texture >= 11 && texture <= 15) || (texture >= 49 && texture <= 51) ||
           (texture >= 82 && texture <= 84) || (texture >= 107 && texture <= 111) ||
           texture == 121 || texture == 124 || texture == 129 || (texture >= 147 && texture <= 155);
}

void find_pastures(const Island& island, const ObjectLookup& lookup, std::vector<Workplace>& workplaces) {
    if (std::ranges::none_of(workplaces, [](const Workplace& work) { return pasture_needed(work) > 0; })) return;
    enum class Ground : std::uint8_t { Bare, Grass, Blocked };
    std::vector<Ground> terrain(island.heights.size(), Ground::Bare);
    const auto index = [&](int x, int y) { return static_cast<std::size_t>(y * island.width + x); };
    for (std::size_t i = 0; i < std::min(island.gfx.size(), terrain.size()); ++i) {
        if (island.heights[i] == BridgeSpan::deck_height && grass_texture(decode_gfx(island.gfx[i]).texture)) {
            terrain[i] = Ground::Grass;
        }
    }
    const auto cover = [&](const IslandObject& object) {
        const auto* info = lookup(object.id);
        if (!info) return;
        const auto area = footprint(*info, object.x, object.y, object.rotation);
        for (int y = std::max(0, area.y); y < std::min(island.height, area.y + area.height); ++y) {
            for (int x = std::max(0, area.x); x < std::min(island.width, area.x + area.width); ++x) {
                const auto i = index(x, y);
                if (i >= terrain.size()) continue;
                if (info->ware == "GRAS" && island.heights[i] == BridgeSpan::deck_height) {
                    if (terrain[i] != Ground::Blocked) terrain[i] = Ground::Grass;
                } else {
                    terrain[i] = Ground::Blocked;
                }
            }
        }
    };
    for (const auto& object : island.objects) cover(object);
    for (const auto& building : island.buildings) cover(building);

    for (auto& work : workplaces) {
        const int required = pasture_needed(work);
        if (required == 0) continue;
        work.wares.input = -1;
        work.full_yield = required;
        work.resources = 0;
        const auto& area = work.area;
        const int reach = std::max(1, work.info->reach);
        for (int y = std::max(0, area.y - reach + 1); y < std::min(island.height, area.y + area.height + reach - 1); ++y) {
            for (int x = std::max(0, area.x - reach + 1); x < std::min(island.width, area.x + area.width + reach - 1); ++x) {
                const auto i = index(x, y);
                if (i < terrain.size() && terrain[i] == Ground::Grass && work.city->owns(x, y) &&
                    in_reach(area, reach, x, y)) ++work.resources;
            }
        }
    }
}

struct CitySupply {
    std::vector<const Workplace*> markets;
    std::map<int, std::vector<const Workplace*>> producers;
    std::vector<const Workplace*> taverns;
};

int* nearby_input(const Workplace& work, const CitySupply& supply) {
    const auto sources = supply.producers.find(work.wares.input);
    if (sources == supply.producers.end()) return nullptr;
    for (const auto* source : sources->second) {
        if (source->building == work.building || source->stock() <= 0) continue;
        if (in_reach(work.area, std::max(1, work.info->reach), source->area)) return &source->stock();
    }
    return nullptr;
}

bool run_workplace(Economy& economy, int island, Workplace& work, const CitySupply* supply,
                   StepReport& report, bool& plants_changed) {
    const auto& object = *work.info;
    const auto wares = work.wares;
    bool working = true;
    if (wares.product >= 0) {
        if (!work.enabled) return false;
        auto& stock = work.city->stock;
        const auto need = static_cast<std::size_t>(std::max(wares.product, wares.input) + 1);
        if (stock.size() < need) stock.resize(need, 0);
        int* source = supply && wares.input >= 0 ? nearby_input(work, *supply) : nullptr;
        const auto can_use_stock = [&] {
            if (stock[static_cast<std::size_t>(wares.input)] < 1) return false;
            return !supply || std::ranges::any_of(supply->markets, [&](const Workplace* market) {
                return in_reach(work.area, std::max(1, object.reach), market->area);
            });
        };
        const bool forestry = economy.economy_rules >= EconomyRules::HarvestCycles && object.raw == "BAUM";
        HarvestSource* harvest = nullptr;
        int mature = 0, fertile_points = 0;
        for (auto* field : work.harvest_sources) {
            if (!field->mature || field->fertility == 0) continue;
            if (!harvest) harvest = field;
            ++mature;
            fertile_points += field->fertility;
            if (fertile_points >= 100 * work.full_yield && !forestry) break;
        }
        const int points = std::min(100 * work.resources + fertile_points, 100 * work.full_yield);
        work.resources = std::min(work.resources + mature, work.full_yield);
        const bool has_ore = !work.ore || work.ore->remaining > 0 || !ore_mine_upgrade(object.id);
        const bool has_input = has_ore && points > 0 && (wares.input < 0 || source || can_use_stock());
        auto& b = *work.building;
        const std::size_t diagnostic_line = work.secondary ? 1 : 0;
        b.production_state[diagnostic_line] = has_input ? ProductionState::Working : ProductionState::Waiting;
        auto& issue = b.production_issue[diagnostic_line];
        issue = ProductionIssue::None;
        if (!has_ore) issue = ProductionIssue::DepletedOre;
        else if (points == 0) {
            if (pasture_needed(work) > 0) issue = ProductionIssue::NoPasture;
            else if (const auto resources = natural_input_status(work); resources.growing > 0)
                issue = ProductionIssue::ResourcesGrowing;
            else if (resources.dormant > 0) issue = ProductionIssue::ResourcesDormant;
            else if (resources.infertile > 0) issue = ProductionIssue::InfertileFields;
            else if (!work.harvest_sources.empty() && std::ranges::all_of(work.harvest_sources,
                         [](const HarvestSource* field) { return field->fertility == 0; }))
                issue = ProductionIssue::InfertileFields;
            else issue = ProductionIssue::NoResources;
        } else if (!has_input) {
            issue = wares.input >= 0 && stock[static_cast<std::size_t>(wares.input)] > 0 ?
                ProductionIssue::StockOutOfReach : ProductionIssue::MissingInput;
        }
        if (work.full_yield > 1) {
            auto& percent = pasture_needed(work) > 0 ? b.pasture_yield_percent : b.crop_yield_percent;
            percent = points / work.full_yield;
        }
        if (forestry) b.ready_trees = mature;
        const std::size_t line = work.secondary ? 1 : 0;
        auto& done = economy.economy_rules >= EconomyRules::ProductionControls ? b.production_progress[line] :
            economy.progress[{island, b.x, b.y, b.id}][line];
        const double needed = work.production_seconds();
        if (has_ore && points > 0 && done < needed) {
            if (points == 100 * work.resources) done += work.effort * work.resources / work.full_yield;
            else done += work.effort * points / (100 * work.full_yield);
        }
        const double rounding = work.full_yield > 1 ? 1e-9 : 0;
        if (done + rounding >= needed) {
            if (has_input) {
                done = std::max(0.0, done - needed);
                if (harvest && harvest_ton(*harvest)) {
                    if (forestry) --b.ready_trees;
                    plants_changed = true;
                }
                if (source) --*source;
                else if (wares.input >= 0) --stock[static_cast<std::size_t>(wares.input)];
                if (supply) ++work.stock();
                else ++stock[static_cast<std::size_t>(wares.product)];
                if (work.ore && work.ore->remaining > 0 && --work.ore->remaining == 0) {
                    ++report.shallow_ore_depleted;
                    if (ore_mine_upgrade(object.id)) ++report.small_mines_depleted;
                }
                work.produced = true;
                ++report.produced;
            } else {
                done = needed;
            }
        }
        working = has_input;
    }
    return working;
}

void charge_upkeep(Economy& economy, const AnlageInfo& object, bool produces, bool working, StepReport& report) {
    if (produces) {
        if (working) ++report.working;
        else ++report.idle;
    }
    const double upkeep = (working ? object.upkeep_working : object.upkeep_idle) / 60.0;
    economy.owed += upkeep;
    report.upkeep_per_minute += upkeep * 60;
}

bool can_collect(const Workplace& market, const Workplace& producer, bool needs_road) {
    if (!in_reach(market.area, std::max(1, market.info->reach), producer.area)) return false;
    return !needs_road || std::ranges::any_of(producer.road_access, [&](auto access) {
        return std::ranges::any_of(market.road_access, [&](auto other) {
            return access->second.component == other->second.component;
        });
    });
}

int waiting_goods(const Workplace& work) { return work.stock() - (work.produced ? 1 : 0); }

void deliver_goods(const Workplace& work, int tons) {
    work.city->stock[static_cast<std::size_t>(work.wares.product)] += tons;
    work.stock() -= tons;
}

void collect_goods(const Workplace& work, const CitySupply& supply, bool needs_road) {
    if (work.wares.product < 0 || waiting_goods(work) <= 0) return;
    if (std::ranges::any_of(supply.markets, [&](const Workplace* market) { return can_collect(*market, work, needs_road); })) {
        deliver_goods(work, waiting_goods(work));
    }
}

std::vector<CartStop> collection_route(const RoadComponents& roads, const Workplace& market, const Workplace& producer) {
    struct Node {
        RoadComponents::const_iterator tile;
        std::size_t parent;
    };
    std::set<std::pair<int, int>> visited;
    std::vector<Node> queue;
    constexpr auto start = static_cast<std::size_t>(-1);
    const auto doorstep = [](const Workplace& work, std::pair<int, int> road) {
        return CartStop{std::clamp(road.first, work.area.x, work.area.x + work.area.width - 1),
                        std::clamp(road.second, work.area.y, work.area.y + work.area.height - 1),
                        work.building->height};
    };
    for (const auto access : market.road_access) {
        visited.insert(access->first);
        queue.push_back({access, start});
    }
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto tile = queue[i].tile;
        if (std::ranges::find(producer.road_access, tile) != producer.road_access.end()) {
            std::vector<CartStop> route{doorstep(producer, tile->first)};
            for (auto at = i; at != start; at = queue[at].parent) {
                const auto& [point, road] = *queue[at].tile;
                route.push_back({point.first, point.second, road.height});
            }
            route.push_back(doorstep(market, {route.back().x, route.back().y}));
            std::ranges::reverse(route);
            return route;
        }
        visit_road_neighbours(roads, tile, [&](auto next) {
            if (visited.insert(next->first).second) queue.push_back({next, i});
        });
    }
    return {};
}

bool route_is_open(const RoadComponents& roads, const Workplace& market, const Workplace& producer,
                   const std::vector<CartStop>& route) {
    if (route.size() < 3) return false;
    auto previous = roads.find({route[1].x, route[1].y});
    if (previous == roads.end() || std::ranges::find(market.road_access, previous) == market.road_access.end()) return false;
    for (std::size_t i = 2; i + 1 < route.size(); ++i) {
        auto next = roads.end();
        visit_road_neighbours(roads, previous, [&](auto tile) {
            if (tile->first == std::pair{route[i].x, route[i].y}) next = tile;
        });
        if (next == roads.end()) return false;
        previous = next;
    }
    return std::ranges::find(producer.road_access, previous) != producer.road_access.end();
}

using CollectionSite = std::tuple<int, int, int>;
using CollectionProduct = std::tuple<int, int, int, bool>;

void collect_with_carts(Economy& economy, int island, const RoadComponents& roads, const CitySupply& supply,
                        std::set<CollectionSite>& depots) {
    if (supply.markets.empty()) return;
    std::map<CollectionProduct, const Workplace*> producers;
    for (const auto& [ware, workplaces] : supply.producers) {
        for (const auto* work : workplaces) {
            const auto& b = *work->building;
            producers.emplace(CollectionProduct{b.x, b.y, b.id, work->secondary}, work);
        }
    }
    std::vector<std::pair<const Workplace*, CollectionCart*>> free_carts;
    std::set<CollectionProduct> assigned;
    constexpr int kCartCapacity = 4;
    for (const auto* market : supply.markets) {
        const CollectionSite depot{island, market->building->x, market->building->y};
        depots.insert(depot);
        auto& cart = economy.collection_carts[depot];
        if (cart.delivery_second != 0) {
            const auto source = producers.find(cart.producer);
            if (source == producers.end() || !can_collect(*market, *source->second, true)) {
                cart.delivery_second = 0;
                cart.route.clear();
            } else if (cart.delivery_second <= economy.seconds) {
                deliver_goods(*source->second, std::clamp(waiting_goods(*source->second), 0, kCartCapacity));
                cart.delivery_second = 0;
                cart.route.clear();
            } else {
                if (!route_is_open(roads, *market, *source->second, cart.route)) {
                    // Keep the existing delivery schedule if another road still connects the buildings.
                    cart.route = collection_route(roads, *market, *source->second);
                }
                assigned.insert(cart.producer);
            }
        }
        if (cart.delivery_second == 0) free_carts.emplace_back(market, &cart);
    }
    for (const auto& [market, cart] : free_carts) {
        // Resume after the previous stop, wrapping to the start, so even busy farms share a cart.
        const auto eligible = [&](const auto& entry) {
            const auto& [site, work] = entry;
            return waiting_goods(*work) > 0 && !assigned.contains(site) && can_collect(*market, *work, true);
        };
        const auto start = producers.upper_bound(cart->producer);
        auto next = std::find_if(start, producers.end(), eligible);
        if (next == producers.end()) {
            next = std::find_if(producers.begin(), start, eligible);
            if (next == start) continue;
        }
        auto route = collection_route(roads, *market, *next->second);
        if (route.empty()) continue;
        cart->producer = next->first;
        cart->departure_second = economy.seconds;
        cart->delivery_second = economy.seconds + 2 * static_cast<std::int64_t>(route.size() - 1);
        cart->route = std::move(route);
        assigned.insert(next->first);
    }
}

using detail::WalkTile;
using detail::FootGround;
using detail::foot_ground;
using detail::foot_access;
using detail::find_foot_route;

std::vector<WalkTile> workplace_access(const FootGround& ground, const Workplace& work, bool entrances) {
    return foot_access(ground, work.area, entrances ? work.info : nullptr, work.building->rotation);
}

TavernDelivery plan_tavern_delivery(const FootGround& ground, const Workplace& tavern,
                                    const std::map<CollectionSite, const Workplace*>& sources, int city_stock, bool entrances) {
    struct Stop {
        CollectionSite source;
        bool producer;
    };
    std::map<WalkTile, Stop> stops;
    bool has_producer = false;
    const int reach = std::max(1, tavern.info->reach);
    for (const auto& [site, source] : sources) {
        const bool producer = source->wares.product >= 0;
        const int stock = producer ? source->stock() : city_stock;
        if (stock <= 0 || !in_reach(tavern.area, reach, source->area)) continue;
        for (const auto tile : workplace_access(ground, *source, entrances)) {
            const auto [it, added] = stops.try_emplace(tile, Stop{site, producer});
            if (!added && producer && !it->second.producer) it->second = {site, true};
            has_producer = has_producer || producer;
        }
    }
    if (stops.empty()) return {};

    TavernDelivery delivery;
    delivery.route = find_foot_route(ground, workplace_access(ground, tavern, entrances), [&](WalkTile tile) {
        const auto stop = stops.find(tile);
        if (stop == stops.end()) return 0;
        return stop->second.producer || !has_producer ? 2 : 1;
    });
    if (!delivery.route.empty()) delivery.source = stops.at(delivery.route.back()).source;
    return delivery;
}

constexpr int kTavernPorterCapacity = 2;

void supply_taverns(Economy& economy, int island, const FootGround& ground, const CitySupply& supply,
                    int alcohol, int& city_stock, std::set<HouseKey>& active_taverns) {
    const bool entrances = economy.economy_rules >= EconomyRules::BuildingEntrances;
    std::map<CollectionSite, const Workplace*> sources;
    const auto add = [&](const Workplace* source) {
        const auto& b = *source->building;
        sources.emplace(CollectionSite{b.x, b.y, b.id}, source);
    };
    if (const auto producers = supply.producers.find(alcohol); producers != supply.producers.end()) {
        for (const auto* source : producers->second) add(source);
    }
    for (const auto* market : supply.markets) add(market);

    for (const auto* tavern : supply.taverns) {
        auto& b = *tavern->building;
        const HouseKey key{island, b.x, b.y, b.id};
        active_taverns.insert(key);
        if (auto it = economy.tavern_deliveries.find(key); it != economy.tavern_deliveries.end()) {
            auto& delivery = it->second;
            delivery.waiting = false;
            const auto at_destination = [&] {
                return delivery.returning ? delivery.position == 0 : delivery.position + 1 == delivery.route.size();
            };
            if (!at_destination()) {
                const auto next = delivery.returning ? delivery.position - 1 : delivery.position + 1;
                if (!ground.can_step(delivery.route[delivery.position], delivery.route[next])) {
                    // Turn back if the outward path closes. Find an alternative way home if needed.
                    if (!delivery.returning) {
                        delivery.returning = true;
                    } else {
                        const auto current = delivery.route[delivery.position];
                        auto detour = find_foot_route(ground, workplace_access(ground, *tavern, entrances), [&](WalkTile tile) {
                            return tile == current ? 2 : 0;
                        });
                        delivery.waiting = detour.empty();
                        if (!delivery.waiting) {
                            delivery.position = detour.size() - 1;
                            delivery.route = std::move(detour);
                        }
                    }
                    continue;
                }
                delivery.position = next;
            }
            if (!at_destination()) continue;
            if (delivery.returning) {
                b.local_stock += delivery.cargo;
                economy.tavern_deliveries.erase(it);
            } else {
                if (const auto source = sources.find(delivery.source); source != sources.end()) {
                    auto& held = source->second->wares.product >= 0 ? source->second->stock() : city_stock;
                    delivery.cargo = std::clamp(held, 0, kTavernPorterCapacity);
                    held -= delivery.cargo;
                }
                delivery.returning = true;
            }
            continue;
        }
        if (b.local_stock > kTavernPorterCapacity) continue;
        auto delivery = plan_tavern_delivery(ground, *tavern, sources, city_stock, entrances);
        if (!delivery.route.empty()) economy.tavern_deliveries.emplace(key, std::move(delivery));
    }
}

}  // namespace

std::optional<int> crop_field_fertility(const World& world, const ObjectLookup& lookup,
    const AnlageInfo& plant, int island_index, int x, int y) {
    const auto* crop = mature_crop(&plant, lookup);
    if (!crop && plant.kind == "ROHSTOFF" && full_yield_fields(plant.ware) > 1) crop = &plant;
    if (!crop || island_index < 0 || static_cast<std::size_t>(island_index) >= world.islands.size()) return std::nullopt;
    const auto& island = world.islands[static_cast<std::size_t>(island_index)];
    if (x < 0 || y < 0 || x >= island.width || y >= island.height || island.height_at(x, y) < 48) return std::nullopt;
    const int human = human_player(world.players);
    if (human < 0) return std::nullopt;
    const int player = world.players[static_cast<std::size_t>(human)].number;
    const auto city = std::ranges::find_if(world.cities, [&](const City& candidate) {
        return candidate.player == player && candidate.island == island_index && candidate.owns(x, y);
    });
    if (city == world.cities.end()) return std::nullopt;
    const auto rules = world.economy ? world.economy->economy_rules : EconomyRules::SharedStock;
    if (rules < EconomyRules::CivicResearch) return 100;
    int bonus = 0;
    for (const auto& building : island.buildings) {
        const int candidate = irrigation_bonus(building.id);
        if (candidate <= bonus || !city->owns(building.x, building.y)) continue;
        const auto* well = lookup(building.id);
        if (well && in_reach(footprint(*well, building.x, building.y, building.rotation), well->reach, x, y)) {
            bonus = candidate;
        }
    }
    if (rules >= EconomyRules::CropSuitability) return effective_crop_fertility(island, crop->ware, x, y, bonus);
    return std::min(100, island.fertility_at(x, y) + bonus);
}

std::optional<CropSiteSurvey> survey_crop_site(const World& world, const ObjectLookup& lookup,
    const AnlageInfo& farm, int island_index, int x, int y, int rotation, int city_index) {
    if (full_yield_fields(farm.raw) <= 1 || farm.production_seconds <= 0 ||
        island_index < 0 || static_cast<std::size_t>(island_index) >= world.islands.size() ||
        city_index < 0 || static_cast<std::size_t>(city_index) >= world.cities.size()) return std::nullopt;
    const auto& island = world.islands[static_cast<std::size_t>(island_index)];
    const auto& city = world.cities[static_cast<std::size_t>(city_index)];
    if (city.island != island_index) return std::nullopt;
    const auto area = footprint(farm, x, y, rotation);
    struct Well { Footprint area; int reach; int bonus; };
    std::vector<Well> wells;
    const auto rules = world.economy ? world.economy->economy_rules : EconomyRules::SharedStock;
    if (rules >= EconomyRules::CivicResearch && !island.fertility.empty()) {
        for (const auto& building : island.buildings) {
            const int bonus = irrigation_bonus(building.id);
            if (!bonus || !city.owns(building.x, building.y)) continue;
            if (const auto* well = lookup(building.id)) {
                wells.push_back({footprint(*well, building.x, building.y, building.rotation), well->reach, bonus});
            }
        }
    }
    CropSiteSurvey result;
    result.minimum = 100;
    int total = 0;
    const int reach = std::max(1, farm.reach);
    for (int fy = std::max(0, area.y - reach); fy < std::min(island.height, area.y + area.height + reach); ++fy) {
        for (int fx = std::max(0, area.x - reach); fx < std::min(island.width, area.x + area.width + reach); ++fx) {
            if (area.contains(fx, fy) || !city.owns(fx, fy) || island.height_at(fx, fy) < 48 ||
                !in_reach(area, reach, fx, fy)) continue;
            int bonus = 0;
            for (const auto& well : wells) {
                if (in_reach(well.area, well.reach, fx, fy)) bonus = std::max(bonus, well.bonus);
            }
            const int base = rules >= EconomyRules::CivicResearch ? std::min(100, island.fertility_at(fx, fy)) : 100;
            const int irrigated = std::min(100, base + bonus);
            const int fertility = rules >= EconomyRules::CropSuitability
                ? effective_crop_fertility(island, farm.raw, fx, fy, bonus) : irrigated;
            ++result.fields;
            if (irrigated > base) ++result.irrigated_fields;
            total += fertility;
            result.minimum = std::min(result.minimum, fertility);
            result.maximum = std::max(result.maximum, fertility);
        }
    }
    if (result.fields) result.fertility = total / result.fields;
    else result.minimum = 0;
    return result;
}

StepReport step(Economy& economy, const World& world, const ObjectLookup& lookup) {
    StepReport report;
    ++economy.seconds;
    const int human = human_player(world.players);
    if (human < 0) return report;
    auto& player = world.players[static_cast<std::size_t>(human)];
    if (economy.economy_rules >= EconomyRules::CityFires) detail::step_fires(economy, world, lookup, player.number, report);
    const bool timed_collection = economy.economy_rules >= EconomyRules::TimedCollection;
    const bool crop_growth = economy.economy_rules >= EconomyRules::CropGrowthAndTaverns;
    const bool tavern_deliveries = economy.economy_rules >= EconomyRules::TavernDeliveries;
    const bool harvest_cycles = economy.economy_rules >= EconomyRules::HarvestCycles;
    const bool pastures = economy.economy_rules >= EconomyRules::Pastures;
    const bool production_controls = economy.economy_rules >= EconomyRules::ProductionControls;
    const int alcohol = tavern_deliveries ? ware_id("ALKOHOL", world.ware_types) : -1;
    std::set<CollectionSite> depots;
    std::set<HouseKey> active_taverns;
    for (std::size_t i = 0; i < world.islands.size(); ++i) {
        auto& island = world.islands[i];
        // The human player's cities on this island.
        std::vector<City*> cities;
        for (auto& city : world.cities) {
            if (city.island == static_cast<int>(i) && city.player == player.number) cities.push_back(&city);
        }
        if (cities.empty()) continue;
        const bool limited_ore = economy.economy_rules >= EconomyRules::OreReserves;
        if (limited_ore) prepare_ore_reserves(island);
        bool plants_changed = crop_growth && grow_plants(island, lookup, harvest_cycles, pastures);
        const bool market_range = economy.economy_rules != EconomyRules::SharedStock;
        std::vector<Workplace> workplaces;
        std::set<std::tuple<int, int, int>> seen;  // larger buildings are stored several times
        for (auto& b : island.buildings) {
            if (!seen.insert({b.x, b.y, b.id}).second) continue;
            const AnlageInfo* object = lookup(b.id);
            if (!object) continue;
            City* city = nullptr;
            for (auto* c : cities) {
                if (c->owns(b.x, b.y)) {
                    city = c;
                    break;
                }
            }
            if (!city) continue;
            b.production_issue = {};
            b.collection_state = {};
            b.natural_inputs = {};
            const auto lines = production_lines(*object, world.ware_types, economy.economy_rules);
            const auto wares = lines[0];
            Workplace work{&b, object, city, wares, footprint(*object, b.x, b.y, b.rotation)};
            if (limited_ore && wares.product >= 0 && is_ore_mine(object->id)) {
                if (const auto found = island.ore_reserves->find({b.x, b.y}); found != island.ore_reserves->end()) {
                    work.ore = &found->second;
                }
            }
            if (!market_range) {
                const bool working = run_workplace(economy, static_cast<int>(i), work, nullptr, report, plants_changed);
                charge_upkeep(economy, *object, wares.product >= 0, working, report);
                continue;
            }
            const auto policy = production_controls ? b.production : ProductionPolicy{};
            work.enabled = !policy.paused && policy.primary;
            const bool dual = wares.product >= 0 && lines[1].product >= 0;
            if (dual && !policy.secondary) {
                work.effort += static_cast<double>(object->production_seconds) / object->secondary_production_seconds;
            }
            workplaces.push_back(work);
            if (lines[1].product >= 0) {
                work.wares = lines[1];
                work.secondary = true;
                work.enabled = !policy.paused && policy.secondary;
                work.effort = dual && !policy.primary ?
                    1 + static_cast<double>(object->secondary_production_seconds) / object->production_seconds : 1;
                workplaces.push_back(work);
            }
        }
        if (market_range) {
            std::deque<HarvestSource> sources;
            if (economy.economy_rules >= EconomyRules::NaturalResources) {
                find_natural_inputs(island, lookup, workplaces, crop_growth, harvest_cycles ? &sources : nullptr,
                                    economy.economy_rules >= EconomyRules::CivicResearch,
                                    economy.economy_rules >= EconomyRules::CropSuitability);
            }
            if (pastures) find_pastures(island, lookup, workplaces);
            const bool needs_road = economy.economy_rules >= EconomyRules::RoadCollection;
            const auto roads = needs_road ? road_components(island, lookup) : RoadComponents{};
            std::map<City*, CitySupply> supply;
            for (auto& work : workplaces) {
                auto& city_supply = supply[work.city];
                const bool market = work.info->kind == "KONTOR" || work.info->kind == "MARKT";
                if (needs_road && (market || work.wares.product >= 0)) {
                    work.road_access = adjoining_roads(roads, work, economy.economy_rules >= EconomyRules::BuildingEntrances);
                }
                if (market) city_supply.markets.push_back(&work);
                if (alcohol >= 0 && work.info->kind == "WIRT") city_supply.taverns.push_back(&work);
                if (work.wares.product >= 0) city_supply.producers[work.wares.product].push_back(&work);
            }
            for (std::size_t j = 0; j < workplaces.size(); ++j) {
                auto& work = workplaces[j];
                const auto& city_supply = supply.at(work.city);
                bool produces = work.wares.product >= 0;
                bool working = run_workplace(economy, static_cast<int>(i), work, &city_supply, report, plants_changed);
                if (j + 1 < workplaces.size() && workplaces[j + 1].secondary) {
                    auto& other = workplaces[++j];
                    const bool secondary_working = run_workplace(economy, static_cast<int>(i), other, &city_supply, report, plants_changed);
                    working = secondary_working || (produces && working);
                    produces = true;
                }
                charge_upkeep(economy, *work.info, produces, working, report);
            }
            if (timed_collection) {
                std::optional<FootGround> ground;
                for (auto* city : cities) {
                    const auto city_supply = supply.find(city);
                    if (city_supply != supply.end()) {
                        if (!city_supply->second.taverns.empty()) {
                            if (!ground) ground.emplace(foot_ground(island, roads, lookup));
                            auto& stock = city->stock;
                            if (stock.size() <= static_cast<std::size_t>(alcohol)) stock.resize(static_cast<std::size_t>(alcohol) + 1, 0);
                            supply_taverns(economy, static_cast<int>(i), *ground, city_supply->second, alcohol,
                                           stock[static_cast<std::size_t>(alcohol)], active_taverns);
                        }
                        collect_with_carts(economy, static_cast<int>(i), roads, city_supply->second, depots);
                    }
                }
            } else {
                for (const auto& work : workplaces) collect_goods(work, supply.at(work.city), needs_road);
            }
            for (const auto& work : workplaces) {
                if (work.wares.product < 0) continue;
                work.building->natural_inputs[work.secondary ? 1 : 0] = natural_input_status(work);
                auto& state = work.building->collection_state[work.secondary ? 1 : 0];
                if (work.stock() <= 0) { state = CollectionState::NoStock; continue; }
                const auto& city_supply = supply.at(work.city);
                bool in_range = false, connected = false, en_route = false;
                for (const auto* market : city_supply.markets) {
                    if (!in_reach(market->area, std::max(1, market->info->reach), work.area)) continue;
                    in_range = true;
                    if (!can_collect(*market, work, needs_road)) continue;
                    connected = true;
                    if (timed_collection) {
                        const auto found = economy.collection_carts.find({static_cast<int>(i), market->building->x, market->building->y});
                        if (found != economy.collection_carts.end() && found->second.delivery_second > economy.seconds &&
                            found->second.producer == CollectionProduct{work.building->x, work.building->y, work.building->id, work.secondary})
                            en_route = true;
                    }
                }
                state = !in_range ? CollectionState::NoMarket : !connected ? CollectionState::NoRoad :
                    en_route ? CollectionState::CartEnRoute : CollectionState::AwaitingCollection;
            }
        }
        if (plants_changed) report.plant_islands_changed.push_back(static_cast<int>(i));
    }
    if (timed_collection) std::erase_if(economy.collection_carts, [&](const auto& cart) { return !depots.contains(cart.first); });
    if (tavern_deliveries) {
        std::erase_if(economy.tavern_deliveries, [&](const auto& delivery) { return !active_taverns.contains(delivery.first); });
    }
    report.arrived = sail(world, 1.0f);
    if (economy.economy_rules >= EconomyRules::Shipyards) {
        const double upkeep = ship_upkeep(world);
        economy.owed += upkeep/60;
        report.upkeep_per_minute += upkeep;
        report.launched = step_shipyards(economy, world, lookup);
    }
    survey_islands(world, player.number);
    const auto warnings = [&] {
        int sum = 0;
        if (world.units) for (const auto& unit : *world.units) sum += unit.trade ? unit.trade->warnings : 0;
        return sum;
    };
    const int warned = warnings();
    report.trade_departed = service_trade_routes(world, lookup);
    report.trade_route_warnings += warnings() - warned;
    for (auto& [city, sales] : economy.resident_sales) {
        auto& expired = sales.gold_by_second[static_cast<std::size_t>(economy.seconds % 60)];
        sales.last_minute -= expired;
        expired = 0;
    }
    live(economy, world, lookup, report);
    if (economy.seconds % kTraderEvery == 0 && world.classes) trade(economy, world, lookup, report);
    player.money += report.sales - report.purchases + report.resident_gold;
    const auto whole = static_cast<int>(std::floor(economy.owed));
    economy.owed -= whole;
    player.money -= whole;
    report.paid = whole;
    const auto taxes = static_cast<int>(std::floor(economy.income));
    economy.income -= taxes;
    player.money += taxes;
    report.taxes = taxes;
    economy.cash_by_second[static_cast<std::size_t>(economy.seconds % 60)] =
        {report.resident_gold, report.taxes, report.paid, report.sales, report.purchases};
    return report;
}

}  // namespace a1503::assets
