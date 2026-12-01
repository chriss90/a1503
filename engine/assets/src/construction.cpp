// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/construction.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>

namespace a1503::assets {

namespace {

constexpr int kLandHeight = 48;

struct TabSource {
    const char* key;
    const char* thumbnail;
};
// In the order of [TOOLTIP:BAUMENU_EX].
constexpr TabSource kTabs[] = {
    {"DIVERSES", "THUMBNAILDIVERSES"}, {"WEG", "THUMBNAILWEG"},         {"LANDWIRTSCHAFT", "THUMBNAILLANDWIRTSCHAFT"},
    {"HANDWERK", "THUMBNAILHANDWERK"}, {"SCHIFF", "THUMBNAILSEEFAHRT"}, {"BERGBAU", "THUMBNAILBERGBAU"},
    {"MILITAR", "THUMBNAILMILITAR"}, {"WIGWAMS", "THUMBNAILZIERDE"},
};

std::string trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    return std::string(text);
}

std::string lower(std::string_view text) {
    std::string out(text);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// A button's objects: those of its name; for "<name> II" and "<name> III" the second and third
// object of <name> (the warehouses' levels are all called "Warehouse"); else the one name with the
// same last word whose first word starts alike ("Fishing hut", "Fisherman's hut").
std::vector<std::uint16_t> match_button(const std::map<std::string, std::vector<std::uint16_t>>& by_name,
                                        const std::string& name) {
    if (const auto it = by_name.find(name); it != by_name.end()) return it->second;
    for (const auto& [suffix, level] : {std::pair<std::string_view, std::size_t>{" III", 2}, {" II", 1}}) {
        if (!name.ends_with(suffix)) continue;
        const auto it = by_name.find(name.substr(0, name.size() - suffix.size()));
        if (it != by_name.end() && it->second.size() > level) return {it->second[level]};
        return {};
    }
    const auto first_and_last = [](const std::string& text) {
        const std::string l = lower(text);
        const auto space = l.find(' ');
        const auto last_space = l.rfind(' ');
        if (space == std::string::npos) return std::pair<std::string, std::string>{};
        return std::pair<std::string, std::string>{l.substr(0, std::min<std::size_t>(4, space)), l.substr(last_space + 1)};
    };
    const auto wanted = first_and_last(name);
    if (wanted.first.size() < 4) return {};
    const std::vector<std::uint16_t>* found = nullptr;
    for (const auto& [other, ids] : by_name) {
        if (first_and_last(other) != wanted) continue;
        if (found) return {};  // not one
        found = &ids;
    }
    return found ? *found : std::vector<std::uint16_t>{};
}

bool is_plant(const AnlageInfo& object) {
    return object.kind.starts_with("ROHST") || object.ware == "BAUM" || object.ware == "GRAS";
}

}  // namespace

bool is_clearable_plant(const AnlageInfo& object) {
    // Fish and the grass-textured cliff pieces aren't vegetation on the map.
    return is_plant(object) && object.kind != "KLIPPE" && object.id != 10 && object.ware != "FISCH";
}

// Buttons whose name [ANLAGEN] spells otherwise, by tab and place in the menu (the same in every
// language): their objects, found by kind and [ANLAGEN] name in Anlagen.dat (English names here).
struct ExtraButton {
    const char* tab;
    std::size_t index;
    std::initializer_list<std::uint16_t> ids;
};
const ExtraButton kExtraButtons[] = {
    {"DIVERSES", 0, {501, 503, 505, 507, 509}},  // House: the pioneers' houses (PIONIER)
    {"DIVERSES", 1, {580, 581, 582, 583}},       // Aristocrat's house (ARISTOKRATEN)
    {"DIVERSES", 4, {1335}},                     // Small tavern: "Tavern" (WIRT)
    {"WEG", 2, {2550}},                          // Marketplace 1, 2: "Marketplace" (ZIERDE)
    {"WEG", 3, {2551}},
    {"LANDWIRTSCHAFT", 18, {823}},               // Medicinal herb plantation: "Herb plantation"
    {"LANDWIRTSCHAFT", 19, {744}},               // Medicinal herb field: "Medicinal herbs"
    {"LANDWIRTSCHAFT", 23, {724}},               // Sugarcane field: "Sugarcane"
    {"HANDWERK", 6, {1013}},                     // Rum distillery: "Distillery"
    {"HANDWERK", 7, {1008}},                     // Tobacco manufactory: "Tobacco factory"
    {"HANDWERK", 8, {1030}},                     // Rope maker: "Ropemaker"
    {"HANDWERK", 9, {1028}},                     // Whale oil manufactory: "Whale oil factory"
    {"MILITAR", 3, {2240}},                      // City wall: "Wall" (MAUER)
};

std::vector<BuildTab> load_build_menu(const TextFile& texts, const ObjectLookup& lookup,
                                      const std::vector<std::uint16_t>& all_ids) {
    // Object names -> ids (only objects that can be built and have graphics).
    std::map<std::string, std::vector<std::uint16_t>> by_name;
    for (const auto id : all_ids) {
        const AnlageInfo* object = lookup(id);
        if (!object || object->infra_min.empty() || object->sprites[0].empty()) continue;
        if (const auto name = texts.entry("ANLAGEN", id)) by_name[trim(*name)].push_back(id);
    }
    for (auto& [name, ids] : by_name) {
        // Ids in Anlagen.dat and Anlagen.addon come twice.
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    }

    std::vector<BuildTab> tabs;
    for (std::size_t t = 0; t < std::size(kTabs); ++t) {
        BuildTab tab;
        tab.key = kTabs[t].key;
        tab.thumbnail = kTabs[t].thumbnail;
        tab.name = texts.line("TOOLTIP:BAUMENU_EX", t, tab.key);
        const auto* lines = texts.section("TOOLTIP:BAUMENU_" + tab.key);
        if (!lines) continue;
        if (tab.key == "WIGWAMS") {
            // Order of the decoration thumbnails. The empty slot precedes the cathedral.
            constexpr std::uint16_t ids[]{2556, 2672, 2553, 1380, 2559, 2566, 2780, 1381, 2563, 2567, 2554,
                                          1382, 2560, 2568, 2555, 1383, 2561, 2569, 0, 1330, 2564};
            for (std::size_t i = 0; i < std::size(ids); ++i) {
                BuildButton button;
                if (ids[i]) {
                    const auto line = texts.line("TOOLTIP:BAUMENU_WIGWAMS", i - (i > 18 ? 1 : 0), "");
                    button.name = trim(line.substr(0, line.find("\\n")));
                    if (const auto* object = lookup(ids[i]); object && !object->infra_min.empty() && !object->sprites[0].empty()) {
                        button.ids.push_back(ids[i]);
                    }
                }
                tab.buttons.push_back(std::move(button));
            }
            tabs.push_back(std::move(tab));
            continue;
        }
        // Each button's line comes twice.
        for (std::size_t i = 0; i < lines->size(); i += 2) {
            const std::string line = (*lines)[i];
            if (trim(line).empty()) continue;
            BuildButton button;
            const auto newline = line.find("\\n");
            button.name = trim(line.substr(0, newline));
            if (newline != std::string::npos) {
                std::string needs = trim(line.substr(newline + 2));
                if (needs.starts_with("%d0 ")) needs = needs.substr(4);
                button.needs = needs;
            }
            button.ids = match_button(by_name, button.name);
            if (button.ids.empty()) {
                for (const auto& extra : kExtraButtons) {
                    if (tab.key != extra.tab || extra.index != tab.buttons.size()) continue;
                    for (const auto id : extra.ids) {
                        const AnlageInfo* object = lookup(id);
                        if (object && !object->infra_min.empty() && !object->sprites[0].empty()) button.ids.push_back(id);
                    }
                }
            }
            tab.buttons.push_back(std::move(button));
        }
        tabs.push_back(std::move(tab));
    }
    return tabs;
}

Footprint footprint(const AnlageInfo& object, int x, int y, int rotation) {
    const bool across = (rotation & 1) != 0;
    return Footprint{x, y, across ? object.size_y : object.size_x, across ? object.size_x : object.size_y};
}

namespace {
// The fields between two spans [a, a + a_len) and [b, b + b_len): 0 if they meet.
int gap(int a, int a_len, int b, int b_len) { return std::max({0, b - (a + a_len - 1), a - (b + b_len - 1)}); }
}  // namespace

bool in_reach(const Footprint& from, int reach, const Footprint& to) {
    const int dx = gap(from.x, from.width, to.x, to.width);
    const int dy = gap(from.y, from.height, to.y, to.height);
    return dx * dx + dy * dy < reach * reach;
}

bool in_reach(const Footprint& from, int reach, int x, int y) { return in_reach(from, reach, Footprint{x, y, 1, 1}); }

const char* refusal_text(Refusal refusal) {
    switch (refusal) {
    case Refusal::None: return "can be built here";
    case Refusal::OutsideIsland: return "not on this island";
    case Refusal::Water: return "needs land";
    case Refusal::NotLevel: return "needs level ground";
    case Refusal::Occupied: return "something is built there";
    case Refusal::Rocks: return "rocks in the way";
    case Refusal::NotYet: return "stone bridges require research";
    case Refusal::WeavingResearch: return "weaving mills require research";
    case Refusal::MiningResearch: return "large ore mines require research";
    case Refusal::MiningSite: return "requires a marked mountain site";
    case Refusal::MineralClimate: return "this mineral requires a different climate";
    case Refusal::MineralDeposit: return "needs a surveyed deposit";
    case Refusal::CivicResearch: return "requires research";
    case Refusal::Shore: return "needs the shore: land behind, sea in front";
    case Refusal::NotABuilding: return "cannot be built";
    case Refusal::NotYourLand: return "not in a city of yours";
    case Refusal::TooExpensive: return "not enough";
    case Refusal::SecondCity: return "you have a city on this island already";
    case Refusal::OthersLand: return "another city's land";
    case Refusal::Locked: return "none of your cities meets the population requirement";
    case Refusal::NoShip: return "your ship must lie near (16 fields)";
    case Refusal::Pier: return "a pier needs a coastal road or another pier";
    case Refusal::Bridge: return "needs two level banks and a span of 2 to 4 water fields";
    }
    return "";
}

bool is_coastal(const AnlageInfo& object) {
    const std::string& k = object.kind;
    return k == "PIER" || k == "KONTOR" || k.starts_with("WERFT") || k == "FISCHER" || k == "WALFAENGER" || k == "BRUECKE";
}

bool is_shore_building(const AnlageInfo& object) {
    return is_coastal(object) && object.kind != "PIER" && object.kind != "BRUECKE";
}

std::uint16_t road_pier(const AnlageInfo& object) {
    if (!is_road(object)) return 0;
    if (object.title.starts_with("Feldweg")) return 2529;
    if (object.title.starts_with("Pflasterstrasse")) return 2509;
    return 0;
}

namespace {

int pier_rotation(const Island& island, const ObjectLookup& lookup, int x, int y) {
    constexpr int directions[4][3] = {{1, 0, 0}, {0, 1, 3}, {-1, 0, 2}, {0, -1, 1}};
    for (const auto& [dx, dy, rotation] : directions) {
        for (const auto& b : island.buildings) {
            if (b.x != x + dx || b.y != y + dy || b.height != kLandHeight) continue;
            const auto* info = lookup(b.id);
            if (info && (is_road(*info) || info->kind == "PIER")) return rotation;
        }
    }
    return -1;
}

// Shore buildings: see the header. Footprint `f` is inside the island.
Refusal check_shore(const Island& island, const Footprint& f, int rotation) {
    const int r = rotation & 3;
    const int depth = (r & 1) ? f.width : f.height;   // from the land side to the sea side
    const int across = (r & 1) ? f.height : f.width;
    // HEIGHT at depth d (-1: the row behind the building), across a; -1 outside the island.
    const auto height = [&](int d, int a) {
        int x = 0;
        int y = 0;
        switch (r) {
        case 0: x = f.x + a; y = f.y + d; break;
        case 1: x = f.x + d; y = f.y + a; break;
        case 2: x = f.x + a; y = f.y + f.height - 1 - d; break;
        default: x = f.x + f.width - 1 - d; y = f.y + a; break;
        }
        if (x < 0 || y < 0 || x >= island.width || y >= island.height) return -1;
        return static_cast<int>(island.height_at(x, y));
    };
    bool land_behind = false;
    for (int a = 0; a < across; ++a) {
        bool water = false;
        for (int d = 0; d < depth; ++d) {
            const int h = height(d, a);
            if (h < kLandHeight) {
                water = true;
            } else if (water) {
                return Refusal::Shore;  // land again after water
            } else if (h != kLandHeight) {
                return Refusal::NotLevel;  // land above the beach
            }
        }
        if (height(-1, a) >= kLandHeight) land_behind = true;
        if (height(depth - 1, a) >= kLandHeight) return Refusal::Shore;  // the front row is all water
    }
    return land_behind ? Refusal::None : Refusal::Shore;
}

PlacementCheck check_terrain_placement(const Island& island, const ObjectLookup& lookup, const AnlageInfo& object,
                                       int x, int y, int rotation, std::size_t ignore, bool mountain) {
    PlacementCheck check;
    if (object.infra_min.empty()) {
        check.refusal = Refusal::NotABuilding;
        return check;
    }
    const Footprint f = footprint(object, x, y, rotation);
    if (f.x < 0 || f.y < 0 || f.x + f.width > island.width || f.y + f.height > island.height) {
        check.refusal = Refusal::OutsideIsland;
        return check;
    }
    if (is_shore_building(object)) {
        check.refusal = check_shore(island, f, rotation);
        if (!check.ok()) return check;
    } else if (object.kind == "BRUECKE") {
        if (island.height_at(x, y) >= kLandHeight) {
            check.refusal = Refusal::Bridge;
            return check;
        }
    } else if (object.kind == "PIER") {
        check.pier_rotation = pier_rotation(island, lookup, x, y);
        if (island.height_at(x, y) > kLandHeight || check.pier_rotation < 0) {
            check.refusal = Refusal::Pier;
            return check;
        }
    } else {
        const int level = island.height_at(f.x, f.y);
        int lowest = level;
        for (int fy = f.y; fy < f.y + f.height; ++fy) {
            for (int fx = f.x; fx < f.x + f.width; ++fx) {
                const int h = island.height_at(fx, fy);
                if (h < kLandHeight) {
                    check.refusal = Refusal::Water;
                    return check;
                }
                lowest = std::min(lowest, h);
                if (!mountain && h != level) {
                    check.refusal = Refusal::NotLevel;
                    return check;
                }
            }
        }
        if (mountain) check.mine_base_height = lowest;
    }
    // Other buildings and roads.
    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
        if (i == ignore) continue;
        const auto& b = island.buildings[i];
        if (mountain && ignore < island.buildings.size()) {
            const auto& previous = island.buildings[ignore];
            if (b.id == previous.id && b.x == previous.x && b.y == previous.y && b.rotation == previous.rotation) continue;
        }
        const AnlageInfo* other = lookup(b.id);
        if (!other) continue;
        const Footprint g = footprint(*other, b.x, b.y, b.rotation);
        if (f.x < g.x + g.width && g.x < f.x + f.width && f.y < g.y + g.height && g.y < f.y + f.height) {
            check.refusal = Refusal::Occupied;
            check.blocker = b.id;
            return check;
        }
    }
    // Nature: plants are cleared, everything else blocks.
    for (std::size_t i = 0; i < island.objects.size(); ++i) {
        const auto& o = island.objects[i];
        const AnlageInfo* other = lookup(o.id);
        if (!other) continue;
        const Footprint g = footprint(*other, o.x, o.y, o.rotation);
        if (!(f.x < g.x + g.width && g.x < f.x + f.width && f.y < g.y + g.height && g.y < f.y + f.height)) continue;
        if (mountain && (other->kind == "FELSEN" || other->kind == "KLIPPE" || other->kind == "STEIN")) continue;
        if (is_plant(*other) || other->sprites[0].empty()) {
            check.cleared.push_back(i);
        } else {
            check.refusal = Refusal::Rocks;
            check.blocker = o.id;
            check.cleared.clear();
            return check;
        }
    }
    return check;
}

}  // namespace

PlacementCheck check_placement(const Island& island, const ObjectLookup& lookup, const AnlageInfo& object, int x,
                               int y, int rotation, std::size_t ignore) {
    return check_terrain_placement(island, lookup, object, x, y, rotation, ignore, false);
}

std::vector<DepositSurvey> survey_deposits(const Island& island) {
    constexpr double max_distance_squared = 16.0;
    std::vector<DepositSurvey> result(island.mining_occurrences.size());
    std::vector<int> nearby(island.mining_sites.size());
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto& deposit = island.mining_occurrences[i];
        if (!std::isfinite(deposit.x) || !std::isfinite(deposit.y)) continue;
        auto& found = result[i];
        auto shortest = std::numeric_limits<double>::infinity();
        bool tied = false;
        for (std::size_t j = 0; j < island.mining_sites.size(); ++j) {
            const auto& site = island.mining_sites[j];
            const double dx = static_cast<double>(deposit.x) - site.x;
            const double dy = static_cast<double>(deposit.y) - site.y;
            const double d = dx * dx + dy * dy;
            if (d == shortest) {
                tied = true;
            } else if (d < shortest) {
                shortest = d;
                found.site = j;
                tied = false;
            }
        }
        if (!found.site) continue;
        found.distance = std::sqrt(shortest);
        if (shortest > max_distance_squared) {
            found.match = DepositMatch::TooFar;
        } else if (tied) {
            found.match = DepositMatch::Tie;
            for (std::size_t j = 0; j < island.mining_sites.size(); ++j) {
                const auto& site = island.mining_sites[j];
                const double dx = static_cast<double>(deposit.x) - site.x;
                const double dy = static_cast<double>(deposit.y) - site.y;
                if (dx * dx + dy * dy == shortest) ++nearby[j];
            }
        } else {
            ++nearby[*found.site];
            found.match = DepositMatch::Linked;
        }
    }
    for (std::size_t i = 0; i < result.size(); ++i) {
        auto& found = result[i];
        if (found.match != DepositMatch::Linked) continue;
        const auto raw = island.mining_occurrences[i].raw_value;
        if (nearby[*found.site] != 1) found.match = DepositMatch::SharedSite;
        else if (island.climate == 0 || raw == 0 || raw > static_cast<unsigned>(std::numeric_limits<int>::max())) {
            found.match = DepositMatch::Unmodelled;
        }
    }
    return result;
}

void prepare_ore_reserves(Island& island) {
    if (island.ore_reserves) return;
    auto& reserves = island.ore_reserves.emplace();
    const auto survey = survey_deposits(island);
    for (std::size_t i = 0; i < survey.size(); ++i) {
        if (survey[i].match != DepositMatch::Linked) continue;
        const auto& site = island.mining_sites[*survey[i].site];
        const int tons = static_cast<int>(island.mining_occurrences[i].raw_value);
        reserves.try_emplace(std::pair{site.x, site.y}, OreReserve{tons, tons});
    }
}

const OreReserve* ore_reserve_at(const Island& island, int x, int y) {
    if (!island.ore_reserves) return nullptr;
    const auto reserve = island.ore_reserves->find({x, y});
    return reserve == island.ore_reserves->end() ? nullptr : &reserve->second;
}

std::uint16_t ore_mine_upgrade(std::uint32_t id) {
    if (id == 1205) return 1216;
    if (id == 1210) return 1217;
    return 0;
}

bool is_ore_mine(std::uint32_t id) {
    return mountain_resource(id) == MountainResource::Ore;
}

MountainResource mountain_resource(std::uint32_t id) {
    switch (id) {
    case 1201: case 1208: return MountainResource::Stone;
    case 1203: return MountainResource::Salt;
    case 1205: case 1210: case 1216: case 1217: return MountainResource::Ore;
    case 1206: case 1212: return MountainResource::Gold;
    case 1214: return MountainResource::Gems;
    case 1218: case 1220: return MountainResource::Marble;
    default: return MountainResource::None;
    }
}

const char* mountain_resource_name(MountainResource resource) {
    switch (resource) {
    case MountainResource::Stone: return "Stone";
    case MountainResource::Salt: return "Rock salt";
    case MountainResource::Ore: return "Iron ore";
    case MountainResource::Gold: return "Gold";
    case MountainResource::Gems: return "Gems";
    case MountainResource::Marble: return "Marble";
    case MountainResource::None: return "";
    }
    return "";
}

const char* mountain_resource_climates(MountainResource resource) {
    switch (resource) {
    case MountainResource::Salt: return "Tundra or Nord";
    case MountainResource::Gold: return "Dschungel or Steppe";
    case MountainResource::Gems: return "Steppe";
    case MountainResource::Marble: return "Nord";
    case MountainResource::Ore: return "non-polar climates";
    case MountainResource::Stone: return "all climates";
    case MountainResource::None: return "";
    }
    return "";
}

Refusal mountain_resource_refusal(const Island& island, MountainResource resource, const MiningSite& site) {
    const int climate = island.climate;
    // INFO uses Polar, Tundra, Nord, Prairie, Jungle, Steppe in this order.
    switch (resource) {
    case MountainResource::None: return Refusal::NotABuilding;
    case MountainResource::Stone: return Refusal::None;
    case MountainResource::Ore: return climate == 0 ? Refusal::MiningSite : Refusal::None;
    case MountainResource::Salt: if (climate != 1 && climate != 2) return Refusal::MineralClimate; break;
    case MountainResource::Gold: if (climate != 4 && climate != 5) return Refusal::MineralClimate; break;
    case MountainResource::Gems: if (climate != 5) return Refusal::MineralClimate; break;
    case MountainResource::Marble: if (climate != 2) return Refusal::MineralClimate; break;
    }
    if (island.ore_reserves) return ore_reserve_at(island, site.x, site.y) ? Refusal::None : Refusal::MineralDeposit;
    // Construction can be checked before the first simulation step or in a terrain preview.
    const auto matches = survey_deposits(island);
    const bool linked = std::ranges::any_of(matches, [&](const DepositSurvey& match) {
        if (match.match != DepositMatch::Linked) return false;
        const auto& candidate = island.mining_sites[*match.site];
        return candidate.x == site.x && candidate.y == site.y;
    });
    return linked ? Refusal::None : Refusal::MineralDeposit;
}

PlacementCheck check_mountain_resource_placement(const Island& island, const ObjectLookup& lookup,
                                                 const AnlageInfo& object, int x, int y, int rotation) {
    const MiningSite anchor{x, y, rotation & 3};
    const auto resource = mountain_resource(object.id);
    const bool known = resource != MountainResource::None && resource != MountainResource::Ore &&
        std::ranges::any_of(island.authored_mines, [&](const AuthoredMine& original) {
            return mountain_resource(original.id) == resource && original.site == anchor;
        });
    if (!known) {
        PlacementCheck check;
        check.refusal = std::ranges::find(island.mining_sites, anchor) != island.mining_sites.end() ?
                        mountain_resource_refusal(island, resource, anchor) : Refusal::MiningSite;
        if (!check.ok()) return check;
    }
    return check_terrain_placement(island, lookup, object, x, y, rotation, island.buildings.size(), true);
}

PlacementCheck check_ore_mine_placement(const Island& island, const ObjectLookup& lookup, const AnlageInfo& object,
                                       int x, int y, int rotation, std::optional<std::size_t> upgrade) {
    if (!upgrade && (island.climate == 0 || std::ranges::none_of(island.mining_sites, [&](const MiningSite& site) {
            return site.x == x && site.y == y && site.rotation == (rotation & 3);
        }))) {
        PlacementCheck check;
        check.refusal = Refusal::MiningSite;
        return check;
    }
    auto check = check_terrain_placement(island, lookup, object, x, y, rotation, upgrade.value_or(island.buildings.size()), true);
    if (check.ok()) check.replaced_building = upgrade;
    return check;
}

namespace {

void clear_plants(Island& island, const PlacementCheck& check) {
    // Remove the cleared plants, highest index first.
    auto cleared = check.cleared;
    std::sort(cleared.rbegin(), cleared.rend());
    cleared.erase(std::unique(cleared.begin(), cleared.end()), cleared.end());
    for (const auto i : cleared) {
        if (i < island.objects.size()) island.objects.erase(island.objects.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

}  // namespace

void place_building(Island& island, std::uint16_t id, int x, int y, int rotation, const PlacementCheck& check) {
    const bool pier = check.pier_rotation >= 0;
    if (check.replaced_building) {
        const auto old = island.buildings[*check.replaced_building];
        for (auto& building : island.buildings) {
            if (building.id != old.id || building.x != old.x || building.y != old.y || building.rotation != old.rotation) continue;
            building.id = id;
            building.production_progress = {};
            building.production_state = {};
        }
    } else {
        const int height = pier ? kLandHeight : check.mine_base_height >= 0 ? check.mine_base_height : island.height_at(x, y);
        island.buildings.push_back({id, pier ? check.pier_rotation : rotation & 3, 0, height, x, y});
    }
    clear_plants(island, check);
}

void place_bridge(Island& island, const std::vector<IslandObject>& segments, const PlacementCheck& check) {
    const auto& first = segments.front();
    island.built_bridges.reserve(island.built_bridges.size() + 1);
    island.buildings.insert(island.buildings.end(), segments.begin(), segments.end());
    island.built_bridges.push_back({first.x, first.y, first.rotation, static_cast<int>(segments.size())});
    clear_plants(island, check);
}

// ---------------------------------------------------------------- roads

bool is_road(const AnlageInfo& object) { return object.kind == "STRASSE"; }

int transport_directions(const AnlageInfo& object, int rotation) {
    if (is_road(object)) return 0b1111;
    if (object.kind == "BRUECKE") return rotation & 1 ? 0b1010 : 0b0101;
    return 0;
}

bool entrance_has_road(const Island& island, const ObjectLookup& lookup, int building_x, int building_y, BuildingExit exit) {
    const int x = building_x + exit.x + exit.dx, y = building_y + exit.y + exit.dy;
    const int toward_building = exit.inward_mask();
    return std::ranges::any_of(island.buildings, [&](const auto& b) {
        if (b.x != x || b.y != y) return false;
        const auto* info = lookup(b.id);
        return info && (transport_directions(*info, b.rotation) & toward_building);
    });
}

bool RoadKind::contains(std::uint16_t id) const {
    return id && (id == end || id == curve || id == tee || id == cross ||
                  std::find(straight.begin(), straight.end(), id) != straight.end());
}

RoadKind road_kind(std::uint16_t id, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids) {
    RoadKind kind;
    const AnlageInfo* object = lookup(id);
    if (!object || !is_road(*object)) return kind;
    std::string prefix;
    for (const char* p : {"Feldweg", "Pflasterstrasse"}) {
        if (object->title.starts_with(p)) prefix = p;
    }
    if (prefix.empty()) return kind;
    std::vector<std::uint16_t> ids = all_ids;
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    for (const auto i : ids) {
        const AnlageInfo* o = lookup(i);
        if (!o || !is_road(*o) || !o->title.starts_with(prefix)) continue;
        const std::string rest = o->title.substr(prefix.size());
        auto set_once = [&](std::uint16_t& slot) {
            if (!slot) slot = i;
        };
        if (rest.find("Endstueck") != std::string::npos) {
            set_once(kind.end);
        } else if (rest.starts_with("TKreuzung")) {
            set_once(kind.tee);
        } else if (rest.starts_with("Kreuzung")) {
            set_once(kind.cross);
        } else if (rest.starts_with("Kurve")) {
            set_once(kind.curve);
        } else if (rest.size() == 2 && std::isdigit(static_cast<unsigned char>(rest[0])) &&
                   std::isdigit(static_cast<unsigned char>(rest[1]))) {
            kind.straight.push_back(i);
        }
    }
    return kind;
}

RoadPiece road_piece(const RoadKind& kind, int neighbours, int x, int y) {
    const auto straight = [&](int rotation) {
        const std::size_t pick = static_cast<std::size_t>(x * 7 + y * 13) % std::max<std::size_t>(1, kind.straight.size());
        return RoadPiece{kind.straight.empty() ? std::uint16_t{0} : kind.straight[pick], rotation};
    };
    switch (neighbours & 15) {
    case 0b0101: return straight(0);       // +x -x
    case 0b1010: return straight(3);       // +y -y
    case 0b0001: return {kind.end, 0};     // +x
    case 0b0010: return {kind.end, 3};     // +y
    case 0b0100: return {kind.end, 2};     // -x
    case 0b1000: return {kind.end, 1};     // -y
    case 0b0011: return {kind.curve, 0};   // +x +y
    case 0b0110: return {kind.curve, 3};   // +y -x
    case 0b1100: return {kind.curve, 2};   // -x -y
    case 0b1001: return {kind.curve, 1};   // -y +x
    case 0b0111: return {kind.tee, 0};     // without -y
    case 0b1011: return {kind.tee, 1};     // without -x
    case 0b1101: return {kind.tee, 2};     // without +y
    case 0b1110: return {kind.tee, 3};     // without +x
    case 0b1111: return {kind.cross, 0};
    default: return straight(0);           // none
    }
}

namespace {

// The record of the road on field (x, y), or -1.
std::ptrdiff_t road_at(const Island& island, const ObjectLookup& lookup, int x, int y) {
    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
        const auto& b = island.buildings[i];
        if (b.x != x || b.y != y) continue;
        const AnlageInfo* o = lookup(b.id);
        if (o && is_road(*o)) return static_cast<std::ptrdiff_t>(i);
    }
    return -1;
}

}  // namespace

int road_neighbours(const Island& island, const ObjectLookup& lookup, int x, int y) {
    constexpr int kSteps[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    int mask = 0;
    for (int k = 0; k < 4; ++k) {
        if (road_at(island, lookup, x + kSteps[k][0], y + kSteps[k][1]) >= 0) mask |= 1 << k;
    }
    for (const auto& bridge : island.built_bridges) {
        const int dx = bridge.dx();
        const int dy = bridge.dy();
        if (x == bridge.x - dx && y == bridge.y - dy) {
            mask |= 1 << (dx == 1 ? 0 : dy == 1 ? 1 : dx == -1 ? 2 : 3);
        }
        if (x == bridge.x + dx * bridge.length && y == bridge.y + dy * bridge.length) {
            mask |= 1 << (dx == -1 ? 0 : dy == -1 ? 1 : dx == 1 ? 2 : 3);
        }
    }
    return mask;
}

void place_road(Island& island, const ObjectLookup& lookup, const RoadKind& kind, int x, int y, const PlacementCheck& check) {
    const RoadPiece first = road_piece(kind, road_neighbours(island, lookup, x, y), x, y);
    place_building(island, first.id, x, y, first.rotation, check);
    // The new field and its neighbours of this kind take the pieces their neighbourhoods ask for.
    constexpr int kFields[5][2] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    for (const auto& d : kFields) {
        const int fx = x + d[0];
        const int fy = y + d[1];
        const auto at = road_at(island, lookup, fx, fy);
        if (at < 0) continue;
        auto& record = island.buildings[static_cast<std::size_t>(at)];
        if (!kind.contains(record.id)) continue;
        const RoadPiece piece = road_piece(kind, road_neighbours(island, lookup, fx, fy), fx, fy);
        record.id = piece.id;
        record.rotation = piece.rotation;
    }
}

// ---------------------------------------------------------------- costs

Costs costs(const AnlageInfo& object) { return Costs{object.build_gold, object.build_materials}; }

std::array<int, 4> material_wares(const std::vector<std::string>& ware_types) {
    std::array<int, 4> ids{-1, -1, -1, -1};
    const char* names[4] = {"WERKZEUG", "HOLZ", "ZIEGEL", "MAMOR"};
    for (std::size_t w = 0; w < ware_types.size(); ++w) {
        for (std::size_t k = 0; k < 4; ++k) {
            if (ware_types[w] == names[k]) ids[k] = static_cast<int>(w);
        }
    }
    return ids;
}

std::string missing_for(const Costs& c, std::int64_t gold, const std::vector<int>& stock, const std::array<int, 4>& wares) {
    std::string out;
    const auto add = [&](std::int64_t n, const char* what) {
        if (n <= 0) return;
        if (!out.empty()) out += ", ";
        out += std::to_string(n) + " " + what;
    };
    add(c.gold - gold, "gold");
    const char* names[4] = {"tools", "wood", "bricks", "marble"};
    for (std::size_t k = 0; k < 4; ++k) {
        if (c.materials[k] <= 0) continue;
        const int have = wares[k] >= 0 && static_cast<std::size_t>(wares[k]) < stock.size() ? stock[static_cast<std::size_t>(wares[k])] : 0;
        add(c.materials[k] - have, names[k]);
    }
    return out;
}

}  // namespace a1503::assets
