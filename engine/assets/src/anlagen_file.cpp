// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/anlagen_file.hpp"

#include "a1503/assets/text_file.hpp"
#include "sprite_store.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>

namespace a1503::assets {

namespace {

using detail::Header;
using detail::parse_palettes;
using detail::read_header;
using detail::read_range;
using detail::zero_terminated;


// The chunks of a graphic set (or of its SHADOW): TITLE, ANIM, TEXTURES and SHADOW.
void parse_set_chunks(Bytes data, GraphicSet& set, bool shadow) {
    for (const auto& chunk : parse_chunks_lenient(data)) {
        if (chunk.name == "TITLE") {
            if (!shadow) set.title = cp1252_to_utf8(zero_terminated(chunk.data));
        } else if (chunk.name == "ANIM" && chunk.data.size() >= 8) {
            if (shadow) continue;
            set.frames = std::max<int>(1, read_u16(chunk.data, 2));
            set.frame_ms = read_u16(chunk.data, 4);
            set.anim_mode = read_u16(chunk.data, 6);
        } else if (chunk.name == "TEXTURES" && chunk.data.size() >= 8) {
            const auto zoom = read_u32(chunk.data, 0);
            const auto count = read_u32(chunk.data, 4);
            if (zoom >= kAnlagenZoomLevels) throw FormatError("sprite zoom level " + std::to_string(zoom));
            if (chunk.data.size() < 8 + static_cast<std::size_t>(count) * 36) throw FormatError("sprite records too short");
            auto& sprites = shadow ? set.shadows[zoom] : set.sprites[zoom];
            for (std::uint32_t i = 0; i < count; ++i) sprites.push_back(parse_sprite_record(chunk.data.subspan(8 + i * 36, 36)));
        } else if (chunk.name == "SHADOW" && !shadow && chunk.data.size() >= 8) {
            parse_set_chunks(chunk.data.subspan(8), set, true);
        }
    }
}

GraphicSet parse_set(const Chunk& chunk) {
    GraphicSet set;
    if (chunk.data.size() < 16) return set;
    set.type = read_u16(chunk.data, 2);
    const auto f = [&](std::size_t at) { return std::bit_cast<float>(read_u32(chunk.data, at)); };
    // A 3D frame (x, height, y): the first float runs along the world's x, the third along its y.
    set.offset_x = f(4);
    set.lift = f(8);
    set.offset_y = f(12);
    parse_set_chunks(chunk.data.subspan(16), set, false);
    return set;
}

// The palette of a set: the COLORS entry its sprites name, else the first non-zero entry.
std::uint32_t set_palette(const std::vector<std::uint32_t>& colors, const GraphicSet* set) {
    if (set && !set->sprites[0].empty()) {
        const auto slot = static_cast<std::size_t>(set->sprites[0].front().palette_slot);
        if (slot < colors.size() && colors[slot] != 0) return colors[slot];
    }
    for (const auto id : colors) {
        if (id != 0) return id;
    }
    return 0;
}

void parse_access(AnlageInfo& object, Bytes entrance, Bytes mask) {
    if (entrance.size() % 8 != 0) return;
    for (std::size_t at = 0; at < entrance.size(); at += 8) {
        const float x = std::bit_cast<float>(read_u32(entrance, at));
        const float y = std::bit_cast<float>(read_u32(entrance, at + 4));
        if (x >= 0 && y >= 0 && x < static_cast<float>(object.size_x) && y < static_cast<float>(object.size_y)) {
            object.entrances.push_back({x, y});
        }
    }
    const int width = 3 * object.size_x, height = 3 * object.size_y;
    if (object.entrances.empty() || width > 32 || mask.size() != static_cast<std::size_t>(4 * height)) return;

    const auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < width && y < height; };
    const auto blocked = [&](int x, int y) { return (read_u32(mask, static_cast<std::size_t>(y) * 4) & (1u << x)) != 0; };
    std::vector<bool> visited(static_cast<std::size_t>(width * height));
    std::vector<std::pair<int, int>> queue;
    const auto enqueue = [&](int x, int y) {
        if (!inside(x, y) || blocked(x, y)) return;
        const auto index = static_cast<std::size_t>(y * width + x);
        if (visited[index]) return;
        visited[index] = true;
        queue.emplace_back(x, y);
    };
    constexpr std::pair<int, int> neighbours[]{{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    for (const auto entrance_point : object.entrances) {
        const int x = std::min(width - 1, static_cast<int>(3 * entrance_point.x));
        const int y = std::min(height - 1, static_cast<int>(3 * entrance_point.y));
        // Some markers lie in the wall itself. Try its immediately adjacent open subcells.
        if (!blocked(x, y)) enqueue(x, y);
        else for (const auto& [dx, dy] : neighbours) enqueue(x + dx, y + dy);
    }
    std::set<BuildingExit> exits;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto [x, y] = queue[i];
        for (const auto& [dx, dy] : neighbours) {
            if (!inside(x + dx, y + dy)) exits.insert({x / 3, y / 3, dx, dy});
            else enqueue(x + dx, y + dy);
        }
    }
    object.exits.assign(exits.begin(), exits.end());
}

void parse_fire_positions(AnlageInfo& object, Bytes data) {
    if (data.size() % 12 != 0) return;
    for (std::size_t at = 0; at < data.size(); at += 12) {
        const float x = std::bit_cast<float>(read_u32(data, at));
        const float lift = std::bit_cast<float>(read_u32(data, at + 4));
        const float y = std::bit_cast<float>(read_u32(data, at + 8));
        if (std::abs(x) <= static_cast<float>(object.size_x) && std::abs(y) <= static_cast<float>(object.size_y) &&
            lift >= 0 && lift <= 8) object.fire_positions.push_back({x, lift, y});
    }
}

void parse_objects(Bytes data, std::map<std::uint32_t, AnlageInfo>& objects) {
    for (const auto& entry : parse_chunks_lenient(data)) {
        if (entry.name != "ENTRY" || entry.data.size() < 8) continue;
        AnlageInfo object;
        object.id = read_u32(entry.data, 4);
        std::vector<std::uint32_t> colors;
        Bytes entrance, walk_mask, fire_positions;
        for (const auto& chunk : parse_chunks_lenient(entry.data.subspan(8))) {
            if (chunk.name == "HEAD" && chunk.data.size() >= 2) {
                object.size_x = std::max<int>(1, chunk.data[0]);
                object.size_y = std::max<int>(1, chunk.data[1]);
                if (chunk.data.size() >= 10) {
                    object.build_materials = {chunk.data[5], chunk.data[4], chunk.data[3], chunk.data[6]};
                    object.build_gold = read_u16(chunk.data, 8);
                }
                if (chunk.data.size() >= 18) object.reach = chunk.data[17];
            } else if (chunk.name == "COLORS") {
                for (std::size_t at = 0; at + 4 <= chunk.data.size(); at += 4) colors.push_back(read_u32(chunk.data, at));
            } else if (chunk.name == "WARE") {
                object.ware = zero_terminated(chunk.data);
                if (object.ware.size() < chunk.data.size()) {
                    object.secondary_ware = zero_terminated(chunk.data.subspan(object.ware.size() + 1));
                }
            } else if (chunk.name == "ROHSTOFF") {
                object.raw = zero_terminated(chunk.data);
                if (object.raw.size() < chunk.data.size()) {
                    object.secondary_raw = zero_terminated(chunk.data.subspan(object.raw.size() + 1));
                }
            } else if (chunk.name == "PROD3" && chunk.data.size() >= 12) {
                object.upkeep_idle = read_u16(chunk.data, 0);
                object.upkeep_working = read_u16(chunk.data, 2);
                float seconds = 0;
                std::memcpy(&seconds, chunk.data.data() + 8, 4);
                object.production_seconds = std::isfinite(seconds) && seconds > 0 ? seconds : 0;
                if (chunk.data.size() >= 16) {
                    std::memcpy(&seconds, chunk.data.data() + 12, 4);
                    object.secondary_production_seconds = std::isfinite(seconds) && seconds > 0 ? seconds : 0;
                }
            } else if (chunk.name == "INFRAMIN") {
                object.infra_min = zero_terminated(chunk.data);
            } else if (chunk.name == "PRODTYPE") {
                object.kind = zero_terminated(chunk.data);
            } else if (chunk.name == "ENTRANCE") {
                entrance = chunk.data;
            } else if (chunk.name == "WALKMASK") {
                walk_mask = chunk.data;
            } else if (chunk.name == "FIREPOS") {
                fire_positions = chunk.data;
            } else if (chunk.name == "HAEUSER") {
                for (const auto& set : parse_chunks_lenient(chunk.data)) {
                    if (set.name == "ENTRY") object.sets.push_back(parse_set(set));
                }
            }
        }
        parse_access(object, entrance, walk_mask);
        parse_fire_positions(object, fire_positions);
        for (auto& set : object.sets) set.palette = set_palette(colors, &set);
        if (!object.sets.empty()) {
            object.title = object.sets.front().title;
            object.palette = object.sets.front().palette;
            object.sprites = object.sets.front().sprites;
        } else {
            object.palette = set_palette(colors, nullptr);
        }
        objects[object.id] = std::move(object);
    }
}

}  // namespace

BuildingExit turn_exit(const AnlageInfo& object, BuildingExit exit, int rotation) {
    int width = object.size_x, height = object.size_y;
    for (int r = 0; r < (rotation & 3); ++r) {
        exit = {exit.y, width - 1 - exit.x, exit.dy, -exit.dx};
        std::swap(width, height);
    }
    return exit;
}

EntrancePoint turn_entrance(const AnlageInfo& object, EntrancePoint point, int rotation) {
    float width = static_cast<float>(object.size_x), height = static_cast<float>(object.size_y);
    for (int r = 0; r < (rotation & 3); ++r) {
        point = {point.y, width - point.x};
        std::swap(width, height);
    }
    return point;
}

SpriteInfo parse_sprite_record(Bytes record) {
    if (record.size() < 36) throw FormatError("sprite record too short");
    SpriteInfo sprite;
    sprite.width = read_u16(record, 0);
    sprite.height = read_u16(record, 2);
    sprite.palette_slot = read_u16(record, 4);
    sprite.format = zero_terminated(record.subspan(8, 12));
    sprite.hot_x = static_cast<std::int16_t>(read_u16(record, 20));
    sprite.hot_y = static_cast<std::int16_t>(read_u16(record, 22));
    sprite.offset = read_u32(record, 24);
    sprite.size = read_u32(record, 28);
    if (sprite.format == "BSH_ALPHA") {
        sprite.shadow = true;
        sprite.bytes_per_pixel = 0;
        return sprite;
    }
    const std::string prefix = "BSH_RGB";
    if (!sprite.format.starts_with(prefix)) throw FormatError("unknown sprite format \"" + sprite.format + "\"");
    const std::string suffix = sprite.format.substr(prefix.size());
    sprite.alpha_runs = suffix.starts_with("A");
    sprite.bytes_per_pixel = suffix.find('Z') != std::string::npos ? 2 : 1;
    return sprite;
}

namespace {

template <typename Pixel>
RgbaImage unpack_sprite(const SpriteInfo& sprite, Bytes data, Rgba empty, const Pixel& pixel) {
    RgbaImage image;
    image.width = sprite.width;
    image.height = sprite.height;
    image.pixels.assign(static_cast<std::size_t>(sprite.width) * static_cast<std::size_t>(sprite.height), empty);
    const std::size_t bpp = static_cast<std::size_t>(sprite.bytes_per_pixel);
    std::size_t pos = 0;
    std::int64_t x = 0;
    int y = 0;
    while (pos < data.size() && y < sprite.height) {
        const std::uint8_t skip = data[pos++];
        if (skip == 0xFF) break;
        if (skip == 0xFE) {
            x = 0;
            ++y;
            continue;
        }
        if (pos >= data.size()) break;
        const std::uint8_t count_byte = data[pos++];
        int run = count_byte;
        std::uint8_t alpha = 255;
        if (sprite.alpha_runs) {
            run = count_byte & 0x3F;
            alpha = static_cast<std::uint8_t>(((count_byte >> 6) + 1) * 255 / 4);
        }
        x += skip;
        const std::size_t run_bytes = static_cast<std::size_t>(run) * bpp;
        if (run_bytes > data.size() - pos) break;
        const auto row = static_cast<std::size_t>(y) * static_cast<std::size_t>(sprite.width);
        for (int i = 0; i < run; ++i) {
            const auto px = x + i;
            if (px >= 0 && px < sprite.width) {
                const auto sample = data.subspan(pos + static_cast<std::size_t>(i) * bpp, bpp);
                image.pixels[row + static_cast<std::size_t>(px)] = pixel(sample, alpha);
            }
        }
        pos += run_bytes;
        x += run;
    }
    return image;
}

}  // namespace

RgbaImage decode_sprite(const SpriteInfo& sprite, Bytes data, const Palette& palette) {
    return unpack_sprite(sprite, data, Rgba{}, [&](Bytes sample, std::uint8_t alpha) {
        Rgba color = sprite.shadow ? Rgba{0, 0, 0, 255} : palette.colors[sample.back()];
        color.a = alpha;
        return color;
    });
}

RgbaImage decode_sprite_channel(const SpriteInfo& sprite, Bytes data, SpriteChannel channel) {
    if (channel == SpriteChannel::Depth) {
        if (sprite.shadow || sprite.bytes_per_pixel != 2) throw FormatError("sprite has no depth channel");
        return unpack_sprite(sprite, data, Rgba{}, [](Bytes sample, std::uint8_t alpha) {
            const auto z = sample.front();
            return Rgba{z, z, z, alpha};
        });
    }
    return unpack_sprite(sprite, data, Rgba{0, 0, 0, 255}, [](Bytes, std::uint8_t alpha) {
        return Rgba{alpha, alpha, alpha, 255};
    });
}

BuildingAnimation building_animation(const GraphicSet& set, bool produces) {
    if (!set.animated()) return BuildingAnimation::Always;
    if (set.anim_mode == 512 && set.title.starts_with("Flagge")) return BuildingAnimation::CrewFlag;
    if (produces && set.anim_mode == 256) return BuildingAnimation::Machinery;
    if (produces && set.anim_mode == 512 && set.type == kSetOverlay) return BuildingAnimation::WorkOverlay;
    return BuildingAnimation::Always;
}

std::size_t sprite_index(std::size_t sprite_count, int frames, int rotation, int frame) {
    if (sprite_count == 0) return 0;
    const auto rot = static_cast<std::size_t>(rotation & 3);
    const auto per_rotation = static_cast<std::size_t>(std::max(1, frames));
    if (per_rotation == 1 || sprite_count % per_rotation != 0) return rot % sprite_count;
    const auto f = static_cast<std::size_t>(std::max(0, frame)) % per_rotation;
    const std::size_t rotations = sprite_count / per_rotation;
    return (rot % rotations) * per_rotation + f;
}

int growth_stage(int frames, int counter) {
    return std::clamp(counter, 0, 19) * std::max(1, frames) / 20;
}

std::size_t sprite_index(std::size_t sprite_count, int rotation, int counter) {
    const int frames = sprite_count == 5 || sprite_count == 20 ? 5 : 1;
    return sprite_index(sprite_count, frames, rotation, growth_stage(frames, counter));
}

namespace {

bool is_player_green(const Rgba& c) { return c.r <= 10 && c.b <= 20 && c.g >= 60; }

}  // namespace

bool is_player_palette(const Palette& palette) {
    int greens = 0;
    for (const auto& c : palette.colors) greens += is_player_green(c) ? 1 : 0;
    return greens >= 16;
}

Palette with_player_colour(const Palette& palette, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    Palette out = palette;
    for (auto& c : out.colors) {
        if (!is_player_green(c)) continue;
        const int light = c.g;
        c.r = static_cast<std::uint8_t>(r * light / 255);
        c.g = static_cast<std::uint8_t>(g * light / 255);
        c.b = static_cast<std::uint8_t>(b * light / 255);
    }
    return out;
}

AnlagenFile AnlagenFile::open(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    in.seekg(0, std::ios::end);
    const auto file_size = static_cast<std::uint64_t>(in.tellg());

    AnlagenFile file;
    file.path_ = path;
    Header root;
    if (!read_header(in, 0, file_size, root) || root.name != "ANNO") throw FormatError(path.string() + ": no ANNO chunk");
    const std::uint64_t end = root.data_offset + root.length;
    for (std::uint64_t offset = root.data_offset;;) {
        Header header;
        if (!read_header(in, offset, end, header)) break;
        try {
            if (header.name == "COLORS") {
                const auto data = read_range(in, header.data_offset, header.length);
                parse_palettes(data, file.palettes_);
            } else if (header.name == "ANLAGEN") {
                const auto data = read_range(in, header.data_offset, header.length);
                parse_objects(data, file.objects_);
            } else if (header.name == "TEXTURES" && header.length >= 8) {
                const auto head = read_range(in, header.data_offset, 8);
                const auto zoom = read_u32(head, 0);
                if (zoom < kAnlagenZoomLevels) {
                    file.block_offset_[zoom] = header.data_offset + 8;
                    file.block_size_[zoom] = header.length - 8;
                }
            }
        } catch (const FormatError& error) {
            throw FormatError(path.string() + ": " + header.name + ": " + error.what());
        }
        offset = header.data_offset + header.length;
    }
    if (file.palettes_.empty() || file.objects_.empty()) throw FormatError(path.string() + ": no palettes or objects");
    return file;
}

const AnlageInfo* AnlagenFile::find(std::uint32_t id) const {
    const auto it = objects_.find(id);
    return it == objects_.end() ? nullptr : &it->second;
}

const Palette& AnlagenFile::palette(std::uint32_t id) const {
    const auto it = palettes_.find(id);
    return it != palettes_.end() ? it->second : palettes_.begin()->second;
}

std::vector<std::uint8_t> AnlagenFile::read_sprite(int zoom, const SpriteInfo& sprite) const {
    if (zoom < 0 || zoom >= kAnlagenZoomLevels) throw FormatError("zoom level " + std::to_string(zoom));
    const auto level = static_cast<std::size_t>(zoom);
    if (static_cast<std::uint64_t>(sprite.offset) + sprite.size > block_size_[level]) {
        throw FormatError("sprite outside its TEXTURES block");
    }
    std::ifstream in(path_, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path_.string());
    return read_range(in, block_offset_[level] + sprite.offset, sprite.size);
}

RgbaImage AnlagenFile::decode(const AnlageInfo& object, int zoom, std::size_t index) const {
    const auto& sprites = object.sprites.at(static_cast<std::size_t>(zoom));
    const SpriteInfo& sprite = sprites.at(index);
    const auto data = read_sprite(zoom, sprite);
    return decode_sprite(sprite, data, palette_for(object));
}

RgbaImage AnlagenFile::decode(const GraphicSet& set, int zoom, std::size_t index, bool shadow) const {
    const auto& sprites = (shadow ? set.shadows : set.sprites).at(static_cast<std::size_t>(zoom));
    const SpriteInfo& sprite = sprites.at(index);
    const auto data = read_sprite(zoom, sprite);
    return decode_sprite(sprite, data, palette(set.palette));
}

}  // namespace a1503::assets
