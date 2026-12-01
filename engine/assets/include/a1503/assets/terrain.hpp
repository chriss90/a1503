// SPDX-License-Identifier: GPL-3.0-or-later
// The terrain of an island: which part of which texture of Textures/Felder.tex each field shows.
//
// A GFXID (uint16) of an island field:
//   bits 8..15  texture id in Felder.tex (11..157). 0 = open sea (see kSeaTexture): its cells
//               follow the same 3x3 pattern as land; GFXID 0 (far sea) gets its cell from the
//               field's position, see terrain_cell().
//   bits 2..7   cell n of the texture: column n / 8, row n % 8, each 0..5. Every 256x256 texture
//               is a 6x6 grid of cells (Data/Wachstum.dat: "Size: 6, 6"), built of 2x2 quarters
//               of 3x3 cells; a cell is 256/6 texels wide.
//   bits 0..1   rotation r. Neighbouring fields walk through the texture like this
//               (counted over all islands of the game):
//                 r0: right = column + 1, down = row + 1
//                 r1: right = row + 1,    down = column - 1
//                 r2: right = column - 1, down = row - 1
//                 r3: right = row - 1,    down = column + 1
//               The cell is drawn turned the same way, so neighbours join without a seam.
// Verified: the cell grid and the rotations (statistics and seamless pictures). Presumed: that
// "column" is the texture's x axis and not its y axis (a transposed grid would look the same), and
// that open sea uses Felder texture 32 ("Meer01") - a placeholder until the original's sea is known.
#pragma once

#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/island_file.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace a1503::assets {

inline constexpr std::uint16_t kSeaTexture = 32;
inline constexpr int kCellsPerTexture = 6;

struct TerrainCell {
    std::uint16_t texture = 0;  // Felder.tex texture id; kSeaTexture for open sea
    int column = 0;             // 0..5
    int row = 0;                // 0..5
    int rotation = 0;           // 0..3
    bool valid = false;         // false: column or row out of range
};

TerrainCell decode_gfx(std::uint16_t gfx);

// The cell of field (x, y): decode_gfx, except for GFXID 0 (open sea far from the coast, the same
// value everywhere), which gets its cell from the world position ((island.x + x) % 3, (island.y + y) % 3),
// so the water does not repeat one cell and the open sea around the islands continues the pattern.
TerrainCell terrain_cell(const Island& island, int x, int y);

struct Uv {
    float u = 0;
    float v = 0;
};

// Texture coordinates (0..1) of a field's corners in the order top-left, top-right,
// bottom-right, bottom-left of the field. `inset` (in 0..1 units of a cell) keeps linear
// filtering from bleeding into the neighbouring cell.
std::array<Uv, 4> cell_uvs(const TerrainCell& cell, float inset = 0.0f);

// ---- Relief
// HEIGHT has one value per field: 0 sea, about 48 for plain land, up to 208 on mountains. Field
// (x, y) is drawn with its own value at its top-left corner and those of (x+1, y), (x+1, y+1),
// (x, y+1) at the others; corners beyond the island are at 0. Presumed: over all islands this
// alignment makes the most meadows flat and the most rocks sloped, but only by 1-2 percent
// ahead of the other three alignments.

// Height of corner (cx, cy), 0 <= cx <= width, 0 <= cy <= height.
float corner_height(const Island& island, int cx, int cy);

// Brightness 0..1 of corner (cx, cy) from its slope, lit from the north-west (top-left of the
// island). Flat ground is kFlatLight. Our choice, not the original's lighting.
inline constexpr float kFlatLight = 0.9f;
float corner_light(const Island& island, int cx, int cy);

inline constexpr float kShallowHeight = 28;
std::vector<bool> coastal_corners(int width, int height, std::span<const float> heights);

struct RiverCorner {
    float level = 0;             // water elevation in HEIGHT units
    float distance = -1;         // length of the route to the outlet, or -1 in still water
    int downstream = -1;         // index of the next corner of that route
    float foam = 0;              // rapids and waterfalls marked in FLUESSE
    float flow_x = 0, flow_y = 0; // world-space current, independent of the route used to fill the bed
};

// A water surface routed over the same corner grid as the terrain mesh. A corner is wet
// where level > bed. coastal flags corners connected to the open sea below the coastal contour.
std::vector<RiverCorner> river_surface(const Island& island, std::span<const float> bed,
                                      const std::vector<bool>& coastal);

// The island seen from above, `tile` pixels per field. Fields whose texture is missing stay
// transparent. Used by a1503-tool; the game draws the same cells with the GPU.
RgbaImage render_top_down(const Island& island, const GfxFile& felder, int tile);

}  // namespace a1503::assets
