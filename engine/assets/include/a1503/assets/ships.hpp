// SPDX-License-Identifier: GPL-3.0-or-later
// Ships sailing (our rules; the game's are not known):
//   - Water is every world field outside the islands and every island field below HEIGHT 16, or
//     below 48 with a water texture (not a beach's sand). A ship lying on a beach sets out to water
//     at most 2 fields away. Ships go from field to field, also diagonally but not across a
//     corner of land, along the shortest such way (A*), straightened where the water allows.
//   - A ship sails kShipSpeed fields per second of game time. From rules 26 on its type and cargo
//     count (ship_speed). Its direction (16, as its sprites)
//     follows its course. Each economy step (one second) moves the ships with a route.
//   - A ship founds a city (pays a warehouse's materials) only within kFoundingDistance fields of it.
//   - Loading (our rules): a ship of the human player within kDockDistance fields of a warehouse
//     (KONTOR) of one of the player's cities trades with that city's stock: a ware goes into the
//     holds that already carry it, then into empty ones, kHoldTons each (the scenarios' ships carry
//     at most 50 t a hold); the ship has Unit::holds of them (the same per ship type in all 55
//     scenarios: 2 to 8). Unloading takes from its holds into the stock.
#pragma once

#include "a1503/assets/game.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace a1503::assets {

constexpr float kShipSpeed = 2.0f;         // fields per second of game time
// Rules 26. The types' speeds relative to each other come from Figuren.dat (Unit::speed); our scale
// lets the small trading ship keep kShipSpeed when empty.
constexpr std::uint32_t kSmallTrader = 1502;  // its figure
// What full holds take off the speed. Cargo slows a ship (help/Handelsschiffe.htm); how much, and
// that it does so evenly, is our assumption.
constexpr float kFullCargoSlowdown = 1.0f / 3.0f;
constexpr float kFoundingDistance = 16.0f;  // fields from the warehouse
constexpr float kDockDistance = 8.0f;       // fields from a warehouse to trade with its city
constexpr int kHoldTons = 50;

// The part of its empty speed a ship makes with its cargo: 1 empty, 1 - kFullCargoSlowdown full.
float cargo_speed_factor(const Unit& ship);
// Fields per second of game time with the cargo on board; kShipSpeed before rules 26.
float ship_speed(const World& world, const Unit& ship);

// Total capacity of the ship's holds, in tons.
int ship_capacity(const Unit& ship);
// Space usable by this ware: room in its current holds plus completely empty holds.
int ship_cargo_room(const Unit& ship, int ware);
// Remaining current leg, in game seconds (0 at anchor, -1 for invalid coordinates).
// `speed` in fields per second: ship_speed for the rules in force.
int ship_travel_seconds(const Unit& ship, float speed = kShipSpeed);

enum class ShipTradePhase {
    ToSource, Delivering, ReadyToUnload, Returning, ReadyToLoad, WaitingForGoods,
    NoCargoRoom, MissingSource, MissingDestination, MissingBoth, InvalidOrder, EmptyToDestination, Pausing, Paused,
    ToStop, AtStop  // routes with a plan
};
struct ShipTradeStatus {
    ShipTradePhase phase = ShipTradePhase::InvalidOrder;
    bool source_available = false;
    bool destination_available = false;
    bool attention = true;
    int source_stock = 0;
    int destination_stock = 0;
    int cargo_room = 0;
    int loadable_now = 0; // Current stock, order limit and current usable holds; not a forecast.
    int seconds_left = 0;
    int missing_berths = 0; // with a plan: stops without a warehouse of the player in reach
};
// Read-only survey of an owned ship's active route; does not refresh or service the route.
std::optional<ShipTradeStatus> ship_trade_status(const World& world, const ObjectLookup& lookup, int unit);
// Whether stop `stop` of an owned ship's plan still has a warehouse of the player in reach.
bool ship_trade_berth(const World& world, const ObjectLookup& lookup, int unit, int stop);
const char* ship_trade_phase_name(ShipTradePhase phase);

// Whether world field (x, y) is water a ship can sail on.
bool is_water(const World& world, int x, int y);

// The way from (from_x, from_y) to (to_x, to_y), in world fields: the points to sail to in turn,
// the last one the target (or, on land, the nearest water to it). Empty if there is none.
std::vector<Waypoint> find_route(const World& world, float from_x, float from_y, float to_x, float to_y);

// The sprite direction (0..15) of a ship heading along (dx, dy) in world fields: 2 is to the
// screen's right in the unturned view, each step a sixteenth of a turn clockwise (seen on the
// sprites of the trading ships: 6 heads down the screen, 10 left, 14 up).
int ship_direction(float dx, float dy);

// Moves every unit with a route by `seconds` of game time; returns how many arrived.
int sail(const World& world, float seconds);

// Discover every island near the player's ships. The 12-field range is an a1503 assumption.
void survey_islands(const World& world, int player);
// The closest island the ship can currently see, or -1.
int nearest_survey_island(const World& world, const Unit& ship);

// The distance from a unit to the nearest field of `f` on island `island`, in fields.
float distance_to(const World& world, const Unit& unit, int island, const Footprint& f);

// The city (index into World::cities) of the human player with a warehouse within kDockDistance
// of ship `unit`, or -1.
int docked_city(const World& world, const ObjectLookup& lookup, int unit);

// Moves up to `tons` of ware `ware` from the docked city's stock into ship `unit` (load) or from
// the ship into the stock (unload), as far as stock, holds and room allow; returns the tons moved
// (0 if the ship lies at no warehouse of the player).
int load(const World& world, const ObjectLookup& lookup, int unit, int ware, int tons);
int unload(const World& world, const ObjectLookup& lookup, int unit, int ware, int tons);

std::vector<int> trade_ports(const World& world, const ObjectLookup& lookup);
enum class TradeRouteResult { Started, InvalidOrder, MissingWarehouse, NoWaterRoute };
TradeRouteResult start_trade_route(const World& world, const ObjectLookup& lookup, int unit, ShipTradeOrder order);
// Rules 25: a route of 2 to kTradeStops stops; neighbouring stops (also last and first) lie in
// different cities, a ware occurs once per stop. At a stop the ship unloads first, then loads (our
// order, so that unloading makes room). Amounts are per visit. An action that moves nothing is
// skipped this time, as are all actions of a stop whose warehouse is gone.
bool valid_trade_plan(const World& world, const Unit& ship, const TradePlan& plan);
TradeRouteResult start_trade_plan(const World& world, const ObjectLookup& lookup, int unit, const TradePlan& plan);
bool stop_trade_route(const World& world, int unit);
// Version 24: retain orders and cargo; stop at the next navigation waypoint.
bool pause_trade_route(const World& world, int unit);
bool resume_trade_route(const World& world, int unit);
// Service anchored ships after movement. Returns whether any ship began a leg.
bool service_trade_routes(const World& world, const ObjectLookup& lookup);

}  // namespace a1503::assets
