// SPDX-License-Identifier: GPL-3.0-or-later
// Anlagen.dat: the objects of Anno 1503 (buildings, trees, bushes, grass, rocks) and their graphics.
//
//   ANNO
//     COLORS    ENTRY chunks: uint32 0, uint32 palette id, then mini-chunks of a 6-byte name and a
//               uint16 length: BODY (256 colours, 4 bytes each: blue, green, red, 0) and NAME.
//     ANLAGEN   ENTRY chunks, one per object: uint32 0, uint32 object id, then chunks:
//       HEAD      bytes 0, 1: size in fields (x, y); bytes 3, 4, 5, 6: building materials (bricks,
//                 wood, tools - presumed from pioneer houses needing only byte 4 and paved roads and
//                 stone walls only byte 3 - and marble, which only buildings of the aristocrats
//                 need), uint16 at 8: gold (12000 for the cathedral, 10 for a paved road); byte 17:
//                 the service area in fields from the building's edge (24 houses, markets and
//                 churches, 20 the chapel and small tavern, 7 the fisher, 4 wells and farms, 60 the
//                 whaler: the published figures, give or take one), byte 18 a group (5 houses, 6
//                 farms, 7 workshops, 9 public buildings), uint16 at 44 presumably hit points
//       COLORS    a list of uint32 palette ids (often with zeros: [0, 0, 9]); each sprite record
//                 says which one it uses (all 3018 sprite lists point to a non-zero entry, the same
//                 one for every sprite of a set; [88, 107]: the smoke 88, the building 107)
//       WARE      the good it stands for ("BAUM" tree, "GRAS", ...)
//       PRODTYPE  what the object is: "PIONIER", "SIEDLER", "BUERGER", "KAUFLEUTE", "ARISTOKRATEN"
//                 (houses of the five classes), "HANDWERK", "PLANTAGE", "MARKT", "KONTOR",
//                 "STRASSE", "ROHSTOFF" (plants), ... (70 kinds)
//       ENTRANCE  float x, y pairs, relative to the object's unrotated footprint
//       WALKMASK  uint32 rows of blocked subcells, three subcells per field in each direction
//       FIREPOS   float dx, lift, dy triples, horizontal offsets from the footprint centre
//       HAEUSER   ENTRY chunks, the graphic sets, all drawn: uint16 index, uint16 type, then three
//                 floats: an offset from the object's position in a 3D frame (x, height, y): in
//                 fields along world x, upwards, along world y (checked on chimneys, flag poles and
//                 stills in all four rotations; each step of the object's rotation turns (x, y) into
//                 (y, -x), as the arms of wall corners do). Then chunks:
//         TITLE     name, e.g. "GrosseFichte02"
//         ANIM      uint16 0, uint16 frames, uint16 milliseconds per frame, uint16 raw mode (0, 256, 512;
//                   meaning unknown), 16 bytes 0
//         TEXTURES  per zoom level: uint32 zoom (0..2), uint32 count, then count 36-byte records:
//                     uint16 width, uint16 height, uint16 palette (index into COLORS),
//                     uint16 bits (8), char[12] format,
//                     int16 hot x, int16 hot y, uint32 offset, uint32 size, uint32 ?
//         SHADOW    uint32 3, uint32 0, then the chunks of a set (ANIM, TEXTURES, TITLE, ...) whose
//                   sprites are BSH_ALPHA: the shadows of the set's sprites, one each (110 sets, mostly
//                   trees; two have fewer shadows than sprites and are drawn without them)
//         BODY2, GFXDATA (the artist's .tga name), SOUND2: not used
//     TEXTURES  three blocks, zoom 0, 1, 2: uint32 zoom, uint32 count, then the sprites' pixels;
//               a record's offset counts from the end of these 8 bytes.
//
// Set types (counted over all 1006 sets): 1 plants (trees, grass; ANIM frames = growth stages),
// 2 buildings and other still pictures, 5 roads, 8 rocks and mines, 9 animations on top of the
// object (smoke, flags, windmill sails), 10 water animations (rivers, surf). Sets of type 9 are
// drawn after the others (the windmill's sails come first in the file, its body second).
//
// Sprite pixels ("BSH_RGB" + suffix), run-length coded per row. Read byte s:
//   0xFF end of the sprite, 0xFE next row, else skip s transparent pixels, then a count byte n and
//   n pixels. Suffix starting with "A": the count byte holds the run length in bits 0..5 and an
//   opacity in bits 6..7 (0..3, drawn as (v + 1) / 4 - presumed). "Z" in the suffix (Z, AZ, WZ, ZM):
//   a pixel is 2 bytes, depth then palette index; otherwise (V, AV, H, AH) 1 byte, the index.
//   "BSH_ALPHA" (shadows): the same pairs of skip and count, but without pixel bytes; the n pixels
//   are shadow. A row adds up to the width or ends early (transparent to its end), never longer.
// A few sprites (17 objects) end without 0xFF or have runs 1-3 pixels too long; they are clipped.
//
// Zoom 0 draws a field 80 pixels wide (zoom 1: 40, zoom 2: 20); the hot point is where the
// object's position lies.
#pragma once

#include "a1503/assets/chunk_file.hpp"
#include "a1503/assets/gfx_file.hpp"

#include <array>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace a1503::assets {

inline constexpr int kAnlagenZoomLevels = 3;
inline constexpr int kAnlagenFieldWidth = 80;  // zoom 0, presumed from the 1x1 objects

struct SpriteInfo {
    int width = 0;
    int height = 0;
    int hot_x = 0;
    int hot_y = 0;
    std::string format;
    bool alpha_runs = false;   // count byte carries an opacity
    bool shadow = false;       // BSH_ALPHA: runs without pixel bytes
    int bytes_per_pixel = 1;   // 0 for shadows
    int palette_slot = 0;      // index into the object's COLORS list
    std::uint32_t offset = 0;  // in the TEXTURES block of its zoom level
    std::uint32_t size = 0;
};

enum SetType : int {
    kSetPlant = 1,
    kSetStill = 2,
    kSetRoad = 5,
    kSetRock = 8,
    kSetOverlay = 9,
    kSetWater = 10,
};

struct GraphicSet {
    int type = 0;
    // Offset of the set from the object's position, in fields, for rotation 0.
    float offset_x = 0;
    float offset_y = 0;
    float lift = 0;  // upwards, in half field widths (the camera's zoom unit)
    std::string title;
    std::uint32_t palette = 0;
    int frames = 1;     // ANIM: animation frames or growth stages per rotation
    int frame_ms = 0;   // ANIM: 0 = not animated over time
    int anim_mode = 0;  // ANIM: raw 0, 256, 512 (meaning unknown)
    std::array<std::vector<SpriteInfo>, kAnlagenZoomLevels> sprites;
    std::array<std::vector<SpriteInfo>, kAnlagenZoomLevels> shadows;  // empty, or (almost always) one per sprite

    // Animated over time (smoke, flags, rivers), as opposed to growth stages or a still picture.
    bool animated() const { return frames > 1 && frame_ms > 0 && type != kSetPlant; }
};

// Render policy inferred from the assets; raw ANIM values stay in GraphicSet.
enum class BuildingAnimation { Always, Machinery, WorkOverlay, CrewFlag };
BuildingAnimation building_animation(const GraphicSet& set, bool produces);

struct EntrancePoint {
    float x, y; // local fields from the unrotated footprint's corner
};

struct BuildingExit {
    int x, y;   // field along the footprint's edge
    int dx, dy; // one step outward
    int inward_mask() const { return dx > 0 ? 0b0100 : dx < 0 ? 0b0001 : dy > 0 ? 0b1000 : 0b0010; }
    friend bool operator==(const BuildingExit&, const BuildingExit&) = default;
    friend auto operator<=>(const BuildingExit&, const BuildingExit&) = default;
};

struct FirePosition {
    float x, lift, y; // horizontal offsets in fields, vertical offset in camera zoom units
};

struct AnlageInfo {
    std::uint32_t id = 0;
    std::string ware;
    std::string secondary_ware;  // second WARE entry, e.g. salt at a food stall
    std::string kind;  // PRODTYPE
    std::string infra_min;  // INFRAMIN: the building level that allows it ("INFRA_STUFE_2A"); empty: not built
    std::string raw;   // ROHSTOFF (first): the ware or plant it works up ("WOLLE", "GETREIDE")
    std::string secondary_raw;
    // PROD3 (checked against the game's published building data): u16 0 upkeep when idle, u16 2
    // upkeep when working (gold, presumed per minute), float at 8 seconds of work per ton of `ware`.
    int upkeep_idle = 0;
    int upkeep_working = 0;
    float production_seconds = 0;
    float secondary_production_seconds = 0;
    int build_gold = 0;                 // HEAD
    int reach = 0;                      // HEAD byte 17: the service area (fields from the edge)
    std::array<int, 4> build_materials{};  // HEAD: tools, wood, bricks, marble (see above)
    int size_x = 1;
    int size_y = 1;
    std::vector<EntrancePoint> entrances;
    std::vector<BuildingExit> exits;  // reachable perimeter tiles derived from WALKMASK
    std::vector<FirePosition> fire_positions;
    std::vector<GraphicSet> sets;  // in the file's order
    // The first set's title, palette and sprites.
    std::string title;
    std::uint32_t palette = 0;
    std::array<std::vector<SpriteInfo>, kAnlagenZoomLevels> sprites;
};

BuildingExit turn_exit(const AnlageInfo& object, BuildingExit exit, int rotation);
EntrancePoint turn_entrance(const AnlageInfo& object, EntrancePoint point, int rotation);

SpriteInfo parse_sprite_record(Bytes record);

// Decodes one sprite. Clips runs that leave the sprite and accepts a missing end marker. Shadows
// come out black and opaque; the renderer chooses how dark they are.
RgbaImage decode_sprite(const SpriteInfo& sprite, Bytes data, const Palette& palette);
enum class SpriteChannel { Depth, Alpha };
// Depth preserves the sprite mask. Alpha is a greyscale image of the coverage including empty pixels.
RgbaImage decode_sprite_channel(const SpriteInfo& sprite, Bytes data, SpriteChannel channel);

// Which of a set's sprites shows rotation `rotation` (0..3) at `frame` (animation frame or growth
// stage). The sprites are rotation after rotation, `frames` each; a set with as many sprites as
// frames does not turn. Without frames (1) and with other counts: the rotation, modulo the count.
std::size_t sprite_index(std::size_t sprite_count, int frames, int rotation, int frame);

// The growth stage (0..frames-1) of a plant from the GELAENDE counter (0..19): counter * frames / 20,
// which is counter / 4 for the usual 5 stages (counted over all islands).
int growth_stage(int frames, int counter);

// The same for the first set, guessing the frames from the count: 5 and 20 sprites are 5 growth
// stages (and 4 rotations), others rotations.
std::size_t sprite_index(std::size_t sprite_count, int rotation, int counter);

// Player colour: only flags carry it (palette "Flagge01_01", 30 sets on trading posts, castles,
// walls and shipyards), as a ramp of 25 pure greens. A palette with at least 16 of them (red <= 10,
// blue <= 20, green >= 60) is a player palette; no other palette of the file has more than 4.
bool is_player_palette(const Palette& palette);
// The palette with its pure greens replaced by (r, g, b), keeping their brightness.
Palette with_player_colour(const Palette& palette, std::uint8_t r, std::uint8_t g, std::uint8_t b);

class AnlagenFile {
public:
    // Reads the palettes and the object index; the sprites' pixels stay on disk until decoded.
    static AnlagenFile open(const std::filesystem::path& path);

    const AnlageInfo* find(std::uint32_t id) const;
    const std::map<std::uint32_t, AnlageInfo>& objects() const { return objects_; }
    const std::map<std::uint32_t, Palette>& palettes() const { return palettes_; }
    // The palette with this id, or the first palette when it does not exist.
    const Palette& palette(std::uint32_t id) const;
    const Palette& palette_for(const AnlageInfo& object) const { return palette(object.palette); }

    // The sprite's raw bytes, read from the file.
    std::vector<std::uint8_t> read_sprite(int zoom, const SpriteInfo& sprite) const;
    // A sprite of the object's first set.
    RgbaImage decode(const AnlageInfo& object, int zoom, std::size_t index) const;
    // A sprite of a set, or its shadow.
    RgbaImage decode(const GraphicSet& set, int zoom, std::size_t index, bool shadow = false) const;

private:
    std::filesystem::path path_;
    std::map<std::uint32_t, Palette> palettes_;
    std::map<std::uint32_t, AnlageInfo> objects_;
    std::array<std::uint64_t, kAnlagenZoomLevels> block_offset_{};  // file offset of the pixels
    std::array<std::uint64_t, kAnlagenZoomLevels> block_size_{};
};

}  // namespace a1503::assets
