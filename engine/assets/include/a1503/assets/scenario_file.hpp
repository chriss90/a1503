// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios of Anno 1503 (*.sze in Scenes/ and Languages/<language>/Scenes/): a world with islands.
//
//   ANNO
//     SCENE
//       HEAD       32 bytes: uint32 world width, uint32 world height (fields; 256..1024), ...
//       INSEL5     an island with its position (see island_file.hpp); campaign and single
//                  player scenarios carry all their islands like this
//       INSELLNK   uint16 x, uint16 y, uint16 width, uint16 height, uint32 ?, then a path below
//                  Scenes/ such as "islands\dschungel\d_128x128_dummy.scp": an island the game
//                  picks at random (all 360 links in the game point to the empty *_dummy templates)
//       SPIELER    a player: uint32 0, uint32 player number, then mini-chunks (a 6-byte name and a
//                  uint16 length; 0xFF00 instead means another uint16 length follows, and the
//                  content starts 10 bytes after the name; checked on all 200 such cities). A
//                  player has several SPIELER chunks with the same number: the first holds HEAD,
//                  VOLK, ALIAS, ...; later ones SEL_0..7, cities (STADT2), ships, soldiers, ...
//         HEAD     108 bytes: uint32 kind (8 human, 11 and 12 computer players, 14-17 native
//                  peoples, 2 the dummy player 31; presumed), uint32 money, char[64] name, ...,
//                  byte 76: the colour, 1..8 (blue, red, yellow, turquoise, orange, green, purple,
//                  white, the order of the flags in Data/Startup.dat; 1-based is presumed, as 8
//                  occurs), 0 or 255 when the player chooses it at the start
//         VOLK     the people: "SPIELER" (settlers), "INDIANER", "MONGOLEN", ...; ALIAS a name
//         STADT2   a city: uint16 number, uint16 x, uint16 y (world fields), then mini-chunks:
//           HEAD2    uint32 0, char[32] name, ..., uint32 at 48: a mask of players (own bit set)
//           ID3      its territory in blocks of 8x8 fields on the city's island: uint16 x,
//                    uint16 y / 2 (the stored value is half the field row), bit 14 of the second:
//                    8 bytes follow, one per row, bit c = column c; without it the whole block.
//                    Checked on all 279 cities: each contains its centre, no two overlap, 67 355
//                    of the 67 430 buildings on islands with a city and all 1808 flags lie in one
//           WARE     the city's stock: 56 records of 8 bytes, uint16 ware (= the record's index into
//                    WARETYPE), uint16 amount (tons, presumed; 1..190 in the game), uint32 0
//           BAUMAT   building materials (tools, wood, bricks, marble, unused): records like WARE;
//                    their amounts are mostly 0, the stock is in WARE (not used)
//           VK, EK   sales and purchases (presumed): records of 8 bytes, uint16 ?, uint16 ware,
//                    uint16 ?, uint16 ?; ware 0 = empty slot. The last word is always 0 in the
//                    shipped scenarios.
//           PROD     the city's buildings (houses, workshops, farms, markets, towers, ...): ENTRY
//                    mini-chunks, uint16 x, uint16 y (the building's first field on the island; 8592
//                    of the 8615 in the game are), then mini-chunks: KONTID uint16 (markets and
//                    trading posts: the warehouse's number, 1, 2, ...), CREW (ENTRY mini-chunks
//                    with a unit number, figure id, and an unknown word before HEAD and other
//                    mini-chunks; PRIVAT can carry another CREW), SLICE (two floats, use unknown)
//           STAT2, STST2  statistics: zero in all but 7 cities (filled while playing)
//         SCHIFF, SOLDAT  uint16 number, uint16 figure (Figuren.dat), uint8 player, uint8 direction
//                  (0..15 ships, 0..7 soldiers; presumed), 2 bytes, float x, float y (fields, in the
//                  middle of a field), then mini-chunks HEAD, ...; a ship's NAME is in its PRIVAT;
//                  its WAREN is its cargo: per hold 8 bytes, uint16 ware id, uint16 tons, 4 bytes 0
//                  (the human player's ship in Single_01: 100 t tools, 100 t wood, 50 t food)
//       WARETYPE   the goods: per ware a uint16 id (0..55, in order) and a zero-terminated
//                  German name ("EISENERZ", ...; "UNUSED" for free ids); the same
//                  in all 55 scenarios
//       MAIN, GUID, ROHSTOFF, BIGBROTHER, ... (not read yet)
// Checked on all 55 scenarios of the game: every island lies inside the world, none overlap.
#pragma once

#include "a1503/assets/island_file.hpp"
#include "a1503/assets/text_file.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace a1503::assets {

struct IslandLink {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::uint32_t value = 0;  // meaning unknown (not the climate)
    std::string path;         // as stored, with backslashes, relative to Scenes/
};

enum class UnitKind { Ship, Soldier };

// A point of a ship's route, in world fields.
struct Waypoint {
    float x = 0;
    float y = 0;
    friend bool operator==(const Waypoint&, const Waypoint&) = default;
};

struct ShipTradeOrder {
    int source = -1;
    int destination = -1;
    int ware = -1;
    int tons = 0;
    friend bool operator==(const ShipTradeOrder&, const ShipTradeOrder&) = default;
};

// A route with several ports (rules 25). Each stop has four actions, the first two load and the last
// two unload, with up to four goods each (help/AH_festlegen.htm).
struct TradeGood {
    int ware = -1;
    int tons = 0;
    friend bool operator==(const TradeGood&, const TradeGood&) = default;
};
inline constexpr int kTradeActions = 4;
inline constexpr int kTradeLoadActions = 2;  // actions 0 and 1; the others unload
inline constexpr int kTradeGoods = 4;        // per action
inline constexpr int kTradeStops = 16;       // our limit; the game's is not known
struct TradeStop {
    int city = -1;
    std::array<std::vector<TradeGood>, kTradeActions> actions{};
    friend bool operator==(const TradeStop&, const TradeStop&) = default;
};
using TradePlan = std::vector<TradeStop>;

// A plan under way. Leg i leads from stop i to the next one, the last leg back to stop 0.
struct TradePlanRun {
    TradePlan plan;
    std::vector<Waypoint> berths;
    std::vector<std::vector<Waypoint>> legs;
    int next = 0;  // the stop the ship sails to
    std::vector<std::array<int, kTradeActions>> failures;  // consecutive skips of each action
};

struct ShipTradeRun {
    ShipTradeOrder order;
    Waypoint pickup, dropoff;
    std::vector<Waypoint> outbound, inbound;
    int in_transit = 0;
    bool blocked = false;
    bool outbound_leg = false;
    bool pause_requested = false;
    bool paused = false;
    std::vector<Waypoint> resume_route{};
    int failed_pickups = 0;
    int last_loaded = 0;
    int last_unloaded = 0;
    int warnings = 0;  // times a load (with a plan: any action) was skipped for the third time running
    // With a plan, `order`, the berths and legs above and `in_transit` are unused: unloading takes
    // the ware from all holds. `failed_pickups` is then the worst of the plan's failures.
    std::optional<TradePlanRun> plan{};
};

struct Unit {
    UnitKind kind = UnitKind::Ship;
    int player = 0;
    std::uint16_t figure = 0;
    int direction = 0;
    float x = 0;
    float y = 0;
    std::string name;  // ships only
    struct Hold {
        int ware = 0;  // WARETYPE id
        int tons = 0;
    };
    std::vector<Hold> cargo;  // ships only: the holds with goods (WAREN)
    int holds = 0;            // ships only: all holds, empty ones too (WAREN's records)
    float speed = 0;          // ships: their type's speed, the small trading ship's being 1; 0 if not known
    std::vector<Waypoint> route;  // ships sailing: the points still to reach (ships.hpp)
    std::optional<ShipTradeRun> trade{};
};

// The eight player colours in the game's order (Data/Startup.dat: the flags to choose from), as
// measured on the colour shields of the start screen (ToolGfx/Startup.tex, FARBSCHILDER_MULTI) and
// brightened so that the strongest channel is 255.
struct PlayerColour {
    const char* name;
    std::uint8_t r, g, b;
};
inline constexpr std::array<PlayerColour, 8> kPlayerColours = {{
    {"blue", 0, 170, 255},
    {"red", 255, 72, 16},
    {"yellow", 255, 240, 48},
    {"turquoise", 0, 255, 190},
    {"orange", 255, 150, 0},
    {"green", 40, 230, 40},
    {"purple", 230, 40, 230},
    {"white", 245, 245, 245},
}};

struct Player {
    int number = 0;
    int kind = 0;        // HEAD: 8 human, 11/12 computer, 14-17 native peoples, 2 dummy (presumed)
    std::string name;    // HEAD
    std::string people;  // VOLK
    std::string alias;   // ALIAS
    int colour = -1;     // index into kPlayerColours; -1: chosen at the start
    std::int64_t money = 0;  // HEAD, gold coins (presumed)
    std::optional<std::uint8_t> raw_colour;  // HEAD byte 76, as stored

    // The colour to draw with: the player's, else one by player number (our choice).
    int colour_or_default() const { return colour >= 0 ? colour : number % static_cast<int>(kPlayerColours.size()); }
};

// 8x8 fields of a city's territory, relative to its island.
struct TerritoryBlock {
    int x = 0;
    int y = 0;
    std::uint64_t mask = ~0ull;  // bit row * 8 + column
    friend bool operator==(const TerritoryBlock&, const TerritoryBlock&) = default;
};

struct CrewMember {
    std::uint16_t number = 0;
    std::uint16_t figure = 0;  // Figuren.dat id
    std::uint16_t third_word = 0;
    std::vector<CrewMember> crew;  // PRIVAT/CREW, e.g. members carried by another unit
    friend bool operator==(const CrewMember&, const CrewMember&) = default;
};

struct CityBuilding {
    int x = 0;  // on the city's island
    int y = 0;
    int warehouse = 0;  // KONTID: the warehouse number of a market or trading post, else 0
    std::vector<CrewMember> crew{};
    std::optional<std::array<float, 2>> slice{};
};

struct ScenarioTradeEntry {
    std::uint16_t first_word = 0;
    std::uint16_t ware = 0;
    std::uint16_t third_word = 0;
    std::uint16_t fourth_word = 0;
};

struct City {
    int player = 0;
    int number = 0;
    std::string name;
    int x = 0;  // world fields
    int y = 0;
    int island = -1;  // index into Scenario::islands, -1 if none contains it
    std::vector<TerritoryBlock> territory;
    std::vector<int> stock;  // tons per ware id (WARE)
    std::vector<ScenarioTradeEntry> sells;  // nonempty VK records (presumed sales)
    std::vector<ScenarioTradeEntry> buys;   // nonempty EK records (presumed purchases)
    std::vector<CityBuilding> buildings;  // PROD
    // The human player's trade settings (not from the scenario): ware id -> tons to keep; the trader
    // buys what is above (economy.hpp).
    std::map<int, int> selling;
    std::map<int, int> buying;  // ware id -> tons to fill up to; the trader brings what is missing

    struct MarketClaim {
        int x = 0;
        int y = 0;
        std::vector<TerritoryBlock> territory;
    };
    std::vector<MarketClaim> market_claims;  // markets built by the player with territory expansion
    std::vector<TerritoryBlock> territory_before_markets;  // baseline while market_claims is nonempty

    // Whether the field (relative to the city's island) belongs to the city.
    bool owns(int fx, int fy) const;
};

struct Scenario {
    int width = 0;
    int height = 0;
    std::vector<Island> islands;    // embedded, with their positions
    std::vector<IslandLink> links;  // islands chosen at random by the game
    std::vector<Unit> units;        // ships and soldiers of all players
    std::vector<Player> players;    // by number, as they come
    std::vector<City> cities;
    std::vector<std::string> ware_types;  // WARETYPE: German names by ware id

    const Player* player(int number) const;
    // The player whose city owns the field (relative to island `island`), or -1.
    int owner(int island, int fx, int fy) const;
};

// The ships and soldiers in one SPIELER chunk's data. They sit at varying depths of its mini-chunks,
// so the data is searched for "SCHIFF" and "SOLDAT" headers whose content has the known layout
// (HEAD right after the first 16 bytes).
std::vector<Unit> find_units(Bytes spieler);

// The territory in an ID3 mini-chunk's content; throws FormatError if it does not end exactly.
std::vector<TerritoryBlock> parse_territory(Bytes id3);

// The ware names of a WARETYPE chunk's data, by id. Throws FormatError if the ids are not 0, 1, 2, ...
std::vector<std::string> parse_ware_types(Bytes data);

// The names of the wares in the installation's language: Texte.dat lists them in the sections
// WARE_ROHSTOFF, WARE_BEDARF, WARE_BAUMAT and WARE_WAFFEN, in the order of the wares that are not
// "UNUSED" (ids 1-23, 26-39, 41-44, 46-53). Wares without a text keep their German name.
std::vector<std::string> ware_display_names(const std::vector<std::string>& ware_types, const TextFile& texts);

// The cities in one SPIELER chunk's data (searched for "STADT2", like the units), owned by `player`.
// Their island is not set.
std::vector<City> find_cities(Bytes spieler, int player);

Scenario parse_scenario(Bytes bytes);
Scenario load_scenario(const std::filesystem::path& path);

// The climate folder and size a link asks for, read from its path ("islands\dschungel\
// d_128x128_dummy.scp" -> "dschungel"). Empty if the path has no folder.
std::string link_climate_folder(const IslandLink& link);

}  // namespace a1503::assets
