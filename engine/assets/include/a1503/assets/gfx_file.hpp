// SPDX-License-Identifier: GPL-3.0-or-later
// Graphics files of Anno 1503 (*.tex in ToolGfx/ and Textures/).
//
//   ANNO
//     COLOR    uint32 0, uint32 palette id, then
//       BODY     256 entries of 4 bytes: blue, green, red, unused
//     TEXTURE  uint32 0, uint32 texture id, then
//       HEAD     36 bytes, see TextureHeader
//       BODY     the pixels, see PixelFormat
//
// Pixel formats (HEAD.format):
//   TEX_RGB  width * height palette indices, row by row, fully opaque.
//   BSH_RGB  run-length coded with transparency. Read byte s:
//              0xFF  end of the image
//              0xFE  end of the row: next row, x = 0
//              else  skip s transparent pixels, then read byte n and copy n palette indices.
#pragma once

#include "a1503/assets/chunk_file.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace a1503::assets {

struct Rgba {
    std::uint8_t r = 0, g = 0, b = 0, a = 0;
    friend bool operator==(const Rgba&, const Rgba&) = default;
};

struct Palette {
    std::uint32_t id = 0;
    std::array<Rgba, 256> colors{};
};

enum class PixelFormat { Raw, RunLength, Unknown };

struct TextureHeader {
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::uint16_t palette = 0;   // id of the COLOR chunk
    std::uint16_t bits = 0;      // 8 in every known file
    std::string format_name;     // "TEX_RGB", "BSH_RGB"
    PixelFormat format = PixelFormat::Unknown;
    std::int16_t hot_x = 0;      // drawing offset
    std::int16_t hot_y = 0;
};

struct TextureRef {
    std::uint32_t id = 0;
    TextureHeader header;
    Bytes body;  // points into GfxFile's bytes
};

// An 8-bit image: palette indices plus a mask (0 = transparent, 255 = opaque).
struct IndexedImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> indices;
    std::vector<std::uint8_t> alpha;
};

struct RgbaImage {
    int width = 0;
    int height = 0;
    std::vector<Rgba> pixels;
};

TextureHeader parse_texture_header(Bytes head);
IndexedImage decode_pixels(const TextureHeader& header, Bytes body);
RgbaImage to_rgba(const IndexedImage& image, const Palette& palette);
Palette parse_palette(std::uint32_t id, Bytes body);

// A .tex file. Keeps the file's bytes; textures are decoded on demand, since a file
// (ToolGfx/Startup.tex) holds hundreds of them.
class GfxFile {
public:
    static GfxFile load(const std::filesystem::path& path);
    static GfxFile from_bytes(std::vector<std::uint8_t> bytes);

    GfxFile(GfxFile&&) noexcept = default;
    GfxFile& operator=(GfxFile&&) noexcept = default;
    GfxFile(const GfxFile&) = delete;
    GfxFile& operator=(const GfxFile&) = delete;

    const std::vector<Palette>& palettes() const { return palettes_; }
    const std::vector<TextureRef>& textures() const { return textures_; }

    const Palette* palette(std::uint32_t id) const;
    IndexedImage decode(std::size_t index) const;
    // Decoded with the texture's own palette (the first palette when its id is missing).
    RgbaImage decode_rgba(std::size_t index) const;

    // Index of the first texture of the given size, if any.
    std::optional<std::size_t> find_by_size(int width, int height) const;

private:
    GfxFile() = default;
    void parse();

    std::vector<std::uint8_t> bytes_;
    std::vector<Palette> palettes_;
    std::vector<TextureRef> textures_;
};

}  // namespace a1503::assets
