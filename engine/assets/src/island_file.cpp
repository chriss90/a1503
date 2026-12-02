// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/construction.hpp"
#include "a1503/assets/text_file.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace a1503::assets {

namespace {

constexpr int kMaxSize = 1024;

// Copies one HEIGHT or GFXID block into the island's grid.
template <class T>
void read_block(const Chunk& chunk, int width, int height, std::vector<T>& grid) {
    const auto data = chunk.data;
    const int x0 = read_u16(data, 0);
    const int y0 = read_u16(data, 2);
    if (data.size() < 6) throw FormatError(chunk.name + " block too short");
    const int bw = data[4];
    const int bh = data[5];
    if (x0 + bw > width || y0 + bh > height) {
        throw FormatError(chunk.name + " block at " + std::to_string(x0) + "," + std::to_string(y0) + " lies outside the island");
    }
    const std::size_t count = static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh);
    if (data.size() < 6 + count * sizeof(T)) throw FormatError(chunk.name + " block too short");
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const std::size_t at = 6 + (static_cast<std::size_t>(y) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x)) * sizeof(T);
            const auto index = static_cast<std::size_t>((y0 + y) * width + x0 + x);
            if constexpr (sizeof(T) == 2) {
                grid[index] = read_u16(data, at);
            } else {
                grid[index] = data[at];
            }
        }
    }
}

void read_objects(const Chunk& chunk, int width, int height, std::vector<IslandObject>& objects) {
    const auto data = chunk.data;
    if (data.size() < 6) throw FormatError(chunk.name + " block too short");
    const int x0 = read_u16(data, 0);
    const int y0 = read_u16(data, 2);
    const int bw = data[4];
    const int bh = data[5];
    if ((data.size() - 6) % 6 != 0) throw FormatError(chunk.name + " length is no multiple of 6");
    for (std::size_t at = 6; at + 6 <= data.size(); at += 6) {
        const std::uint16_t value = read_u16(data, at);
        IslandObject object;
        object.id = static_cast<std::uint16_t>(value & 0x3FFF);
        object.rotation = value >> 14;
        object.counter = data[at + 2];
        object.height = data[at + 3];
        const int bx = data[at + 4];
        const int by = data[at + 5];
        if (bx >= bw || by >= bh || x0 + bx >= width || y0 + by >= height) {
            throw FormatError(chunk.name + " object outside its block");
        }
        object.x = x0 + bx;
        object.y = y0 + by;
        objects.push_back(object);
    }
}

}  // namespace

WaterwayKind waterway_kind(std::uint16_t id) {
    if (id >= 2701 && id <= 2707) return WaterwayKind::River;
    if (id == 2708 || id == 2709) return WaterwayKind::Surf;
    return WaterwayKind::Unknown;
}

std::span<const SpecialCrop> special_crops() {
    // The local help gives the growing regions. The order follows WARE_ANBAU.
    constexpr unsigned north = 1u << 2, prairie = 1u << 3, jungle = 1u << 4, steppe = 1u << 5;
    static constexpr SpecialCrop crops[]{
        {1, "TABAKBAUM", "Tobacco", prairie},
        {2, "GEWUERZBAUM", "Spices", steppe},
        {4, "ZUCKERROHR", "Sugarcane", jungle},
        {5, "BAUMWOLLE", "Cotton", prairie | jungle},
        {6, "WEINTRAUBEN", "Wine", north | prairie | steppe},
        {8, "HOPFENBAUM", "Hops", north},
        {9, "SEIDENRAUPE", "Silk", jungle},
        {10, "FARBBAUM", "Indigo", jungle},
        {11, "KRÄUTER", "Medicinal herbs", north},
    };
    return crops;
}

int crop_suitability(const Island& island, const SpecialCrop& crop) {
    if (!island.has_crop_records || island.climate < 0 || island.climate >= 6) return 0;
    if (!(crop.climates & (1u << island.climate))) return 0;
    return std::ranges::find(island.crop_records, crop.record) != island.crop_records.end() ? 100 : 50;
}

const SpecialCrop* special_crop(std::string_view record) {
    // Object identifiers retain the legacy byte encoding, while ANBAU is decoded to UTF-8.
    if (record == "KR\xC4UTER") record = "KRÄUTER";
    const auto crops = special_crops();
    const auto found = std::ranges::find(crops, record, &SpecialCrop::record);
    return found == crops.end() ? nullptr : &*found;
}

int effective_crop_fertility(const Island& island, std::string_view crop, int x, int y, int irrigation_bonus) {
    const int soil = std::clamp(island.fertility_at(x, y), 0, 100);
    const int irrigated = std::min(100, soil + std::clamp(irrigation_bonus, 0, 100));
    const auto* special = special_crop(crop);
    if (!special || !island.has_crop_records || island.climate < 0 || island.climate >= 6) return irrigated;
    return irrigated * crop_suitability(island, *special) / 100;
}

const char* climate_name(int climate) {
    static constexpr const char* kNames[] = {"Polar", "Tundra", "Nord", "Praerie", "Dschungel", "Steppe"};
    return climate >= 0 && climate < 6 ? kNames[climate] : "?";
}

namespace {

void read_island_markers(const Chunk& chunk, Island& island) {
    const bool sites = chunk.name == "BERGWERK2";
    const auto data = chunk.data;
    for (std::size_t at = 0; at < data.size();) {
        std::size_t body = 0, length = 0;
        if (!read_mini_chunk(data, at, body, length)) break;
        const std::string_view name(reinterpret_cast<const char*>(data.data() + at), 6);
        const auto record = data.subspan(body, length);
        at = body + length;

        if (sites && name == std::string_view("ENTRY\0", 6) && length == 4) {
            const int x = read_u16(record, 0) & 0xFFF;
            const int y = read_u16(record, 1) >> 4;
            const int rotation = record[3];
            if (x < island.width && y < island.height && rotation < 4) {
                island.mining_sites.push_back({x, y, rotation});
            }
        } else if (!sites && name == "ENTRY2" && length >= 16) {
            const float x = std::bit_cast<float>(read_u32(record, 4));
            const float y = std::bit_cast<float>(read_u32(record, 8));
            if (!(x >= 0 && x < static_cast<float>(island.width) && y >= 0 && y < static_cast<float>(island.height))) continue;
            const auto type = read_u16(record, 2);
            if (type == 390 && length == 24) {
                const float z = std::bit_cast<float>(read_u32(record, 12));
                if (std::isfinite(z)) {
                    island.mining_occurrences.push_back({x, y, z, read_u16(record, 0), read_u32(record, 16), read_u32(record, 20)});
                }
            } else if (type == 389 && length == 42 && read_u16(record, 22) == 18 &&
                       std::string_view(reinterpret_cast<const char*>(record.data() + 16), 6) == std::string_view("WHALE\0", 6)) {
                WhaleMarker whale{x, y};
                whale.raw_z = read_u32(record, 12);
                whale.header_flags = read_u16(record, 0);
                for (std::size_t i = 0; i < whale.offsets.size(); ++i) {
                    const auto part = 24 + 6 * i;
                    whale.offsets[i] = {std::bit_cast<std::int8_t>(record[part + 2]), std::bit_cast<std::int8_t>(record[part + 3]),
                                        read_u16(record, part + 4), read_u16(record, part)};
                }
                island.whales.push_back(whale);
            }
        }
    }
}

Island fill_island(Island island, const std::vector<Chunk>& parts) {
    if (island.width <= 0 || island.height <= 0 || island.width > kMaxSize || island.height > kMaxSize) {
        throw FormatError("implausible island size " + std::to_string(island.width) + "x" + std::to_string(island.height));
    }
    const auto cells = static_cast<std::size_t>(island.width) * static_cast<std::size_t>(island.height);
    island.gfx.assign(cells, 0);
    island.heights.assign(cells, 0);
    for (const auto& chunk : parts) {
        if (chunk.name == "GFXID") {
            read_block(chunk, island.width, island.height, island.gfx);
        } else if (chunk.name == "HEIGHT") {
            read_block(chunk, island.width, island.height, island.heights);
        } else if (chunk.name == "FRUCHTBAR" && chunk.data.size() == cells &&
                   std::ranges::none_of(chunk.data, [](std::uint8_t value) { return value > 10; })) {
            island.fertility.assign(chunk.data.begin(), chunk.data.end());
        } else if (chunk.name == "GELAENDE") {
            read_objects(chunk, island.width, island.height, island.objects);
        } else if (chunk.name == "FLUESSE") {
            // Decorative records are optional. A damaged block cannot invalidate the terrain.
            std::vector<IslandObject> block;
            try {
                read_objects(chunk, island.width, island.height, block);
                island.waterways.insert(island.waterways.end(), block.begin(), block.end());
            } catch (const FormatError&) {
                ++island.invalid_waterway_blocks;
            }
        } else if (chunk.name == "ANBAU") {
            island.has_crop_records = true;
            island.crop_records.clear();
            std::string_view names(reinterpret_cast<const char*>(chunk.data.data()), chunk.data.size());
            while (!names.empty()) {
                const auto end = names.find('\0');
                if (end == std::string_view::npos) break;
                if (end) island.crop_records.push_back(cp1252_to_utf8(names.substr(0, end)));
                names.remove_prefix(end + 1);
            }
        } else if (chunk.name == "DISCOVER" && chunk.data.size() == 4) {
            island.discover_raw = read_u32(chunk.data, 0);
        } else if (chunk.name == "KONTORID" && chunk.data.size() == 2) {
            island.warehouse_id_raw = read_u16(chunk.data, 0);
        } else if (chunk.name == "PROD2") {
            read_objects(chunk, island.width, island.height, island.buildings);
        } else if (chunk.name == "BERGWERK2" || chunk.name == "OCCUR") {
            read_island_markers(chunk, island);
        } else if (chunk.name == "HIRSCH") {
            for (std::size_t at = 0; at + 8 <= chunk.data.size(); at += 8) {
                const int x = read_u16(chunk.data, at);
                const int y = read_u16(chunk.data, at + 2);
                if (x >= island.width || y >= island.height) continue;
                island.wildlife.push_back({x, y, read_u16(chunk.data, at + 4), read_u16(chunk.data, at + 6)});
            }
        } else if (chunk.name == "INFO" && !chunk.data.empty()) {
            island.climate = chunk.data[0];
        }
    }
    for (const auto& building : island.buildings) {
        if (mountain_resource(building.id) != MountainResource::None) {
            island.authored_mines.push_back({{building.x, building.y, building.rotation}, building.id});
        }
    }
    return island;
}

}  // namespace

Island parse_insel5(const Chunk& insel) {
    if (insel.data.size() < 12) throw FormatError("INSEL5 too short");
    Island island;
    island.format = "INSEL5";
    island.x = read_u16(insel.data, 0);
    island.y = read_u16(insel.data, 2);
    island.width = read_u16(insel.data, 4);
    island.height = read_u16(insel.data, 6);
    island.number = read_u32(insel.data, 8);
    return fill_island(std::move(island), parse_chunks_lenient(insel.data.subspan(12), insel.offset + kChunkHeaderSize + 12));
}

Island parse_island(Bytes bytes) {
    const auto top = parse_chunks_lenient(bytes);
    const Chunk* root = find_root(top);
    if (!root) throw FormatError("no ANNO chunk");
    const auto level1 = parse_chunks_lenient(root->data, root->offset + kChunkHeaderSize);

    if (const Chunk* insel = find(level1, "INSEL5")) return parse_insel5(*insel);
    if (const Chunk* old = find(level1, "INSEL4")) {
        Island island;
        island.format = "INSEL4";
        island.width = read_u16(old->data, 0);
        island.height = read_u16(old->data, 2);
        return fill_island(std::move(island), level1);
    }
    throw FormatError("no INSEL5 or INSEL4 chunk");
}

Island load_island(const std::filesystem::path& path) {
    const auto bytes = read_file(path);
    try {
        return parse_island(bytes);
    } catch (const FormatError& error) {
        throw FormatError(path.string() + ": " + error.what());
    }
}

}  // namespace a1503::assets
