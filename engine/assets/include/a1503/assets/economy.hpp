// SPDX-License-Identifier: GPL-3.0-or-later
// Time passing in a scenario's world: production and upkeep of the human player's cities. No SDL.
//
// The numbers come from Anlagen.dat (PROD3, ROHSTOFF, WARE; see anlagen_file.hpp), checked against
// the game's published building data: a fisherman's hut works 15 seconds per ton of food and costs
// 20 gold when working, 12 when idle; a grain farm 7 seconds per ton of grain, 10 and 5 gold.
//
// Our rules for now (the game's are richer):
//   - Time goes in steps of one second of game time at normal speed.
//   - A building produces its ware (WARE, first) if the ware is one of the scenario's (WARETYPE) and
//     it is no market stall (its WARE is what it sells) and no house:
//     one ton every `production_seconds`. With MarketRange, it keeps the result locally until a
//     market or warehouse in the same city can collect it. The latest ton is available for local
//     pickup before collection on the next step.
//   - A building that uses a ware takes a ton from a producer in its range or from city stock
//     through a market or warehouse in its range. With SharedStock (older saves), industry uses
//     city stock directly.
//   - NaturalResources: crop producers require a matching field in their city's territory and
//     woodcutters require a tree. Both sources must be in the workplace's reach.
//   - RoadCollection: the market or warehouse also needs a continuous road to the producer.
//     Road access is measured from the edges of the two footprints. Direct input pickup still
//     uses the workplace's service area.
//   - TimedCollection: one cart per market or warehouse. A trip takes the round-trip time on
//     the road network and delivers at most four tons. Workplaces keep the goods until delivery.
//   - CropGrowthAndTaverns: crops grow before they supply a farm. More mature fields raise the
//     farm's output up to its usual rate. A tavern can also sell alcohol from nearby producers.
//   - TavernDeliveries: a carrier walks to a source of alcohol and brings a load to the tavern.
//     Residents buy from the tavern's own stock.
//   - HarvestCycles: fields and trees are used up by production and then grow back.
//   - Pastures: grazing uses open grassland. Small farms also produce food there and keep their
//     food and alcohol in separate stocks.
//   - ProductionControls: the player can pause production or turn off one product of a small
//     farm. A pause retains local stocks and progress and uses the idle upkeep rate.
//   - Every building with upkeep costs it (working or idle), presumed per minute: 1/60 of it per
//     second, paid in whole gold coins from the player's money as it adds up.
//   - Inhabitants (with World::classes, Data/BGruppen.dat): a house of a class (its PRODTYPE:
//     PIONIER, ...) holds up to Wohnmax. Houses of the scenario start full, houses built later with
//     one inhabitant. Every second the city's inhabitants eat Menge tons per 100 per minute of every
//     ware their class needs (from the city's stock, whole tons as they add up). Per need, the share
//     of the last minute it was there (a ware: the stock could pay; a building: the share of the
//     city's houses needing it that have one of its kind in their service area (AnlageInfo::reach;
//     houses without one: anywhere in the city): WIRTSHAUS a WIRT, THEATER a BADEHAUS - the theatre's kind -, PARK a
//     PAVILLION or ZIERDE, others their own kind) picks a mood from the class's tables, in 21 steps of
//     5 %: NahrungTab for food, BedarfTab for the other wares (their mean), InfraTab for the buildings
//     (the share there); only needs with Force TRUE count. The house's mood is the worst of the three,
//     and VermehrTab[mood + 2] inhabitants move in (or out) per minute. (How the game combines the
//     tables is not known: these are our rules.)
//   - Rising (our rules; the costs are the game's published ones): a full house rises to the next
//     class (pioneers -> settlers -> citizens -> merchants; merchants have NoUpgrade, aristocrats
//     are built) when its class is at least happy and every need of the class, also those only for
//     rising (Force FALSE), was met at least half of the last minute, and the city's stock holds the
//     materials: 1 tool and 4 wood to settlers, 2 tools, 2 wood and 4 bricks to citizens, 5 tools,
//     5 wood and 4 bricks to merchants. It becomes a house of the next class (all houses are 4x4;
//     which of the class's houses by its place), keeps its inhabitants and may then grow to the new
//     Wohnmax. At most one house a city rises per second.
//   - Falling (our rule): while a class is furious (mood -2) its houses lose inhabitants; a house
//     whose inhabitants then fit the class below (at most its Wohnmax) falls back to a house of that
//     class (merchants -> citizens -> settlers -> pioneers; pioneers have NoDowngrade). Nothing is
//     given back. At most one house a city falls per second.
//   - ResidentSales: each household buys its goods at stalls in reach and alcohol from a
//     tavern supplied by a market or warehouse. Sales credit the player for each ton sold.
//   - Taxes in versions 1 and 2: every inhabitant pays per minute 0.4
//     gold (pioneers), 0.7 (settlers), 1.1 (citizens), 2.0 (merchants), 2.5 (aristocrats). The
//     merchants' rate is set so that the city campaign 7 starts with (Hypatia: 2268 merchants, 221
//     buildings costing about 4360 gold a minute) about pays its way; the others are our guess.
//   - Sales (our rule): every 5 minutes of game time a free trader calls at every city of the human
//     player that has a warehouse (KONTOR) and buys of every ware the city sells (City::selling) what
//     it holds above the tons to keep, at most 30 tons a ware, at its price in Data/BGruppen.dat;
//     and of every ware it buys (City::buying) what it lacks to the tons to fill up to, at most 30
//     tons a ware, for 5/4 of that price (so buying and selling the same ware gains nothing), as
//     much as the player's gold pays for.
//   - Only the human player's cities live; the computer players' stand still.
#pragma once

#include "a1503/assets/game.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <tuple>

namespace a1503::assets {

constexpr int kKnowledgeSecondsPerPoint = 30;
constexpr int kStoneBridgeKnowledge = 30;
constexpr int kStoneBridgeResearchGold = 200;
constexpr int kStoneBridgeResearchSeconds = 60;

struct ResidentSales {
    std::array<std::int64_t, 60> gold_by_second{};
    std::int64_t last_minute = 0;
};

struct CartStop {
    int x, y, height;  // island fields and HEIGHT units
    friend bool operator==(const CartStop&, const CartStop&) = default;
};

struct CollectionCart {
    std::tuple<int, int, int, bool> producer;  // x, y, object id, secondary product
    std::int64_t delivery_second = 0;   // zero when the cart is free
    std::int64_t departure_second = 0;
    std::vector<CartStop> route;  // one way, market doorstep through roads to producer doorstep
};

struct TavernDelivery {
    std::tuple<int, int, int> source;  // x, y, object id
    std::vector<std::pair<int, int>> route;  // tavern to source, in island fields
    std::size_t position = 0;
    int cargo = 0;
    bool returning = false;
    bool waiting = false;
};

struct CashFlow {
    std::int64_t resident_sales = 0;
    std::int64_t taxes = 0;
    std::int64_t upkeep = 0;
    std::int64_t trader_sales = 0;
    std::int64_t trader_purchases = 0;
    std::int64_t operating() const { return resident_sales + taxes - upkeep; }
    std::int64_t net() const { return operating() + trader_sales - trader_purchases; }
};

enum class ResearchTopic { StoneBridge, WeavingMill, LargeOreMine, Well, DeepWell, FireBrigade, Library, Doctor, FasterHealing, MediumTrader, LargeTrader };
inline constexpr std::array kResearchTopics{ResearchTopic::StoneBridge, ResearchTopic::WeavingMill, ResearchTopic::LargeOreMine,
                                             ResearchTopic::Well, ResearchTopic::DeepWell, ResearchTopic::FireBrigade, ResearchTopic::Library,
                                             ResearchTopic::Doctor, ResearchTopic::FasterHealing,
                                             ResearchTopic::MediumTrader, ResearchTopic::LargeTrader};

struct ResearchProject {
    int city = -1;
    int seconds_left = 0;
    bool complete = false;
};

struct ShipOrder {
    std::uint32_t figure = 0;
    int seconds = 0;       // in all
    int seconds_left = 0;  // 0: finished, waiting for water
};

struct ResearchCost {
    int knowledge;
    int gold;
    int seconds;
};

namespace detail {

// Derived from island terrain and buildings. Never written to a save.
struct ResidentAccess {
    using BuildingKey = std::tuple<int, int, std::uint16_t, int>;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> terrain;
    std::vector<BuildingKey> buildings;
    std::map<BuildingKey, std::vector<int>> door_components;
};

}  // namespace detail

struct Economy {
    std::int64_t seconds = 0;  // game time
    EconomyRules economy_rules = EconomyRules::SharedStock;
    // Seconds worked towards the next ton, by (island, x, y, object id) and product.
    std::map<std::tuple<int, int, int, int>, std::array<double, 2>> progress;
    double owed = 0;  // upkeep not yet paid (less than one gold coin)
    // Inhabitants of each house, by (island, x, y, object id).
    std::map<std::tuple<int, int, int, int>, double> inhabitants;
    bool settled = false;  // the scenario's houses have been filled (settle)
    // Per (city, ware id): tons eaten but not yet taken from the stock (less than one).
    std::map<std::pair<int, int>, double> eaten;
    // Per (city, need): the share (0..1) of the last minute the need was met.
    std::map<std::pair<int, std::string>, double> supply;
    // Per (city, class): its mood (-2..2) in the last second.
    std::map<std::pair<int, std::string>, int> moods;
    double income = 0;  // taxes not yet paid (less than one gold coin)
    std::map<int, ResidentSales> resident_sales;
    std::map<std::tuple<int, int, int>, CollectionCart> collection_carts;  // island, market x, market y
    std::map<std::tuple<int, int, int, int>, TavernDelivery> tavern_deliveries;  // island, x, y, tavern id
    // Per city: tons and gold of the trader's last visit, sold and bought.
    std::map<int, std::pair<int, std::int64_t>> last_sale;
    std::map<int, std::pair<int, std::int64_t>> last_purchase;
    std::map<int, std::int64_t> study_seconds;  // accumulated knowledge, measured in seconds, by city
    std::array<ResearchProject, kResearchTopics.size()> projects{};
    const ResearchProject& research(ResearchTopic topic) const { return projects[static_cast<std::size_t>(topic)]; }
    ResearchProject& research(ResearchTopic topic) { return projects[static_cast<std::size_t>(topic)]; }
    std::map<std::tuple<int, int, int>, ShipOrder> ship_orders;  // island, shipyard x, y (shipyards.hpp)
    std::array<CashFlow, 60> cash_by_second{};
    mutable std::map<int, detail::ResidentAccess> resident_access;  // by island, also read while paused
};

bool is_research_building(const AnlageInfo& object);
struct ResearchStatus {
    int knowledge = 0;
    int capacity = 0;
    bool can_start = false;
    bool library_bonus = false;
    bool needs_university = false;
    bool busy = false;
    int missing_knowledge = 0;
    std::int64_t missing_gold = 0;
    std::optional<ResearchTopic> missing_prerequisite;
};
const char* research_name(ResearchTopic topic);
bool research_available(EconomyRules rules, ResearchTopic topic);
Action::Kind research_action(ResearchTopic topic);
std::string_view research_command(ResearchTopic topic);
std::optional<ResearchTopic> research_topic(Action::Kind action);
std::optional<ResearchTopic> research_topic(std::string_view command);
ResearchCost research_cost(ResearchTopic topic);
ResearchStatus research_status(const Economy& economy, const World& world, const ObjectLookup& lookup, int city, ResearchTopic topic);
bool start_research(Economy& economy, const World& world, const ObjectLookup& lookup, int city, ResearchTopic topic);
struct ResearchSite {
    int city = -1;
    bool is_university = false;
    bool university_access = false;
    std::optional<std::tuple<int, int, std::uint16_t>> linked_university;
};
// Start access belongs to the selected institution; ongoing projects use the city's existing rules.
std::optional<ResearchSite> research_site(const World& world, const ObjectLookup& lookup,
    int island, int x, int y, std::uint16_t id);
ResearchStatus research_status_at(const Economy& economy, const World& world, const ObjectLookup& lookup,
    int island, int x, int y, std::uint16_t id, ResearchTopic topic);
bool start_research_at(Economy& economy, const World& world, const ObjectLookup& lookup,
    int island, int x, int y, std::uint16_t id, ResearchTopic topic);
enum class ResearchPhase { NotStarted, Active, Complete, NoSchool, NoUniversity, NoHousing, NoCity, NoData };
struct ResearchProgress {
    ResearchPhase phase = ResearchPhase::NotStarted;
    int city = -1;
    int seconds_left = 0;
    int percent = 0;
};
ResearchProgress research_progress(const Economy& economy, const World& world, const ObjectLookup& lookup, ResearchTopic topic);
const char* research_pause_reason(ResearchPhase phase);
std::optional<ResearchTopic> missing_research(const World& world, std::uint32_t id);
int irrigation_bonus(std::uint32_t id);

constexpr int kFireInterval = 600; // game seconds between checks for a new fire
constexpr int kFireSpreadAge = 20;
constexpr int kFireBurnAge = 65;
constexpr int kFireCrewEffort = 6;

constexpr int kTraderEvery = 300;   // seconds of game time
constexpr int kTraderBuysAtMost = 30;  // tons of a ware per visit

struct StepReport {
    int produced = 0;  // tons
    int working = 0;   // buildings
    int idle = 0;
    int paid = 0;      // gold (upkeep)
    int taxes = 0;     // gold
    std::int64_t resident_gold = 0;  // sales to residents during this second
    int sold = 0;      // tons sold to the trader
    std::int64_t sales = 0;  // gold from the trader
    int bought = 0;    // tons bought from the trader
    std::int64_t purchases = 0;  // gold to the trader
    double inhabitants = 0;
    int risen = 0;     // houses that rose to the next class (the map needs drawing again)
    int fallen = 0;    // houses that fell back to the class below (the same)
    int arrived = 0;   // ships that reached the end of their route
    int launched = 0;  // new ships, appended to World::units
    bool trade_departed = false;
    int trade_route_warnings = 0; // route actions skipped for the third time running
    bool research_finished = false;
    int fires_started = 0;
    int fires_extinguished = 0;
    int houses_burned = 0;
    int sick_houses = 0;
    int shallow_ore_depleted = 0;
    int small_mines_depleted = 0;
    std::vector<int> plant_islands_changed;  // islands with a harvest or a different growth stage
    double taxes_per_minute = 0;   // at this second's rate (gold)
    double upkeep_per_minute = 0;
};

// Fills the houses that stand in the human player's cities now (call once, when the scenario opens).
void settle(Economy& economy, const World& world, const ObjectLookup& lookup);

// The inhabitants of a city (index into World::cities) by class, in BGruppen's order, with their mood.
struct ClassPeople {
    std::string name;
    double inhabitants = 0;
    int houses = 0;
    int mood = 0;  // -2..2, as in the last step
};
std::vector<ClassPeople> city_people(const Economy& economy, const World& world, const ObjectLookup& lookup, int city);
// Total capacity of the buildings in a city, including cities without a simulated population.
int city_housing_capacity(const World& world, const ObjectLookup& lookup, int city);

// Average soil fertility on the city's land in a proposed farm's working area.
// Buildings and natural obstacles do not change the soil sample.
// Fertility of one prospective crop field, including the strongest well of its owner.
std::optional<int> crop_field_fertility(const World& world, const ObjectLookup& lookup,
    const AnlageInfo& plant, int island, int x, int y);

struct CropSiteSurvey {
    int fields = 0;
    int fertility = 0;
    int minimum = 0;
    int maximum = 0;
    int irrigated_fields = 0;
};
std::optional<CropSiteSurvey> survey_crop_site(const World& world, const ObjectLookup& lookup,
    const AnlageInfo& farm, int island, int x, int y, int rotation, int city);

enum class ProductionActivity { Enabled, Working, Waiting, Paused, Disabled };
ProductionActivity production_activity(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules);
const char* production_activity_name(ProductionActivity state);
const char* production_issue_name(ProductionIssue issue);
const char* collection_state_name(CollectionState state);
std::array<int, 2> production_cycle_percent(const Economy& economy, int island,
    const AnlageInfo& object, const IslandObject& site, const std::vector<std::string>& wares);
// Ignores disabled products and paused production, but includes blocked collection of existing goods.
bool production_has_problem(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules);
int production_issue_line(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules);
std::string production_description(const AnlageInfo& object, const IslandObject& site,
    const std::vector<std::string>& wares, EconomyRules rules);

enum class ServiceAccess { Missing, OutOfRange, Blocked, Reachable };

struct HouseholdNeed {
    std::string name;
    bool daily = false;
    std::optional<double> city_supply;
    std::optional<bool> local_service;  // range indicator in older saves
    std::optional<ServiceAccess> walking_access;
};

struct HouseholdStatus {
    int city = -1;
    int capacity = 0;
    double residents = 0;
    std::optional<int> mood;
    std::string next_class;
    bool full = false;
    bool supplied = false;
    int illness_seconds = 0;
    std::array<int, 4> missing_materials{};
    std::vector<HouseholdNeed> needs;
};

// Read the selected player's house. City supply is the same value used by growth rules.
std::optional<HouseholdStatus> household_status(const Economy& economy, const World& world, const ObjectLookup& lookup,
                                                int island, int x, int y, std::uint16_t id);
CashFlow recent_cash_flow(const Economy& economy);

// The ware a building produces and the ware it uses up, as ids into `ware_types` (-1: none).
struct ProductionWares {
    int product = -1;
    int input = -1;
};
ProductionWares production_wares(const AnlageInfo& object, const std::vector<std::string>& ware_types);
std::array<ProductionWares, 2> production_lines(const AnlageInfo& object, const std::vector<std::string>& ware_types,
                                               EconomyRules rules);

// One second of game time.
StepReport step(Economy& economy, const World& world, const ObjectLookup& lookup);

}  // namespace a1503::assets
