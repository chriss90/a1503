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
//       FRUCHTBAR, FLUESSE, BERGWERK2, OCCUR, ANBAU, DISCOVER, KONTORID ... not read yet
//   After the chunks some files carry bytes that are no chunk; they are ignored.
//
// INSEL4 (only the empty templates *_DUMMY.scp): its data is just uint16 width, uint16 height,
// uint32 0; the island's chunks follow it at the top level instead of inside it.
//
// Blocks are 32x32 (16 at the edge of 80x80 islands) and together cover the whole island.
#pragma once

#include "o1503/assets/chunk_file.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace o1503::assets {

struct ProductionPolicy {
    bool paused = false;
    bool primary = true;
    bool secondary = true;
    friend bool operator==(const ProductionPolicy&, const ProductionPolicy&) = default;
};

enum class ProductionState { Unknown, Working, Waiting };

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
    std::vector<IslandObject> objects;   // GELAENDE (nature), in file order
    std::vector<IslandObject> buildings; // PROD2 (roads, houses, ...), in file order
    std::vector<BridgeSpan> built_bridges;  // reconstructed from the action log
    std::vector<WildlifeMarker> wildlife;   // HIRSCH, coordinates relative to the island

    std::uint16_t gfx_at(int fx, int fy) const { return gfx[static_cast<std::size_t>(fy * width + fx)]; }
    std::uint8_t height_at(int fx, int fy) const { return heights[static_cast<std::size_t>(fy * width + fx)]; }
};

// "Polar", "Tundra", "Nord", "Praerie", "Dschungel", "Steppe" (the folders of Scenes/Islands), or "?".
const char* climate_name(int climate);

Island parse_island(Bytes bytes);
// One INSEL5 chunk, as found in island files and scenarios.
Island parse_insel5(const Chunk& insel);
Island load_island(const std::filesystem::path& path);

}  // namespace o1503::assets
