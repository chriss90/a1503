// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/economy.hpp"

#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/ships.hpp"
#include "a1503/assets/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>
#include <string_view>

namespace a1503::assets {

bool is_research_building(const AnlageInfo& object) { return object.kind == "SCHULE" || object.kind == "HOCHSCHULE"; }

namespace {

int knowledge_capacity(const BGruppen& classes, const std::vector<double>& inhabitants, bool university) {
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
    return capacity;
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

// The human player's houses in city `city`, each once.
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
    std::vector<std::uint16_t> houses;
    for (const auto id : *world.object_ids) {
        const AnlageInfo* o = lookup(id);
        if (o && o->kind == kind && id < 3000 && o->size_x == 4 && o->size_y == 4) houses.push_back(id);
    }
    if (houses.empty()) return false;
    const auto [island, x, y, old_id] = key;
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
    Footprint area;
    IslandObject* record;
    std::vector<IslandObject*> sources;
    bool market = false;
    bool stocked = false;
    double demand = 0;
};

NeedSupply sell_to_residents(Economy& economy, const World& world, const ObjectLookup& lookup, int ci,
                            const std::vector<House>& houses, const std::vector<PlacedBuilding>& buildings,
                            const std::map<HouseKey, Footprint>& house_area, StepReport& report) {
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
    std::map<int, std::vector<Footprint>> outlets;
    const auto add_outlet = [&](int ware, const Footprint& area) {
        if (ware >= 0) outlets[ware].push_back(area);
    };
    for (const auto& b : buildings) {
        if (b.object->kind == "MARKTSTAND") {
            add_outlet(ware_id(b.object->ware, world.ware_types), b.where);
            add_outlet(ware_id(b.object->secondary_ware, world.ware_types), b.where);
        } else if (b.object->kind == "WIRT" && alcohol >= 0) {
            if (tavern_stock) {
                const HouseKey key{city.island, b.record->x, b.record->y, b.record->id};
                if (seen_taverns.insert(key).second) {
                    taverns.push_back({b.where, b.record, {}, false, b.record->local_stock > 0});
                }
                continue;
            }
            const bool supplied = std::ranges::any_of(buildings, [&](const auto& market) {
                return (market.object->kind == "MARKT" || market.object->kind == "KONTOR") &&
                    in_reach(b.where, std::max(1, b.object->reach), market.where);
            });
            if (!direct_delivery) {
                if (supplied) add_outlet(alcohol, b.where);
                continue;
            }
            const HouseKey key{city.island, b.record->x, b.record->y, b.record->id};
            if (!seen_taverns.insert(key).second) continue;
            TavernSupply tavern{b.where, b.record, {}, supplied, supplied && city_alcohol > 0};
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
        const auto* info = lookup(static_cast<std::uint16_t>(std::get<3>(h.key)));
        const auto& area = house_area.at(h.key);
        const auto count = economy.inhabitants.at(h.key);
        for (const auto& need : h.people->needs) {
            const int ware = need.ware == "WIRTSHAUS" ? alcohol : ware_id(need.ware, world.ware_types);
            if (ware < 0) continue;
            const double tons = count * need.amount / 100 / 60;
            auto& entry = demand[ware];
            entry.total += tons;
            if (direct_delivery && ware == alcohol) {
                const auto tavern = std::ranges::find_if(taverns, [&](const TavernSupply& candidate) {
                    return candidate.stocked && in_reach(area, std::max(1, info->reach), candidate.area);
                });
                if (tavern != taverns.end()) tavern->demand += tons;
                continue;
            }
            const auto it = outlets.find(ware);
            if (it != outlets.end() && std::ranges::any_of(it->second, [&](const auto& shop) {
                    return in_reach(area, std::max(1, info->reach), shop);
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
                auto& owed = tavern.record->tavern_demand;
                owed += tavern.demand;
                const int wanted = static_cast<int>(std::floor(owed + 1e-9));
                int sold = 0;
                bool available = (tavern_stock && tavern.record->local_stock > 0) || (tavern.market && city_alcohol > 0);
                if (tavern_stock) {
                    sold = std::min(wanted, tavern.record->local_stock);
                    tavern.record->local_stock -= sold;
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
void live(Economy& economy, const World& world, const ObjectLookup& lookup, StepReport& report) {
    if (!world.classes) return;
    const bool retail = economy.economy_rules >= EconomyRules::ResidentSales;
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
        std::map<HouseKey, Footprint> house_area;
        bool school = false;
        bool university = false;
        for (auto& b : world.islands[static_cast<std::size_t>(city.island)].buildings) {
            const AnlageInfo* object = lookup(b.id);
            if (!object || !city.owns(b.x, b.y)) continue;
            placed.push_back({object, footprint(*object, b.x, b.y, b.rotation), &b});
            house_area.try_emplace(HouseKey{city.island, b.x, b.y, b.id}, placed.back().where);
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
            const auto capacity = static_cast<std::int64_t>(knowledge_capacity(*world.classes, population, university));
            if (capacity > 0 || economy.study_seconds.contains(ci)) {
                auto& progress = economy.study_seconds[ci];
                progress = std::min(progress + 1, capacity * kKnowledgeSecondsPerPoint);
            }
            for (auto& project : economy.projects) {
                if (project.city != ci || project.seconds_left <= 0) continue;
                if (--project.seconds_left == 0) {
                    project.complete = true;
                    project.city = -1;
                    report.research_finished = true;
                }
            }
        }
        // A building need: the share of the houses needing it that have such a building in their
        // service area (houses without one: anywhere in the city).
        const auto reached = [&](const std::string& need) {
            std::vector<Footprint> there;
            for (const auto& p : placed) {
                if (meets(need, p.object->kind)) there.push_back(p.where);
            }
            int needing = 0, served = 0;
            for (const auto& h : houses) {
                if (std::none_of(h.people->needs.begin(), h.people->needs.end(), [&](const Need& n) { return n.ware == need; })) continue;
                ++needing;
                const AnlageInfo* object = lookup(static_cast<std::uint16_t>(std::get<3>(h.key)));
                const int reach = object ? object->reach : 0;
                const auto area = house_area.find(h.key);
                if (std::any_of(there.begin(), there.end(), [&](const Footprint& f) {
                        return reach <= 0 || area == house_area.end() || in_reach(area->second, reach, f);
                    })) {
                    ++served;
                }
            }
            return needing ? static_cast<double>(served) / needing : 0.0;
        };
        std::map<std::string, double, std::less<>> served;
        NeedSupply met;
        if (retail) {
            met = sell_to_residents(economy, world, lookup, ci, houses, placed, house_area, report);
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
            if (at < growth.size()) count += growth[at] / 60;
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
    for (const auto& need : cls->needs) {
        const auto supply = city_supply(economy, ci, need.ware);
        status.supplied = status.supplied && meets_upgrade_need(supply);
        std::optional<bool> service;
        if (ware_id(need.ware, world.ware_types) < 0) {
            service = std::ranges::any_of(buildings, [&](const IslandObject& b) {
                const auto* site = lookup(b.id);
                return site && meets(need.ware, site->kind) && city.owns(b.x, b.y) &&
                       (object->reach <= 0 || in_reach(area, object->reach, footprint(*site, b.x, b.y, b.rotation)));
            });
        }
        status.needs.push_back({need.ware, need.force, supply, service});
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

ResearchCost research_cost(ResearchTopic topic) {
    if (topic == ResearchTopic::WeavingMill) return {20, 300, 60};
    return {kStoneBridgeKnowledge, kStoneBridgeResearchGold, kStoneBridgeResearchSeconds};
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
    status.capacity = knowledge_capacity(*world.classes, population, university);
    if (const auto it = economy.study_seconds.find(city); it != economy.study_seconds.end()) {
        status.knowledge = std::min(status.capacity, static_cast<int>(it->second / kKnowledgeSecondsPerPoint));
    }
    const auto cost = research_cost(topic);
    const bool available = topic != ResearchTopic::WeavingMill || economy.economy_rules >= EconomyRules::ResearchUnlocks;
    status.can_start = available && !economy.research(topic).complete &&
                       std::ranges::none_of(economy.projects, [](const auto& project) { return project.seconds_left > 0; }) &&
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

bool weaving_mill_locked(const World& world, std::uint32_t id) {
    return id == 1005 && world.economy && world.economy->economy_rules >= EconomyRules::ResearchUnlocks &&
           !world.economy->research(ResearchTopic::WeavingMill).complete;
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

struct TransportTile {
    int directions;
    int height;
    int component = 0;
};

using RoadComponents = std::map<std::pair<int, int>, TransportTile>;
constexpr std::pair<int, int> kRoadDirections[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

struct HarvestSource {
    const AnlageInfo* growing;
    int tons_per_cycle;
    std::vector<IslandObject*> records;
    bool mature = true;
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
    bool secondary = false;
    bool enabled = true;
    double effort = 1;

    std::string_view raw() const { return secondary ? info->secondary_raw : info->raw; }
    int& stock() const { return secondary ? building->secondary_stock : building->local_stock; }
    double production_seconds() const { return secondary ? info->secondary_production_seconds : info->production_seconds; }
};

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

RoadComponents road_components(const Island& island, const ObjectLookup& lookup) {
    RoadComponents tiles;
    for (const auto& b : island.buildings) {
        const auto* info = lookup(b.id);
        if (!info) continue;
        if (is_road(*info)) tiles.try_emplace({b.x, b.y}, TransportTile{0b1111, b.height});
        if (info->kind == "BRUECKE") {
            // Bridge pieces run along x at rotations 0 and 2, and along y at rotations 1 and 3.
            tiles.try_emplace({b.x, b.y}, TransportTile{b.rotation & 1 ? 0b1010 : 0b0101, b.height});
        }
    }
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

std::vector<RoadComponents::const_iterator> adjoining_roads(const RoadComponents& roads, const Footprint& area) {
    std::vector<RoadComponents::const_iterator> result;
    const auto add = [&](int x, int y, int toward_building) {
        const auto tile = roads.find({x, y});
        if (tile == roads.end() || !(tile->second.directions & toward_building)) return;
        result.push_back(tile);
    };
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

void find_natural_inputs(Island& island, const ObjectLookup& lookup, std::vector<Workplace>& workplaces,
                         bool crop_growth, std::deque<HarvestSource>* harvest) {
    std::map<std::string_view, std::vector<Workplace*>> by_input;
    for (auto& work : workplaces) {
        if (work.wares.product < 0) continue;
        const int required = full_yield_fields(work.raw());
        if (required == 0) continue;
        work.wares.input = -1;
        work.resources = 0;
        work.full_yield = crop_growth ? required : 1;
        by_input[work.raw()].push_back(&work);
    }
    if (by_input.empty()) return;
    std::map<std::tuple<int, int, int>, HarvestSource*> seen;
    const auto use_resource = [&](IslandObject& object) {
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
                source = &harvest->emplace_back(HarvestSource{growing, tons, {&object}});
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
        int mature = 0;
        for (auto* field : work.harvest_sources) {
            if (!field->mature) continue;
            if (!harvest) harvest = field;
            if (++mature >= work.full_yield && !forestry) break;
        }
        work.resources = std::min(work.resources + mature, work.full_yield);
        const bool has_input = work.resources > 0 && (wares.input < 0 || source || can_use_stock());
        auto& b = *work.building;
        b.production_state[work.secondary ? 1 : 0] = has_input ? ProductionState::Working : ProductionState::Waiting;
        if (work.full_yield > 1) {
            auto& percent = pasture_needed(work) > 0 ? b.pasture_yield_percent : b.crop_yield_percent;
            percent = 100 * work.resources / work.full_yield;
        }
        if (forestry) b.ready_trees = mature;
        const std::size_t line = work.secondary ? 1 : 0;
        auto& done = economy.economy_rules >= EconomyRules::ProductionControls ? b.production_progress[line] :
            economy.progress[{island, b.x, b.y, b.id}][line];
        const double needed = work.production_seconds();
        if (work.resources > 0 && done < needed) done += work.effort * work.resources / work.full_yield;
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

using WalkTile = std::pair<int, int>;

struct TavernGround {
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

TavernGround tavern_ground(const Island& island, const RoadComponents& roads, const ObjectLookup& lookup) {
    TavernGround ground{island, roads, std::vector<bool>(island.heights.size())};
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

std::vector<WalkTile> foot_access(const TavernGround& ground, const Footprint& area) {
    std::vector<WalkTile> access;
    const auto add = [&](WalkTile tile) {
        if (ground.walkable(tile)) access.push_back(tile);
    };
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
std::vector<WalkTile> find_foot_route(const TavernGround& ground, const Footprint& start, const Priority& priority) {
    auto queue = foot_access(ground, start);
    std::map<WalkTile, WalkTile> parent;
    for (const auto tile : queue) parent.emplace(tile, tile);
    std::optional<WalkTile> destination;
    int best = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto current = queue[i];
        const int score = priority(current);
        if (score > best) {
            destination = current;
            best = score;
            if (best == 2) break;
        }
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

TavernDelivery plan_tavern_delivery(const TavernGround& ground, const Workplace& tavern,
                                    const std::map<CollectionSite, const Workplace*>& sources, int city_stock) {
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
        for (const auto tile : foot_access(ground, source->area)) {
            const auto [it, added] = stops.try_emplace(tile, Stop{site, producer});
            if (!added && producer && !it->second.producer) it->second = {site, true};
            has_producer = has_producer || producer;
        }
    }
    if (stops.empty()) return {};

    TavernDelivery delivery;
    delivery.route = find_foot_route(ground, tavern.area, [&](WalkTile tile) {
        const auto stop = stops.find(tile);
        if (stop == stops.end()) return 0;
        return stop->second.producer || !has_producer ? 2 : 1;
    });
    if (!delivery.route.empty()) delivery.source = stops.at(delivery.route.back()).source;
    return delivery;
}

constexpr int kTavernPorterCapacity = 2;

void supply_taverns(Economy& economy, int island, const TavernGround& ground, const CitySupply& supply,
                    int alcohol, int& city_stock, std::set<HouseKey>& active_taverns) {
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
                        auto detour = find_foot_route(ground, tavern->area, [&](WalkTile tile) {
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
        auto delivery = plan_tavern_delivery(ground, *tavern, sources, city_stock);
        if (!delivery.route.empty()) economy.tavern_deliveries.emplace(key, std::move(delivery));
    }
}

}  // namespace

StepReport step(Economy& economy, const World& world, const ObjectLookup& lookup) {
    StepReport report;
    ++economy.seconds;
    const int human = human_player(world.players);
    if (human < 0) return report;
    auto& player = world.players[static_cast<std::size_t>(human)];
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
            const auto lines = production_lines(*object, world.ware_types, economy.economy_rules);
            const auto wares = lines[0];
            Workplace work{&b, object, city, wares, footprint(*object, b.x, b.y, b.rotation)};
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
                find_natural_inputs(island, lookup, workplaces, crop_growth, harvest_cycles ? &sources : nullptr);
            }
            if (pastures) find_pastures(island, lookup, workplaces);
            const bool needs_road = economy.economy_rules >= EconomyRules::RoadCollection;
            const auto roads = needs_road ? road_components(island, lookup) : RoadComponents{};
            std::map<City*, CitySupply> supply;
            for (auto& work : workplaces) {
                auto& city_supply = supply[work.city];
                const bool market = work.info->kind == "KONTOR" || work.info->kind == "MARKT";
                if (needs_road && (market || work.wares.product >= 0)) work.road_access = adjoining_roads(roads, work.area);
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
                std::optional<TavernGround> ground;
                for (auto* city : cities) {
                    const auto city_supply = supply.find(city);
                    if (city_supply != supply.end()) {
                        if (!city_supply->second.taverns.empty()) {
                            if (!ground) ground.emplace(tavern_ground(island, roads, lookup));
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
        }
        if (plants_changed) report.plant_islands_changed.push_back(static_cast<int>(i));
    }
    if (timed_collection) std::erase_if(economy.collection_carts, [&](const auto& cart) { return !depots.contains(cart.first); });
    if (tavern_deliveries) {
        std::erase_if(economy.tavern_deliveries, [&](const auto& delivery) { return !active_taverns.contains(delivery.first); });
    }
    report.arrived = sail(world, 1.0f);
    report.trade_departed = service_trade_routes(world, lookup);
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
