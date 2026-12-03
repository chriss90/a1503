// SPDX-License-Identifier: GPL-3.0-or-later
// Figuren.dat: the moving figures of Anno 1503 (people, soldiers, animals, ships) and their
// animations. Built like Anlagen.dat (see anlagen_file.hpp):
//
//   ANNO
//     FIGUREN    368 ENTRY chunks: uint32 0, uint32 figure id, then chunks:
//       PATH       folder of the graphics, e.g. "Schiffe\KleinesSchiff\" or "SoldatReiter\"
//       HEAD       float ?, float speed (the ships' in Figuren.classic are the published speeds
//                  divided by 1000, the expansion's about 20% higher; unit not known), ...
//       LOGIC      44 bytes; ships: byte 17 tons per hold (presumed: 50 for all), byte 19 holds (as in all scenarios),
//                  byte 21 upkeep, uint16 at 22 gold, bytes 32.. tons of BAUWARE's wares in order, byte 38 cannons at most
//       BAUWARE    names of the wares needed to build it, each ending in NUL
//       FORSCHTYPE name of the research needed (missing: none)
//       WARE       e.g. HANDELSCHIFF1..3, KRIEGSCHIFF1..3
//       COLORS     ENTRY chunks with the figure's own palettes (uint32 0, uint32 index, BODY ...)
//       HAEUSER    one ENTRY per animation: uint16 action (0 standing, 4 walking/sailing, ...),
//                  14 more bytes, then chunks:
//         ANIM       uint16 ?, uint16 frames per direction, uint16 milliseconds per frame, ...
//         GFXDATA    source name, e.g. "Stehen\..." or "Maeher gehe leer\..."
//         TEXTURES   per zoom level, records as in Anlagen.dat
//     TEXTURES   three blocks of pixels, zoom 0, 1, 2
//
// An animation's sprites are directions x frames, direction after direction (presumed): ships
// have 16 directions of 1 frame, people 8 directions of 16 frames.
// FigurenHeader.dat is only the first part of this file (its root chunk claims the whole length).
#pragma once

#include "a1503/assets/anlagen_file.hpp"

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace a1503::assets {

struct FigureAnimation {
    int action = 0;
    int frames = 1;  // per direction
    int milliseconds = 0;
    std::string source;  // GFXDATA name
    std::array<std::vector<SpriteInfo>, kAnlagenZoomLevels> sprites;

    int directions() const {
        return frames > 0 ? static_cast<int>(sprites[0].size()) / frames : 0;
    }
};

struct FigureInfo {
    std::uint32_t id = 0;
    std::string path;
    float speed = 0;    // HEAD, in the file's unit; 0 if none
    int hold_tons = 0;  // LOGIC, meaningful for ships
    int holds = 0;
    int gold = 0;       // price, 0 if none
    int upkeep = 0;
    std::string ware;      // WARE: what it counts as when built, e.g. HANDELSCHIFF1
    std::string research;  // FORSCHTYPE: the research it needs
    std::vector<std::pair<std::string, int>> materials;  // BAUWARE with LOGIC's tons
    std::vector<Palette> palettes;
    std::vector<FigureAnimation> animations;

    // The animation for `action`, else the first one; nullptr without any.
    const FigureAnimation* animation(int action) const;
};

class FigurenFile {
public:
    static FigurenFile open(const std::filesystem::path& path);

    const FigureInfo* find(std::uint32_t id) const;
    // The figure's speed as a multiple of figure `of`'s; 0 if either is not known.
    float relative_speed(std::uint32_t id, std::uint32_t of) const;
    const std::map<std::uint32_t, FigureInfo>& figures() const { return figures_; }

    std::vector<std::uint8_t> read_sprite(int zoom, const SpriteInfo& sprite) const;

    // Sprite `index` (direction * frames + frame) of an animation, in the palette its record names
    // (the figure's palettes in the order of their COLORS entries; 70 figures have more than one,
    // and e.g. the lansquenet's sprites all use the second), or in `palette` if given.
    RgbaImage decode(const FigureInfo& figure, const FigureAnimation& animation, int zoom, std::size_t index,
                     std::optional<std::size_t> palette = std::nullopt) const;

private:
    std::filesystem::path path_;
    std::map<std::uint32_t, FigureInfo> figures_;
    std::array<std::uint64_t, kAnlagenZoomLevels> block_offset_{};
    std::array<std::uint64_t, kAnlagenZoomLevels> block_size_{};
};

}  // namespace a1503::assets
