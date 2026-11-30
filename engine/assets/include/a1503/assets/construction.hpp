// SPDX-License-Identifier: GPL-3.0-or-later
// Building: the game's build menu and the rules for placing a building on an island. No SDL.
//
// The build menu (Texte.dat, installation language):
//   [TOOLTIP:BAUMENU_EX]   the tabs' names, in this order: public buildings (DIVERSES), squares and
//                          streets (WEG), farms (LANDWIRTSCHAFT), workshops (HANDWERK), coastal
//                          buildings (SCHIFF), pits and mines (BERGBAU), military (MILITAR),
//                          ornamentals (no list of its own)
//   [TOOLTIP:BAUMENU_<tab>]  the buttons' names in the menu's order, each line twice; a line may end
//                          in "\n%d0 Settlers" (the class needed). The names are matched to objects
//                          by [ANLAGEN] (id:name); objects without INFRAMIN or graphics are not built.
//                          "<name> II" and "<name> III" are the 2nd and 3rd object called <name> (the
//                          warehouse's and the main market's levels); a name not found takes the one
//                          [ANLAGEN] name with its last word whose first word starts alike ("Fishing
//                          hut": "Fisherman's hut", "Sugarcane plantation": "Sugar plantation").
// The icons are ToolGfx/fenster.tex THUMBNAIL<tab>: 3 per row (normal, highlighted, grey), some
// rows blank; the others are the tab's buttons in order (app/src/hud.cpp lists the blank rows).
//
// Placement (from the 8615 buildings larger than one field in the game's 55 scenarios):
//   - A building's position is its first field; it covers size_x x size_y fields, size_y x size_x
//     after an odd rotation (48 overlapping fields across all scenarios with this rule, 308 to 957
//     with the others).
//   - Land buildings stand on land (HEIGHT 48 and more) and on level ground: all their fields at
//     one HEIGHT (95 % of them; the rest stand on the edges of plateaus, not allowed here).
//   - No plants (trees, grass) lie under any of them: the game clears plants. Rocks (STEIN, FELSEN,
//     KLIPPE) lie under 92 of 8615: they block here.
//   - Buildings and roads (PROD2) do not overlap.
//
// Shore buildings (warehouses KONTOR, fishing huts FISCHER, shipyards WERFT, whalers WALFAENGER;
// from the 286 of them in the scenarios) stand partly on the beach, partly in the sea. Their sea
// side follows the rotation: +y for 0, +x for 1, -y for 2, -x for 3. Going from the back towards
// the sea, each line of fields is land, then water, never land again (all but one of them); their
// land is the beach, HEIGHT 48 exactly (all of them); the front row is all water (92 %); the row
// just behind the building holds land (all but one: some stand wholly in the shallows, backed onto
// the beach). Piers extend roads and piers at sea level.
//
// Roads (PRODTYPE STRASSE; from the 33 000 road fields of the scenarios): a road field's piece and
// rotation follow from which of its four neighbours (+x, +y, -x, -y) are roads, the same for dirt
// roads (Feldweg...) and cobblestone streets (Pflasterstrasse...):
//   +x and -x: straight, rotation 0 (several straight pieces, alike); +y and -y: straight, 3
//   one neighbour: end piece (Endstueck), rotation 0 for +x, 3 for +y, 2 for -x, 1 for -y
//   two at a corner: curve (Kurve), 0 for +x+y, 3 for +y-x, 2 for -x-y, 1 for -y+x
//   three: T crossing (TKreuzung), 0 without -y, 1 without -x, 2 without +y, 3 without +x
//   four: crossing (Kreuzung), 0;  none: straight, 0
// Each holds for 90 % or more of the game's road fields with that neighbourhood.
//
// Costs (HEAD): gold from the human player, tools, wood, bricks and marble from the city whose
// territory the building stands in; it must stand wholly in a city of the human player.
#pragma once

#include "a1503/assets/anlagen_file.hpp"
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/text_file.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace a1503::assets {

struct BuildButton {
    std::string name;                // in the installation's language
    std::vector<std::uint16_t> ids;  // objects of this name that can be built, lowest first
    std::string needs;               // e.g. "20 Settlers" (from "\n%d0 Settlers"; the number is not known yet)
};

struct BuildTab {
    std::string key;        // DIVERSES, WEG, ...
    std::string name;       // from BAUMENU_EX
    std::string thumbnail;  // fenster.inc name of its icons
    std::vector<BuildButton> buttons;
};

using ObjectLookup = std::function<const AnlageInfo*(std::uint16_t)>;

// The build menu. `all_ids`: the objects that exist (Anlagen.dat and Anlagen.addon).
std::vector<BuildTab> load_build_menu(const TextFile& texts, const ObjectLookup& lookup,
                                      const std::vector<std::uint16_t>& all_ids);

struct Footprint {
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    bool contains(int fx, int fy) const { return fx >= x && fy >= y && fx < x + width && fy < y + height; }
};

Footprint footprint(const AnlageInfo& object, int x, int y, int rotation);

// Whether field (x, y) lies in the service area `reach` around `from`: nearer than `reach` fields
// (straight line) to its nearest field. And whether any field of `to` does.
bool in_reach(const Footprint& from, int reach, int x, int y);
bool in_reach(const Footprint& from, int reach, const Footprint& to);

enum class Refusal { None, OutsideIsland, Water, NotLevel, Occupied, Rocks, Shore, NotYet, NotABuilding, NotYourLand, TooExpensive,
                     SecondCity, OthersLand, Locked, NoShip, Pier, Bridge, WeavingResearch, MiningResearch, MiningSite, CivicResearch, MineralClimate, MineralDeposit };
const char* refusal_text(Refusal refusal);

struct PlacementCheck {
    Refusal refusal = Refusal::None;
    std::vector<std::size_t> cleared;  // indices into island.objects: the plants the building replaces
    std::uint16_t blocker = 0;         // the object in the way (Occupied, Rocks), else 0
    int pier_rotation = -1;            // piers turn towards the connecting road or pier
    int mine_base_height = -1;        // lowest field under a new mine
    std::optional<std::size_t> replaced_building;
    bool ok() const { return refusal == Refusal::None; }
};

// Coastal buildings stand partly in water (PIER, KONTOR, WERFT, ...).
bool is_coastal(const AnlageInfo& object);
// The coastal buildings placed on the shore (all but piers and bridges).
bool is_shore_building(const AnlageInfo& object);
// A road's matching pier, or 0 for other objects.
std::uint16_t road_pier(const AnlageInfo& object);

// Whether `object` can stand at field (x, y) of `island` turned `rotation` quarters. `ignore`:
// a building of island.buildings to leave out (for checking where it stands itself).
PlacementCheck check_placement(const Island& island, const ObjectLookup& lookup, const AnlageInfo& object, int x,
                               int y, int rotation, std::size_t ignore = static_cast<std::size_t>(-1));

enum class DepositMatch { NoSite, TooFar, Tie, SharedSite, Unmodelled, Linked };
struct DepositSurvey {
    DepositMatch match = DepositMatch::NoSite;
    std::optional<std::size_t> site;
    double distance = 0;
};
std::vector<DepositSurvey> survey_deposits(const Island& island);
void prepare_ore_reserves(Island& island);
const OreReserve* ore_reserve_at(const Island& island, int x, int y);
enum class MountainResource { None, Ore, Stone, Salt, Gold, Gems, Marble };
inline constexpr std::array kMountainResources{MountainResource::Ore, MountainResource::Stone, MountainResource::Salt,
                                                MountainResource::Gold, MountainResource::Gems, MountainResource::Marble};
MountainResource mountain_resource(std::uint32_t id);
const char* mountain_resource_name(MountainResource resource);
const char* mountain_resource_climates(MountainResource resource);
// Model rules for the chosen resource at a recorded mountain site.
Refusal mountain_resource_refusal(const Island& island, MountainResource resource, const MiningSite& site);
PlacementCheck check_mountain_resource_placement(const Island& island, const ObjectLookup& lookup,
                                                 const AnlageInfo& object, int x, int y, int rotation);
bool is_ore_mine(std::uint32_t id);
std::uint16_t ore_mine_upgrade(std::uint32_t id); // zero unless this is a small ore mine

// Checks the mountain terrain and any small mine a large one can replace.
PlacementCheck check_ore_mine_placement(const Island& island, const ObjectLookup& lookup, const AnlageInfo& object,
                                       int x, int y, int rotation, std::optional<std::size_t> upgrade = std::nullopt);

// Puts the building on the island (one record, at ground height or the pier's deck height)
// and removes the plants `check` found under it. `check` must be ok.
void place_building(Island& island, std::uint16_t id, int x, int y, int rotation, const PlacementCheck& check);
void place_bridge(Island& island, const std::vector<IslandObject>& segments, const PlacementCheck& check);

// ---- roads

bool is_road(const AnlageInfo& object);
// Connection bits in order +x, +y, -x, -y, including the axis of each bridge piece.
int transport_directions(const AnlageInfo& object, int rotation);
bool entrance_has_road(const Island& island, const ObjectLookup& lookup, int building_x, int building_y, BuildingExit exit);
bool is_clearable_plant(const AnlageInfo& object);

// The pieces of one kind of road, found by their titles.
struct RoadKind {
    std::vector<std::uint16_t> straight;  // alike; one is picked by the field
    std::uint16_t end = 0;
    std::uint16_t curve = 0;
    std::uint16_t tee = 0;
    std::uint16_t cross = 0;
    bool complete() const { return !straight.empty() && end && curve && tee && cross; }
    bool contains(std::uint16_t id) const;
};

// The kind of road the object `id` belongs to ("Feldweg..." or "Pflasterstrasse..."), from all
// objects; incomplete if `id` is no road piece.
RoadKind road_kind(std::uint16_t id, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids);

// Neighbours: bit 0 +x, bit 1 +y, bit 2 -x, bit 3 -y.
struct RoadPiece {
    std::uint16_t id = 0;
    int rotation = 0;
};
RoadPiece road_piece(const RoadKind& kind, int neighbours, int x, int y);

// Which neighbours of field (x, y) hold a road (any kind).
int road_neighbours(const Island& island, const ObjectLookup& lookup, int x, int y);

// Puts a road of `kind` on field (x, y) (`check` from check_placement with one of its pieces) and
// turns it and its neighbours of the same kind into the pieces their neighbourhoods ask for.
void place_road(Island& island, const ObjectLookup& lookup, const RoadKind& kind, int x, int y, const PlacementCheck& check);

// ---- costs

struct Costs {
    int gold = 0;
    std::array<int, 4> materials{};  // tools, wood, bricks, marble
};
Costs costs(const AnlageInfo& object);
// The ware ids of tools, wood, bricks and marble in a scenario's WARETYPE names (-1 if missing).
std::array<int, 4> material_wares(const std::vector<std::string>& ware_types);
// What is missing to pay `costs` from `gold` and `stock` (tons per ware id), as text ("40 gold,
// 2 tools"); empty if nothing.
std::string missing_for(const Costs& costs, std::int64_t gold, const std::vector<int>& stock,
                        const std::array<int, 4>& wares);

}  // namespace a1503::assets
