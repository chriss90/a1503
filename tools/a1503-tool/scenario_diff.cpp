// SPDX-License-Identifier: GPL-3.0-or-later
#include "scenario_diff.hpp"

#include "a1503/assets/scenario_file.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <ostream>
#include <set>
#include <sstream>
#include <utility>

namespace a1503::tool {
namespace {

using namespace a1503::assets;
using Tile = std::pair<int, int>;

template <typename Map, typename Compare>
void for_keys(const Map& before, const Map& after, const Compare& compare) {
    auto lhs = before.begin(), rhs = after.begin();
    const typename Map::mapped_type empty{};
    const auto less = before.key_comp();
    while (lhs != before.end() || rhs != after.end()) {
        if (rhs == after.end() || (lhs != before.end() && less(lhs->first, rhs->first))) {
            compare(lhs->first, lhs->second, empty);
            ++lhs;
        } else if (lhs == before.end() || less(rhs->first, lhs->first)) {
            compare(rhs->first, empty, rhs->second);
            ++rhs;
        } else {
            compare(lhs->first, lhs->second, rhs->second);
            ++lhs;
            ++rhs;
        }
    }
}

template <typename T, typename GetKey>
auto by_key(const std::vector<T>& records, const GetKey& key) {
    std::map<decltype(key(records.front())), std::vector<const T*>> groups;
    for (const auto& record : records) groups[key(record)].push_back(&record);
    return groups;
}

template <typename T, typename Compare>
void compare_records(std::ostream& out, const std::string& label, const std::vector<const T*>& before,
                     const std::vector<const T*>& after, const Compare& compare) {
    if (before.size() > 1 || after.size() > 1) {
        out << label << " ambiguous key (" << before.size() << " -> " << after.size() << " records)\n";
    } else if (before.empty() || after.empty()) {
        out << label << (before.empty() ? " added\n" : " removed\n");
    } else {
        std::ostringstream changes;
        compare(changes, *before.front(), *after.front());
        if (const auto text = changes.str(); !text.empty()) out << label << "\n" << text;
    }
}

template <typename T>
void changed(std::ostream& out, const char* label, const T& before, const T& after) {
    if (before != after) out << "  " << label << " " << before << " -> " << after << '\n';
}

std::string point(int x, int y) { return std::to_string(x) + "," + std::to_string(y); }

template <typename Number>
std::string raw_number(const std::optional<Number>& number) {
    return number ? std::to_string(*number) : "missing";
}

std::string crop_list(const Island& island) {
    std::ostringstream text;
    for (const auto& crop : island.crop_records) text << " " << crop;
    return text.str();
}

auto waterway_records(const Island& island) {
    std::vector<std::tuple<std::uint16_t, int, int, int, int, int>> keys;
    keys.reserve(island.waterways.size());
    for (const auto& b : island.waterways) keys.emplace_back(b.id, b.x, b.y, b.rotation, b.height, b.counter);
    std::ranges::sort(keys);
    return keys;
}

std::string colour_byte(const Player& p) {
    return raw_number(p.raw_colour);
}

std::string colour_name(const Player& p) {
    return p.colour >= 0 && static_cast<std::size_t>(p.colour) < kPlayerColours.size()
        ? kPlayerColours[static_cast<std::size_t>(p.colour)].name : "unspecified";
}

std::string island_label(const Scenario& scenario, const City& city) {
    if (city.island < 0 || static_cast<std::size_t>(city.island) >= scenario.islands.size()) return "unresolved";
    const auto& island = scenario.islands[static_cast<std::size_t>(city.island)];
    return std::to_string(island.number) + " at " + point(island.x, island.y);
}

std::string ware_key(const Scenario& scenario, std::size_t index) {
    if (index >= scenario.ware_types.size() || scenario.ware_types[index].empty() ||
        scenario.ware_types[index] == "UNUSED") return "#" + std::to_string(index);
    return scenario.ware_types[index];
}

auto stock_by_ware(const Scenario& scenario, const City& city) {
    std::map<std::string, std::int64_t> stock;
    for (std::size_t i = 0; i < city.stock.size(); ++i) {
        if (city.stock[i]) stock[ware_key(scenario, i)] += city.stock[i];
    }
    return stock;
}

using TradeWords = std::array<std::uint16_t, 3>;
auto trade_by_ware(const Scenario& scenario, const std::vector<ScenarioTradeEntry>& records) {
    std::map<std::string, std::vector<TradeWords>> result;
    for (const auto& row : records) {
        result[ware_key(scenario, row.ware)].push_back({row.first_word, row.third_word, row.fourth_word});
    }
    for (auto& [ware, entries] : result) std::ranges::sort(entries);
    return result;
}

void trade_words(std::ostream& out, const std::vector<TradeWords>& records) {
    if (records.empty()) out << "-";
    for (const auto& [first, third, fourth] : records) out << " [" << first << "," << third << "," << fourth << "]";
}

auto territory_by_field(const City& city) {
    std::set<Tile> fields;
    for (const auto& block : city.territory) {
        for (int bit = 0; bit < 64; ++bit) {
            if ((block.mask >> bit) & 1u) fields.emplace(block.x + bit % 8, block.y + bit / 8);
        }
    }
    return fields;
}

std::string slice_data(const std::optional<std::array<float, 2>>& value) {
    if (!value) return "-";
    std::ostringstream out;
    out.precision(9);
    out << (*value)[0] << "," << (*value)[1] << " [0x" << std::hex << std::bit_cast<std::uint32_t>((*value)[0])
        << ",0x" << std::bit_cast<std::uint32_t>((*value)[1]) << "]";
    return out.str();
}

void crew_data(std::ostream& out, const std::vector<CrewMember>& crew) {
    out << "[";
    for (std::size_t i = 0; i < crew.size(); ++i) {
        if (i) out << " ";
        const auto& member = crew[i];
        out << member.number << "/" << member.figure << "/" << member.third_word;
        if (!member.crew.empty()) crew_data(out, member.crew);
    }
    out << "]";
}

void compare_city(std::ostream& out, const Scenario& before, const Scenario& after, const City& lhs, const City& rhs) {
    changed(out, "name", lhs.name, rhs.name);
    changed(out, "world origin", point(lhs.x, lhs.y), point(rhs.x, rhs.y));
    changed(out, "island", island_label(before, lhs), island_label(after, rhs));
    if (lhs.territory != rhs.territory) {
        const auto old_fields = territory_by_field(lhs), new_fields = territory_by_field(rhs);
        if (old_fields != new_fields) {
            const auto count_new = [](const auto& a, const auto& b) {
                return std::ranges::count_if(a, [&](const auto& tile) { return !b.contains(tile); });
            };
            out << "  territory " << old_fields.size() << " -> " << new_fields.size()
                << " (island-local: +" << count_new(new_fields, old_fields) << " -" << count_new(old_fields, new_fields) << ")\n";
        }
    }

    const auto old_stock = stock_by_ware(before, lhs), new_stock = stock_by_ware(after, rhs);
    for_keys(old_stock, new_stock, [&](const auto& ware, auto a, auto b) {
        if (a != b) out << "  stock " << ware << " " << a << " -> " << b << " t\n";
    });
    const auto stock_at = [](const auto& stock, const auto& ware) {
        const auto found = stock.find(ware);
        return found == stock.end() ? 0 : found->second;
    };
    const auto diff_trade = [&](const char* chunk, const auto& a, const auto& b) {
        for_keys(trade_by_ware(before, a), trade_by_ware(after, b), [&](const auto& ware, const auto& old, const auto& now) {
            if (old == now) return;
            out << "  " << chunk << " " << ware << " ";
            trade_words(out, old);
            out << " -> ";
            trade_words(out, now);
            out << " (stock " << stock_at(old_stock, ware) << " -> " << stock_at(new_stock, ware) << " t)\n";
        });
    };
    diff_trade("VK", lhs.sells, rhs.sells);
    diff_trade("EK", lhs.buys, rhs.buys);

    const auto anchor = [](const CityBuilding& b) { return Tile{b.x, b.y}; };
    for_keys(by_key(lhs.buildings, anchor), by_key(rhs.buildings, anchor), [&](Tile tile, const auto& a, const auto& b) {
        compare_records(out, "  building " + point(tile.first, tile.second), a, b,
                        [&](std::ostream& inner, const CityBuilding& old, const CityBuilding& now) {
            changed(inner, "  KONTID", old.warehouse, now.warehouse);
            changed(inner, "  SLICE", slice_data(old.slice), slice_data(now.slice));
            if (old.crew != now.crew) {
                inner << "    CREW ";
                crew_data(inner, old.crew);
                inner << " -> ";
                crew_data(inner, now.crew);
                inner << "\n";
            }
        });
    });
}

}  // namespace

int scenario_diff(const std::filesystem::path& before_path, const std::filesystem::path& after_path, std::ostream& out,
                  std::optional<std::pair<int, int>> city_filter) {
    const auto before = load_scenario(before_path), after = load_scenario(after_path);
    out << before_path.filename().string() << " -> " << after_path.filename().string() << "\n";
    std::ostringstream changes;
    if (!city_filter) {
        changed(changes, "world size", point(before.width, before.height), point(after.width, after.height));
        changed(changes, "embedded islands", before.islands.size(), after.islands.size());
        changed(changes, "island links", before.links.size(), after.links.size());
        const auto player = [](const Player& p) { return p.number; };
        for_keys(by_key(before.players, player), by_key(after.players, player), [&](int number, const auto& a, const auto& b) {
            compare_records(changes, "Player " + std::to_string(number), a, b,
                            [&](std::ostream& inner, const Player& lhs, const Player& rhs) {
                changed(inner, "name", lhs.name, rhs.name);
                changed(inner, "alias", lhs.alias, rhs.alias);
                changed(inner, "people", lhs.people, rhs.people);
                changed(inner, "kind", lhs.kind, rhs.kind);
                changed(inner, "gold", lhs.money, rhs.money);
                changed(inner, "HEAD[76]", colour_byte(lhs), colour_byte(rhs));
                changed(inner, "colour", colour_name(lhs), colour_name(rhs));
            });
        });
        const auto island = [](const Island& entry) { return entry.number; };
        for_keys(by_key(before.islands, island), by_key(after.islands, island), [&](auto number, const auto& a, const auto& b) {
            compare_records(changes, "Island " + std::to_string(number), a, b,
                            [&](std::ostream& inner, const Island& lhs, const Island& rhs) {
                changed(inner, "position", point(lhs.x, lhs.y), point(rhs.x, rhs.y));
                changed(inner, "size", point(lhs.width, lhs.height), point(rhs.width, rhs.height));
                changed(inner, "climate", lhs.climate, rhs.climate);
                changed(inner, "DISCOVER", raw_number(lhs.discover_raw), raw_number(rhs.discover_raw));
                changed(inner, "KONTORID", raw_number(lhs.warehouse_id_raw), raw_number(rhs.warehouse_id_raw));
                changed(inner, "ANBAU", crop_list(lhs), crop_list(rhs));
                changed(inner, "damaged FLUESSE blocks", lhs.invalid_waterway_blocks, rhs.invalid_waterway_blocks);
                const auto old_water = waterway_records(lhs), new_water = waterway_records(rhs);
                if (old_water != new_water) {
                    std::size_t common = 0;
                    auto old = old_water.begin(), now = new_water.begin();
                    while (old != old_water.end() && now != new_water.end()) {
                        if (*old < *now) ++old;
                        else if (*now < *old) ++now;
                        else {
                            ++common;
                            ++old;
                            ++now;
                        }
                    }
                    inner << "  FLUESSE " << old_water.size() << " -> " << new_water.size()
                          << " (+" << new_water.size() - common << " -" << old_water.size() - common << ")\n";
                }
            });
        });
        const auto link = [](const IslandLink& entry) { return Tile{entry.x, entry.y}; };
        for_keys(by_key(before.links, link), by_key(after.links, link), [&](Tile tile, const auto& a, const auto& b) {
            compare_records(changes, "Island link at " + point(tile.first, tile.second), a, b,
                            [&](std::ostream& inner, const IslandLink& lhs, const IslandLink& rhs) {
                changed(inner, "size", point(lhs.width, lhs.height), point(rhs.width, rhs.height));
                changed(inner, "path", lhs.path, rhs.path);
                changed(inner, "stored value", lhs.value, rhs.value);
            });
        });
        for (std::size_t i = 0; i < std::max(before.ware_types.size(), after.ware_types.size()); ++i) {
            const auto left = i < before.ware_types.size() ? before.ware_types[i] : "-";
            const auto right = i < after.ware_types.size() ? after.ware_types[i] : "-";
            if (left != right) changes << "  WARETYPE #" << i << " " << left << " -> " << right << "\n";
        }
    }
    const auto city = [](const City& c) { return std::pair{c.player, c.number}; };
    const auto old_cities = by_key(before.cities, city), new_cities = by_key(after.cities, city);
    if (city_filter && !old_cities.contains(*city_filter) && !new_cities.contains(*city_filter)) {
        out << "City " << city_filter->second << " of player " << city_filter->first << " absent in both files\n";
        return 1;
    }
    for_keys(old_cities, new_cities, [&](auto key, const auto& a, const auto& b) {
        if (city_filter && key != *city_filter) return;
        const auto label = "City " + std::to_string(key.second) + " of player " + std::to_string(key.first);
        const auto compare = [&](std::ostream& inner, const City& lhs, const City& rhs) {
            compare_city(inner, before, after, lhs, rhs);
        };
        if (a.size() <= 1 && b.size() <= 1) {
            compare_records(changes, label, a, b, compare);
            return;
        }
        // Some authored players use the same city number for several settlements.
        const auto positions = [](const std::vector<const City*>& cities) {
            std::map<Tile, std::vector<const City*>> by_position;
            for (const auto* record : cities) by_position[{record->x, record->y}].push_back(record);
            return by_position;
        };
        for_keys(positions(a), positions(b), [&](Tile tile, const auto& lhs, const auto& rhs) {
            compare_records(changes, label + " at " + point(tile.first, tile.second), lhs, rhs, compare);
        });
    });
    const auto text = changes.str();
    out << (text.empty() ? "No differences in compared records\n" : text);
    return out ? 0 : 1;
}

}  // namespace a1503::tool
