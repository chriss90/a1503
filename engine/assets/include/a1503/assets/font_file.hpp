// SPDX-License-Identifier: GPL-3.0-or-later
// Fonts of Anno 1503 (*.zei in ToolGfx/, Textures/ and Languages/<language>/): bitmap fonts with an
// outline and a shadow, one glyph per Windows-1252 code.
//
//   CHARSET
//     HEAD   2064 bytes: uint16 a, uint16 b (22, 24 for Startup.zei; 11, 17 for MainSmall.zei;
//            meaning not clear: neither is the baseline exactly), 12 bytes 0, then 256 records of
//            8 bytes, one per code: uint32 advance, uint32 size of its data (0: no glyph; codes
//            0-31 have none, 32-255 all have one)
//     BODY   the glyphs' data one after another, in code order: rows coded like the sprites'
//            (anlagen_file.hpp): byte s, 0xFF end, 0xFE next row, else skip s pixels, read a count
//            n and n pixel bytes. A pixel is 1 (the letter), 2 (its dark outline) or 3 (its
//            shadow, below and to the right). Every glyph of a font has the same number of rows.
//            Its pixels are as wide as its advance, but in MainSmall8 and MainMedium8 one column
//            wider (all 223 glyphs with pixels): they reach into the next glyph.
// Checked on all 31 fonts of the game.
#pragma once

#include "a1503/assets/chunk_file.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace a1503::assets {

enum FontPixel : std::uint8_t { kFontEmpty = 0, kFontLetter = 1, kFontOutline = 2, kFontShadow = 3 };

struct Glyph {
    int advance = 0;                   // to the next glyph
    int width = 0;                     // of the pixels: the advance, or more
    std::vector<std::uint8_t> pixels;  // width x Font::height, FontPixel values
};

struct Font {
    int height = 0;  // rows of every glyph
    int head_a = 0;
    int head_b = 0;
    int baseline = 0;  // the row below the letter 'x' (its last row + 1)
    int cap_top = 0;   // the first row of the letter 'H'
    std::array<Glyph, 256> glyphs;

    bool has(std::uint8_t code) const { return glyphs[code].advance > 0; }
};

Font parse_font(Bytes bytes);
Font load_font(const std::filesystem::path& path);

}  // namespace a1503::assets
