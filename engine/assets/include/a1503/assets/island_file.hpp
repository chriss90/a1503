// SPDX-License-Identifier: GPL-3.0-or-later
// Island files of Anno 1503 (Scenes/Islands/<climate>/*.scp).
//
//   ANNO
//     WARETYPE    names of the goods (zero-terminated, each preceded by a uint16 number)
//     INSEL5      uint16 x, uint16 y (position in a scenario's world; 0 in island files),
//                 uint16 width, uint16 height, uint32 number, then the island's chunks:
//       INFO        12 bytes; byte 0 is the climate (matches the folder of all 464 files, see
//                   climate_name); the other bytes are not known yet
//       HEIGHT      block: uint16 x, uint16 y, uint8 w, uint8 h, then w*h uint8   (meaning presumed)
//       GFXID       block: uint16 x, uint16 y, uint8 w, uint8 h, then w*h uint16  (terrain graphic)
//       GELAENDE    block header as above (uint16 x, uint16 y, uint8 w, uint8 h), then 6-byte records:
//                     uint16 object (bits 0..13: id in Anlagen.dat, bits 14..15: rotation),
//                     uint8 growth counter (0..19), uint8 height (equals HEIGHT in 90 % of the
//                     records), uint8 x, uint8 y (in the block)
//       PROD2       the same blocks and records as GELAENDE, for what people built: roads, walls,
//                   piers, squares, houses, farms (in scenarios; empty in island files)
//       BERGWERK2   ENTRY mini-chunks: 12-bit x, 12-bit y, uint8 rotation
//       OCCUR       ENTRY2 mini-chunks: type 390 for mining, type 389 for whales
//       FRUCHTBAR   width * height bytes, 0..10 for the base fertility of each field
//       FLUESSE     the same blocks as GELAENDE, for decorative river and surf sprites
//       ANBAU       NUL-terminated crop identifiers with full suitability in their climates
//       DISCOVER    optional raw u32, the low 16 bits are discovery flags by player number
//       KONTORID    optional raw u16
//   After the chunks some files carry bytes that are no chunk; they are ignored.
//
// INSEL4 (only the empty templates *_DUMMY.scp): its data is just uint16 width, uint16 height,
// uint32 0; the island's chunks follow it at the top level instead of inside it.
//
// Blocks are 32x32 (16 at the edge of 80x80 islands) and together cover the whole island.
#pragma once

#include "a1503/assets/chunk_file.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace a1503::assets {

struct ProductionPolicy {
    bool paused = false;
    bool primary = true;
    bool secondary = true;
    friend bool operator==(const ProductionPolicy&, const ProductionPolicy&) = default;
};

enum class ProductionState { Unknown, Working, Waiting };
// Observations from the most recent economy step, reconstructed by replay.
enum class ProductionIssue { None, MissingInput, StockOutOfReach, NoResources, InfertileFields, NoPasture, DepletedOre, ResourcesGrowing, ResourcesDormant };
enum class CollectionState { Unknown, NoStock, NoMarket, NoRoad, AwaitingCollection, CartEnRoute };

// Unique matching sources after the last harvest step; coordinates are local to the island.
struct NaturalInputStatus {
    int ready = 0;
    int growing = 0;
    int infertile = 0;
    int dormant = 0;
    int required = 0; // full-yield equivalent of 100% fertile fields; one tree for forestry
    int next_ready_seconds = -1;
    int next_x = -1;
    int next_y = -1;
    friend bool operator==(const NaturalInputStatus&, const NaturalInputStatus&) = default;
};

struct IslandObject {
    std::uint16_t id = 0;    // object in Anlagen.dat
    int rotation = 0;        // 0..3
    int counter = 0;         // growth counter, 0..19
    int height = 0;          // the object's height (HEIGHT units)
    int x = 0;               // field on the island
    int y = 0;
    int local_stock = 0;     // produced goods remaining at this building during play
    double growth_seconds = -1;  // elapsed growth during play, initialized from counter
    double tavern_demand = 0;  // fractional alcohol demand during play
    int crop_yield_percent = -1;  // current output of a farm that uses fields
    int harvested_tons = 0;  // output taken since this plant matured
    int ready_trees = -1;    // mature trees in range of a woodcutter
    int secondary_stock = 0; // food held by a small farm alongside its alcohol
    int pasture_yield_percent = -1;
    ProductionPolicy production{};
    std::array<double, 2> production_progress{};  // per product; retained while this building is paused
    std::array<ProductionState, 2> production_state{};
    int illness_seconds = 0;  // remaining illness in a house
    std::array<ProductionIssue, 2> production_issue{};
    std::array<CollectionState, 2> collection_state{};
    std::array<NaturalInputStatus, 2> natural_inputs{};
};

// A bridge built during play. Rotation points from its first end toward the other end.
struct BridgeSpan {
    static constexpr int deck_height = 48;
    int x = 0;
    int y = 0;
    int rotation = 0;
    int length = 0;

    int dx() const { return (rotation & 1) ? 0 : (rotation == 2 ? 1 : -1); }
    int dy() const { return (rotation & 1) ? (rotation == 1 ? 1 : -1) : 0; }
    bool contains(int fx, int fy) const {
        const int along = (fx - x) * dx() + (fy - y) * dy();
        return along >= 0 && along < length && fx == x + along * dx() && fy == y + along * dy();
    }
};

struct WildlifeMarker {
    int x = 0;
    int y = 0;
    std::uint16_t third_word = 0;
    std::uint16_t fourth_word = 0;
};

struct WhaleOffset {
    int dx = 0;
    int dy = 0;
    std::uint16_t reference = 0;
    std::uint16_t raw_word = 0;
};

struct WhaleMarker {
    float x = 0, y = 0;
    std::array<WhaleOffset, 3> offsets{};
    std::uint32_t raw_z = 0;
    std::uint16_t header_flags = 0;
};

struct MiningSite {
    int x = 0;
    int y = 0;
    int rotation = 0;
    friend bool operator==(const MiningSite&, const MiningSite&) = default;
};

struct AuthoredMine {
    MiningSite site;
    std::uint16_t id = 0;
};

struct MiningOccurrence {
    float x = 0;
    float y = 0;
    float z = 0;
    std::uint16_t header_flags = 0;
    std::uint32_t raw_value = 0;
    std::uint32_t raw_flags = 0;
};

struct OreReserve {
    int initial = 0;
    int remaining = 0;
};

struct HouseFire {
    int age = 0;
    int effort = 0;
    int generation = 0;
    friend bool operator==(const HouseFire&, const HouseFire&) = default;
};

struct FireCrew {
    std::pair<int, int> target;
    std::vector<std::pair<int, int>> route;  // local fields, station to target
    std::size_t position = 0;
    bool returning = false;
    bool waiting = false;
    friend bool operator==(const FireCrew&, const FireCrew&) = default;
};

struct Island {
    int x = 0;                     // position in the world (scenarios; 0 in island files)
    int y = 0;
    std::uint32_t number = 0;      // the island's number in a scenario
    int width = 0;
    int height = 0;
    std::string format;            // "INSEL5" or "INSEL4"
    int climate = -1;              // INFO byte 0: 0 Polar ... 5 Steppe, -1 without INFO
    std::vector<std::uint16_t> gfx;      // width * height GFXID values, row by row
    std::vector<std::uint8_t> heights;   // width * height HEIGHT values, row by row
    std::vector<std::uint8_t> fertility; // FRUCHTBAR, optional, in steps of 10 percent
    std::vector<IslandObject> objects;   // GELAENDE (nature), in file order
    std::vector<IslandObject> waterways;  // FLUESSE, visual objects without collision
    std::size_t invalid_waterway_blocks = 0;
    std::vector<std::string> crop_records; // ANBAU, decoded from CP1252
    bool has_crop_records = false;
    std::optional<std::uint32_t> discover_raw;
    std::uint16_t surveyed_players = 0;  // additional discoveries recreated from the action log
    std::optional<std::uint16_t> warehouse_id_raw;
    std::vector<IslandObject> buildings; // PROD2 (roads, houses, ...), in file order
    std::vector<BridgeSpan> built_bridges;  // reconstructed from the action log
    std::vector<WildlifeMarker> wildlife;   // HIRSCH, coordinates relative to the island
    std::vector<WhaleMarker> whales;         // OCCUR type 389, island-local coordinates

    std::map<std::pair<int, int>, HouseFire> fires;  // house anchor, recreated from a save's timeline
    std::map<std::pair<int, int>, FireCrew> fire_crews; // station anchor

    // Anchors of mining buildings from the scenario, retained when a building is removed.
    std::vector<AuthoredMine> authored_mines;
    std::vector<MiningSite> mining_sites;              // BERGWERK2, island-local coordinates
    std::vector<MiningOccurrence> mining_occurrences; // OCCUR type 390, island-local coordinates
    // Scenario-local shallow reserves, derived from the survey and replayed from the action log.
    std::optional<std::map<std::pair<int, int>, OreReserve>> ore_reserves;

    std::uint16_t gfx_at(int fx, int fy) const { return gfx[static_cast<std::size_t>(fy * width + fx)]; }
    std::uint8_t height_at(int fx, int fy) const { return heights[static_cast<std::size_t>(fy * width + fx)]; }
    bool discovered_by(int player) const {
        return discover_raw && player >= 0 && player < 16 && (*discover_raw & (1u << player));
    }
    bool surveyed_by(int player) const {
        return discovered_by(player) || (player >= 0 && player < 16 && (surveyed_players & (1u << player)));
    }
    int fertility_at(int fx, int fy) const {
        if (fx < 0 || fy < 0 || fx >= width || fy >= height) return 100;
        const auto index = static_cast<std::size_t>(fy * width + fx);
        return index < fertility.size() ? 10 * fertility[index] : 100;
    }
};

// "Polar", "Tundra", "Nord", "Praerie", "Dschungel", "Steppe" (the folders of Scenes/Islands), or "?".
const char* climate_name(int climate);

struct SpecialCrop {
    std::size_t icon;                // STATUSBAR_ROSHTOFFE and WARE_ANBAU index
    std::string_view record;
    std::string_view label;
    unsigned climates;              // bit by INFO climate
};
std::span<const SpecialCrop> special_crops();
const SpecialCrop* special_crop(std::string_view record);
// Maximum yield on this island. 0 also covers an unknown climate or missing ANBAU data.
int crop_suitability(const Island& island, const SpecialCrop& crop);
// Soil plus irrigation, limited by this crop's island suitability. Missing metadata keeps soil yield.
int effective_crop_fertility(const Island& island, std::string_view crop, int x, int y, int irrigation_bonus = 0);

enum class WaterwayKind { River, Surf, Unknown };
WaterwayKind waterway_kind(std::uint16_t id);

Island parse_island(Bytes bytes);
// One INSEL5 chunk, as found in island files and scenarios.
Island parse_insel5(const Chunk& insel);
Island load_island(const std::filesystem::path& path);

}  // namespace a1503::assets
