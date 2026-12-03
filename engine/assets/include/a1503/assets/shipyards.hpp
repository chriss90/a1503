// SPDX-License-Identifier: GPL-3.0-or-later
// Building trading ships (rules 27). Costs, holds, upkeep, speed and the research needed come from
// Figuren.dat; gold, wood, cloth and ropes must be in store before work starts (help/Schiff_bauen.htm).
//
// From the help: the small shipyard builds small vessels only, the large one all kinds
// (help/schiffe.htm). Our rules, the game's are not known:
//   - One order per shipyard. The gold and the goods of the city it stands in are paid at once;
//     cancelling gives all of it back. A shipyard that is gone takes its order with it.
//   - A ship takes kShipBuildSecondsPerGold seconds of game time per gold coin of its price.
//   - It appears on water that leads to the open sea, as near to kLaunchClearance fields from the
//     shipyard as possible and at most kLaunchDistance, not under a building or where another ship
//     lies. Until there is such a field the finished ship waits.
//   - Its name is the first one of Texte.dat [SHIPS] that no ship bears.
//   - Ships of the human player cost their upkeep per minute, like buildings.
//   - Warships, cannons, repair, sale and sinking are not handled.
#pragma once

#include "a1503/assets/economy.hpp"
#include "a1503/assets/ships.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace a1503::assets {

class FigurenFile;

constexpr std::uint16_t kSmallShipyard = 1020;
constexpr std::uint16_t kLargeShipyard = 1021;
constexpr double kShipBuildSecondsPerGold = 0.08;
constexpr float kLaunchDistance = 12.0f;
constexpr float kLaunchClearance = 4.0f;  // wanted between shipyard and ship, so that it is not hidden
constexpr std::size_t kShipNameBytes = 48;

struct ShipType {
    std::uint32_t figure = 0;
    float speed = 0;       // Unit::speed
    int holds = 0;
    int gold = 0;
    int upkeep = 0;        // per minute (presumed)
    int size = 0;          // 1 small, 2 medium, 3 large
    bool trader = false;
    std::vector<std::pair<std::string, int>> materials;  // ware type name, tons
    std::string research;  // FORSCHTYPE, empty if none
    friend bool operator==(const ShipType&, const ShipType&) = default;
};
// The trading ships and warships of Figuren.dat, smaller ones first.
std::vector<ShipType> load_ship_types(const FigurenFile& figuren);
const ShipType* find_ship_type(const World& world, std::uint32_t figure);
int ship_build_seconds(const ShipType& type);

// The shipyard of the human player at (x, y), with its city.
struct Shipyard {
    int city = -1;
    std::uint16_t id = 0;
    Footprint area{};
    explicit operator bool() const { return city >= 0; }
};
Shipyard shipyard_at(const World& world, const ObjectLookup& lookup, int island, int x, int y);
// The types this shipyard builds, researched or not.
std::vector<const ShipType*> shipyard_types(const World& world, std::uint16_t shipyard);

enum class ShipOrderState { Ready, NotAvailable, NoShipyard, WrongShipyard, Busy, NeedsResearch, MissingCosts };
struct ShipOrderCheck {
    ShipOrderState state = ShipOrderState::NotAvailable;
    std::optional<ResearchTopic> research;
    std::string missing;  // "300 gold, 4 STOFFE"
    bool ok() const { return state == ShipOrderState::Ready; }
};
ShipOrderCheck check_ship_order(const Economy& economy, const World& world, const ObjectLookup& lookup,
                                int island, int x, int y, std::uint32_t figure);
bool order_ship(Economy& economy, const World& world, const ObjectLookup& lookup, int island, int x, int y, std::uint32_t figure);
bool cancel_ship(Economy& economy, const World& world, const ObjectLookup& lookup, int island, int x, int y);

// One second of work on every order; returns how many ships were launched (appended to World::units).
int step_shipyards(Economy& economy, const World& world, const ObjectLookup& lookup);
// The upkeep per minute of the human player's ships.
int ship_upkeep(const World& world);

// All cargo of a ship of the human player that sails no trade route; returns the tons lost.
int jettison(const World& world, int unit);
// A ship's name without control characters, '#' and outer spaces, at most kShipNameBytes long.
std::string clean_ship_name(std::string_view text);
bool rename_ship(const World& world, int unit, std::string_view name);

}  // namespace a1503::assets
