// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/terrain.hpp"

#include <algorithm>
#include <limits>
#include <map>

namespace a1503::assets {

TerrainCell decode_gfx(std::uint16_t gfx) {
    TerrainCell cell;
    const auto texture = static_cast<std::uint16_t>(gfx >> 8);
    const int index = (gfx & 0xFF) >> 2;
    cell.texture = texture == 0 ? kSeaTexture : texture;
    cell.column = index / 8;
    cell.row = index % 8;
    cell.rotation = gfx & 3;
    cell.valid = cell.column < kCellsPerTexture && cell.row < kCellsPerTexture;
    return cell;
}

TerrainCell terrain_cell(const Island& island, int x, int y) {
    const std::uint16_t gfx = island.gfx_at(x, y);
    TerrainCell cell = decode_gfx(gfx);
    if (gfx == 0) {
        // From the world position, so the open sea of all islands and around them forms one pattern.
        cell.column = (island.x + x) % 3;
        cell.row = (island.y + y) % 3;
    }
    return cell;
}

float corner_height(const Island& island, int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= island.width || cy >= island.height) return 0;
    return island.height_at(cx, cy);
}

float corner_light(const Island& island, int cx, int cy) {
    // Rise towards the south-east over two fields; ground rising away from the light faces it.
    const float dx = corner_height(island, cx + 1, cy) - corner_height(island, cx - 1, cy);
    const float dy = corner_height(island, cx, cy + 1) - corner_height(island, cx, cy - 1);
    constexpr float kPerUnit = 0.006f;  // a step of 16 between neighbours (32 over two) = about 0.19
    return std::clamp(kFlatLight + (dx + dy) * kPerUnit, 0.45f, 1.0f);
}

std::array<Uv, 4> cell_uvs(const TerrainCell& cell, float inset) {
    // Which corner of the cell (a, b in 0..1, a along the columns) each field corner shows.
    // Field corners: (0,0) top-left, (1,0) top-right, (1,1) bottom-right, (0,1) bottom-left.
    constexpr int kCorners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const float size = 1.0f / kCellsPerTexture;
    const float lo = inset;
    const float hi = 1.0f - inset;
    std::array<Uv, 4> uvs{};
    for (int i = 0; i < 4; ++i) {
        const int cx = kCorners[i][0];
        const int cy = kCorners[i][1];
        int a = cx;
        int b = cy;
        switch (cell.rotation) {
        case 1: a = 1 - cy; b = cx; break;
        case 2: a = 1 - cx; b = 1 - cy; break;
        case 3: a = cy; b = 1 - cx; break;
        default: break;
        }
        uvs[static_cast<std::size_t>(i)] = Uv{(static_cast<float>(cell.column) + (a ? hi : lo)) * size,
                                              (static_cast<float>(cell.row) + (b ? hi : lo)) * size};
    }
    return uvs;
}

RgbaImage render_top_down(const Island& island, const GfxFile& felder, int tile) {
    if (tile < 1 || island.width < 1 || island.height < 1 ||
        tile > std::numeric_limits<int>::max() / std::max(island.width, island.height)) {
        throw FormatError("tile size is out of range");
    }
    RgbaImage image;
    image.width = island.width * tile;
    image.height = island.height * tile;
    image.pixels.assign(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height), Rgba{});

    // Decoded textures by id, on demand.
    std::map<std::uint16_t, RgbaImage> textures;
    std::map<std::uint32_t, std::size_t> index_of;
    for (std::size_t i = 0; i < felder.textures().size(); ++i) index_of[felder.textures()[i].id] = i;
    auto texture = [&](std::uint16_t id) -> const RgbaImage* {
        if (auto it = textures.find(id); it != textures.end()) return &it->second;
        const auto at = index_of.find(id);
        if (at == index_of.end()) return nullptr;
        return &textures.emplace(id, felder.decode_rgba(at->second)).first->second;
    };

    for (int ty = 0; ty < island.height; ++ty) {
        for (int tx = 0; tx < island.width; ++tx) {
            const TerrainCell cell = terrain_cell(island, tx, ty);
            if (!cell.valid) continue;
            const RgbaImage* source = texture(cell.texture);
            if (!source) continue;
            const auto uv = cell_uvs(cell);
            // Bilinear interpolation of the corner coordinates over the field (exact for a square).
            for (int y = 0; y < tile; ++y) {
                const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(tile);
                for (int x = 0; x < tile; ++x) {
                    const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(tile);
                    const float top_u = uv[0].u + (uv[1].u - uv[0].u) * fx;
                    const float top_v = uv[0].v + (uv[1].v - uv[0].v) * fx;
                    const float bottom_u = uv[3].u + (uv[2].u - uv[3].u) * fx;
                    const float bottom_v = uv[3].v + (uv[2].v - uv[3].v) * fx;
                    const float u = top_u + (bottom_u - top_u) * fy;
                    const float v = top_v + (bottom_v - top_v) * fy;
                    const int sx = std::min(source->width - 1, static_cast<int>(u * static_cast<float>(source->width)));
                    const int sy = std::min(source->height - 1, static_cast<int>(v * static_cast<float>(source->height)));
                    const auto row = static_cast<std::size_t>(ty * tile + y) * static_cast<std::size_t>(image.width);
                    image.pixels[row + static_cast<std::size_t>(tx * tile + x)] =
                        source->pixels[static_cast<std::size_t>(sy * source->width + sx)];
                }
            }
        }
    }
    return image;
}

}  // namespace a1503::assets
