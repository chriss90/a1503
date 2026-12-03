// SPDX-License-Identifier: GPL-3.0-or-later
// What the human player does in a scenario's world: building (with territory and costs), demolishing,
// and the log of these actions, which is a1503's savegame. No SDL.
//
// A savegame does not copy the world: it names the scenario and lists the player's actions in order.
// Loading opens the scenario afresh and does them again with the same rules, so gold, stock and road
// pieces come out as they were. Text, one action per line:
//   a1503-save 27         (older versions retain their previous economy)
//   scenario Languages/Eng/Scenes/0201SingleAddOn/single39.sze
//   build <island> <object id> <x> <y> <rotation>
//   found <island> <warehouse id> <x> <y> <rotation>
//   market <island> <market id> <x> <y> <rotation>
//   research_stone_bridge <city>
//   research_weaving_mill <city>
//   research_large_ore_mine <city>
//   research_well <city>
//   research_deep_well <city>
//   research_fire_brigade <city>
//   research_library <city>
//   upgrade_warehouse <island> <new warehouse id> <x> <y>
//   demolish <island> <x> <y>
//   ship_plan <ship> <stops> then per stop: <city> <goods> and per good: <action 0..3> <ware> <tons>
//   build_ship <island> <shipyard x> <shipyard y> <figure id>   (from version 27, like the next three)
//   cancel_ship <island> <shipyard x> <shipyard y>
//   jettison <ship>
//   rename_ship <ship> <name>   (the rest of the line, or up to '#')
//   research_medium_trader <city>, research_large_trader <city>   (from version 27)
//   wait <seconds>          (game time passing before the next action; see economy.hpp)
//   sell <city> <ware> <keep>  (sell what the city holds above <keep> tons of ware <ware> to the
//                           trader; -1: stop selling it. City: index in the scenario's cities)
//   buy <city> <ware> <up to>  (buy from the trader what the city lacks to <up to> tons; -1: stop)
// (fields on the island; islands in the order the scenario viewer makes them: the embedded ones,
// then those it picked for the random ones).
//
// Demolishing (our rules, the game's are not known): a building or road of a city of the human
// player goes, with all its records; nothing is paid back. Roads around it take new pieces.
// Warehouses stay (a city without one is not handled).
//
// Founding a city: a warehouse (KONTOR) on the shore of land that no city owns, on an island where
// the human player has no city yet, founds one. Its territory is every field of the island whose
// centre lies within 25 fields of the warehouse's centre, less the fields of other cities: so it is
// for each of the 36 of the scenarios' 43 cities that hold a warehouse and no market; the others
// own a few fields more. (Markets reach about as far, but cities with several of them do not come
// out exactly; not used yet.) The city is named after the first name of Texte.dat [STAEDTE] that no
// city bears, numbered after the player's other cities, and stands where the warehouse's first
// field is (as the scenarios' cities do). Gold comes from the player. A nearby ship pays for the
// materials and unloads the rest of its cargo into the new warehouse. Old saves can found a city
// with a build action, which first tries to pay from an existing city.
#pragma once

#include "a1503/assets/construction.hpp"
#include "a1503/assets/scenario_file.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace a1503::assets {

struct BGruppen;
struct Economy;
struct StepReport;
struct ShipType;

// References to the parts of a scenario the player changes (also through a const World).
struct World {
    std::vector<Island>& islands;
    std::vector<City>& cities;
    std::vector<Player>& players;
    const std::vector<std::string>& ware_types;
    const std::vector<std::string>* city_names = nullptr;  // Texte.dat [STAEDTE], for founded cities
    std::vector<Unit>* units = nullptr;                     // ships, whose cargo may found a city
    const BGruppen* classes = nullptr;                      // Data/BGruppen.dat: inhabitants and their needs
    const std::vector<std::uint16_t>* object_ids = nullptr; // all objects: the houses a house may rise to
    const Economy* economy = nullptr;                       // the inhabitants, for the levels buildings need
    int width = 0;                                          // the world in fields (0: not known)
    int height = 0;
    const std::vector<ShipType>* ship_types = nullptr;      // Figuren.dat (shipyards.hpp)
    const std::vector<std::string>* ship_names = nullptr;   // Texte.dat [SHIPS], for new ships
};

constexpr int kWarehouseRadius = 25;

// A founded city's territory around a warehouse standing on `f` of island `island`.
std::vector<TerritoryBlock> warehouse_territory(const World& world, int island, const Footprint& f);

// The human player (HEAD kind 8), as an index into `players`; -1 if none.
int human_player(const std::vector<Player>& players);
// Human-owned city covering the entire footprint, or -1.
int owning_city(const World& world, int island, const Footprint& area);

// A building requiring a [BAUSTUFEN] level unlocks across the player's territory once any of their
// cities has enough inhabitants of that class or higher. The city where it is built pays materials.
struct BuildCheck {
    PlacementCheck placement;
    std::uint16_t id = 0;  // actual building, including a pier selected by the road tool
    int city = -1;         // the human player's city that owns the ground and pays for ordinary construction
    bool founds = false;   // a warehouse that founds a city
    int ship = -1;         // founding: the ship (index into World::units) that pays the materials
    int nearby_ship = -1;  // first candidate in reach, for the shortfall preview
    std::string missing;   // missing materials, gold or inhabitants
    std::vector<TerritoryBlock> market_territory;  // area the new main market will support
    std::vector<IslandObject> bridge;  // all pieces of a bridge, in order from the selected bank
    Costs bridge_cost{};
    bool ok() const { return placement.ok(); }
};

// Whether city `city` (index into World::cities) has the inhabitants `object` needs (its INFRAMIN
// level in [BAUSTUFEN]); true without classes or economy. `missing`: e.g. "25 SIEDLER (12 now)".
bool has_level(const World& world, const ObjectLookup& lookup, const AnlageInfo& object, int city, std::string* missing = nullptr);
// Whether any city of the human player has them. If locked, `missing` describes the first city's shortfall.
bool has_level_anywhere(const World& world, const ObjectLookup& lookup, const AnlageInfo& object, std::string* missing = nullptr);

// Whether the human player may build `object` at field (x, y) of island `island`.
BuildCheck check_build(const World& world, const ObjectLookup& lookup, const AnlageInfo& object, int island, int x, int y,
                       int rotation);

// Builds it if check_build allows: places it (roads with their pieces) and pays. `all_ids`: all
// objects (to find a road's pieces). Returns the check.
BuildCheck build(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids, std::uint16_t id,
                 int island, int x, int y, int rotation);

// The building (index into island.buildings) whose fields hold field (fx, fy), if any.
std::optional<std::size_t> building_covering(const Island& island, const ObjectLookup& lookup, int fx, int fy);

struct WarehouseUpgrade {
    std::uint16_t id = 0;  // the next level, if this is one of the player's upgradeable warehouses
    Costs price{};
    Refusal refusal = Refusal::NotABuilding;
    std::string missing;
    int city = -1;
    bool ok() const { return refusal == Refusal::None; }
};

WarehouseUpgrade check_warehouse_upgrade(const World& world, const ObjectLookup& lookup, int island, int x, int y);
WarehouseUpgrade upgrade_warehouse(const World& world, const ObjectLookup& lookup, int island, int x, int y,
                                    std::uint16_t expected_id = 0);

struct DemolishResult {
    bool ok = false;
    std::uint16_t id = 0;  // what went (or what is there)
    std::string reason;    // why not
    int market_city = -1;  // city whose market claim is removed
    std::optional<BridgeSpan> bridge;
    std::optional<Footprint> plant;  // a removable GELAENDE object
};
DemolishResult check_demolish(const World& world, const ObjectLookup& lookup, int island, int fx, int fy);
// Sets what city `city` (of the human player) sells; false if it is no city of the human player.
// A ware is either sold or bought: setting one stops the other.
bool set_selling(const World& world, int city, int ware, int keep);
bool set_buying(const World& world, int city, int ware, int up_to);

DemolishResult demolish(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids, int island,
                        int fx, int fy);

struct ClearTarget {
    Footprint area;
    std::uint16_t id;
    int rotation;
    bool nature;
    bool road;
};
std::vector<ClearTarget> preview_clear_area(const World& world, const ObjectLookup& lookup, int island, const Footprint& selection);
std::vector<ClearTarget> clear_area(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                                    int island, const Footprint& selection);

const IslandObject* production_site(const World& world, const ObjectLookup& lookup, int island, int x, int y,
                                    std::uint16_t id);
bool set_production(const World& world, const ObjectLookup& lookup, int island, int x, int y, std::uint16_t id,
                    ProductionPolicy policy);

struct Economy;

struct Action {
    enum class Kind { Build, Demolish, Wait, Sell, Buy, Sail, Load, Unload, Found, Market, ResearchStoneBridge, UpgradeWarehouse,
                      ClearArea, SetProduction, StartTradeRoute, StopTradeRoute, ResearchWeavingMill, ResearchLargeOreMine,
                      ResearchWell, ResearchDeepWell, ResearchFireBrigade, ResearchLibrary, ResearchDoctor, ResearchFasterHealing, PauseTradeRoute, ResumeTradeRoute, StartTradePlan,
                      ResearchMediumTrader, ResearchLargeTrader, BuildShip, CancelShip, Jettison, RenameShip };
    Kind kind = Kind::Build;
    std::uint16_t id = 0;  // Build, Found, Market, UpgradeWarehouse
    int island = 0;
    int x = 0;
    int y = 0;
    int rotation = 0;      // Build, Found, Market
    int seconds = 0;       // Wait
    int city = 0;          // Sell, Buy, ResearchStoneBridge
    int ware = 0;          // Sell
    int keep = -1;         // Sell: tons to keep; Buy: tons to fill up to; -1 not trading it
    int unit = 0;          // Sail: the ship (index into World::units), to world field (x, y);
                           // Load, Unload: the ship, `ware`, `keep` tons
    int end_x = 0, end_y = 0;  // ClearArea: the other corner, inclusive
    ProductionPolicy production{};  // SetProduction
    ShipTradeOrder trade{};         // StartTradeRoute
    TradePlan plan{};               // StartTradePlan
    std::uint32_t figure = 0;       // BuildShip, at the shipyard (island, x, y)
    std::string name{};             // RenameShip, as clean_ship_name leaves it
    friend bool operator==(const Action&, const Action&) = default;
};

// Sends ship `unit` (index into World::units) to world point (x, y) along find_route (ships.hpp);
// false if it is no ship or no way leads there.
bool order_sail(const World& world, int unit, float x, float y);

enum class RoadLineState { New, Existing, Blocked };

struct RoadLineField {
    int x, y;
    int deck = -1;  // terrain height, unless a pier or bridge raises the field
    RoadLineState state = RoadLineState::New;
};

struct RoadLine {
    std::vector<RoadLineField> fields;
    std::vector<Action> actions;  // one ordinary build action per construction
    Costs cost;
    Refusal refusal = Refusal::None;
    std::string missing;
};

bool is_planting_tool(const AnlageInfo& object);
struct PlantArea {
    std::vector<Action> actions;
    Costs cost;
    int skipped = 0;
    Refusal refusal = Refusal::None;
};
PlantArea preview_plant_area(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                             std::uint16_t id, int island, const Footprint& area);
PlantArea plant_area(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                     std::uint16_t id, int island, const Footprint& area);

// Plan or lay an orthogonal stroke. Existing roads are reused; a refusal stops the new work.
RoadLine preview_road_line(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                           std::uint16_t id, int island, int x0, int y0, int x1, int y1,
                           bool alternate_turn = false, int single_rotation = 0);
RoadLine build_road_line(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                         std::uint16_t id, int island, int x0, int y0, int x1, int y1,
                         bool alternate_turn = false, int single_rotation = 0);

enum class EconomyRules {
    SharedStock = 1, MarketRange = 2, ResidentSales = 3, NaturalResources = 4, RoadCollection = 5, TimedCollection = 6,
    CropGrowthAndTaverns = 7, TavernDeliveries = 8, HarvestCycles = 9, Pastures = 10, ProductionControls = 11, ResearchUnlocks = 12,
    MiningResearch = 13, MountainMines = 14, CivicResearch = 15, CityFires = 16, BuildingEntrances = 17, ResidentServices = 18, CityHealth = 19, OreReserves = 20, MountainResources = 21, ShipCapacity = 22, CropSuitability = 23, TradeContinuity = 24, TradePlans = 25, ShipSpeeds = 26, Shipyards = 27
};

std::string format_savegame(const std::string& scenario, const std::vector<Action>& actions,
                            EconomyRules economy_rules = EconomyRules::SharedStock);
// The actions; `scenario` gets the scenario's path. Throws FormatError for a file that is no savegame.
std::vector<Action> parse_savegame(std::string_view text, std::string& scenario, EconomyRules* economy_rules = nullptr);

// Total simulation time in an action journal.
std::int64_t savegame_seconds(const std::vector<Action>& actions);
// Merge neighbouring waits and discard zero waits, leaving every other action in order.
std::vector<Action> compact_savegame(const std::vector<Action>& actions);

// Does the actions again; returns how many could be done (the others are skipped). Waits run
// `economy` (without one they are skipped). Throws FormatError, before doing anything, if the actions
// build a ship type the world does not know: later actions name ships by their place in World::units.
std::size_t replay(const World& world, const ObjectLookup& lookup, const std::vector<std::uint16_t>& all_ids,
                   const std::vector<Action>& actions, Economy* economy = nullptr, StepReport* last_step = nullptr);

}  // namespace a1503::assets
