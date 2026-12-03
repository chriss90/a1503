// SPDX-License-Identifier: GPL-3.0-or-later
#include "a1503/assets/figuren_file.hpp"

#include "a1503/assets/text_file.hpp"
#include "sprite_store.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace a1503::assets {

namespace {

using detail::Header;
using detail::read_header;
using detail::read_range;
using detail::zero_terminated;

FigureAnimation parse_animation(const Chunk& set) {
    FigureAnimation animation;
    if (set.data.size() < 16) return animation;
    animation.action = read_u16(set.data, 0);
    for (const auto& chunk : parse_chunks_lenient(set.data.subspan(16))) {
        if (chunk.name == "ANIM" && chunk.data.size() >= 6) {
            animation.frames = std::max<int>(1, read_u16(chunk.data, 2));
            animation.milliseconds = read_u16(chunk.data, 4);
        } else if (chunk.name == "GFXDATA") {
            animation.source = zero_terminated(chunk.data);
        } else if (chunk.name == "TEXTURES" && chunk.data.size() >= 8) {
            const auto zoom = read_u32(chunk.data, 0);
            const auto count = read_u32(chunk.data, 4);
            if (zoom >= kAnlagenZoomLevels) throw FormatError("sprite zoom level " + std::to_string(zoom));
            if (chunk.data.size() < 8 + static_cast<std::size_t>(count) * 36) throw FormatError("sprite records too short");
            for (std::uint32_t i = 0; i < count; ++i) {
                animation.sprites[zoom].push_back(parse_sprite_record(chunk.data.subspan(8 + i * 36, 36)));
            }
        }
    }
    return animation;
}

void parse_figures(Bytes data, std::map<std::uint32_t, FigureInfo>& figures) {
    for (const auto& entry : parse_chunks_lenient(data)) {
        if (entry.name != "ENTRY" || entry.data.size() < 8) continue;
        FigureInfo figure;
        figure.id = read_u32(entry.data, 4);
        Bytes amounts;  // of the materials, whichever chunk comes first
        for (const auto& chunk : parse_chunks_lenient(entry.data.subspan(8))) {
            if (chunk.name == "PATH") {
                figure.path = cp1252_to_utf8(zero_terminated(chunk.data));
            } else if (chunk.name == "HEAD" && chunk.data.size() >= 8) {
                const auto speed = std::bit_cast<float>(read_u32(chunk.data, 4));
                if (std::isfinite(speed) && speed > 0) figure.speed = speed;
            } else if (chunk.name == "LOGIC" && chunk.data.size() >= 20) {
                figure.hold_tons = chunk.data[17];
                figure.holds = chunk.data[19];
                if (chunk.data.size() >= 24) {
                    figure.upkeep = chunk.data[21];
                    figure.gold = read_u16(chunk.data, 22);
                }
                if (chunk.data.size() > 32) amounts = chunk.data.subspan(32);
            } else if (chunk.name == "WARE") {
                figure.ware = cp1252_to_utf8(zero_terminated(chunk.data));
            } else if (chunk.name == "FORSCHTYPE") {
                figure.research = cp1252_to_utf8(zero_terminated(chunk.data));
            } else if (chunk.name == "BAUWARE") {
                for (auto rest = chunk.data; !rest.empty();) {
                    const auto name = zero_terminated(rest);
                    if (!name.empty()) figure.materials.emplace_back(cp1252_to_utf8(name), 0);
                    rest = rest.subspan(std::min(rest.size(), name.size() + 1));
                }
            } else if (chunk.name == "COLORS") {
                std::map<std::uint32_t, Palette> palettes;
                detail::parse_palettes(chunk.data, palettes);
                for (auto& [index, palette] : palettes) figure.palettes.push_back(palette);
            } else if (chunk.name == "HAEUSER") {
                for (const auto& set : parse_chunks_lenient(chunk.data)) figure.animations.push_back(parse_animation(set));
            }
        }
        for (std::size_t i = 0; i < figure.materials.size() && i < amounts.size(); ++i) figure.materials[i].second = amounts[i];
        figures[figure.id] = std::move(figure);
    }
}

}  // namespace

const FigureAnimation* FigureInfo::animation(int action) const {
    for (const auto& a : animations) {
        if (a.action == action && !a.sprites[0].empty()) return &a;
    }
    for (const auto& a : animations) {
        if (!a.sprites[0].empty()) return &a;
    }
    return nullptr;
}

FigurenFile FigurenFile::open(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    in.seekg(0, std::ios::end);
    const auto file_size = static_cast<std::uint64_t>(in.tellg());

    FigurenFile file;
    file.path_ = path;
    Header root;
    if (!read_header(in, 0, file_size, root) || !root.name.starts_with("ANNO")) {
        throw FormatError(path.string() + ": no ANNO chunk (FigurenHeader.dat is only a part; use Figuren.dat)");
    }
    const std::uint64_t end = root.data_offset + root.length;
    for (std::uint64_t offset = root.data_offset;;) {
        Header header;
        if (!read_header(in, offset, end, header)) break;
        try {
            if (header.name == "FIGUREN") {
                parse_figures(read_range(in, header.data_offset, header.length), file.figures_);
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
    if (file.figures_.empty()) throw FormatError(path.string() + ": no figures");
    return file;
}

const FigureInfo* FigurenFile::find(std::uint32_t id) const {
    const auto it = figures_.find(id);
    return it == figures_.end() ? nullptr : &it->second;
}

float FigurenFile::relative_speed(std::uint32_t id, std::uint32_t of) const {
    const auto* figure = find(id);
    const auto* reference = find(of);
    return figure && reference && reference->speed > 0 ? figure->speed / reference->speed : 0;
}

std::vector<std::uint8_t> FigurenFile::read_sprite(int zoom, const SpriteInfo& sprite) const {
    if (zoom < 0 || zoom >= kAnlagenZoomLevels) throw FormatError("zoom level " + std::to_string(zoom));
    const auto level = static_cast<std::size_t>(zoom);
    if (static_cast<std::uint64_t>(sprite.offset) + sprite.size > block_size_[level]) {
        throw FormatError("sprite outside its TEXTURES block");
    }
    std::ifstream in(path_, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path_.string());
    return read_range(in, block_offset_[level] + sprite.offset, sprite.size);
}

RgbaImage FigurenFile::decode(const FigureInfo& figure, const FigureAnimation& animation, int zoom, std::size_t index,
                              std::optional<std::size_t> palette) const {
    if (zoom < 0 || zoom >= kAnlagenZoomLevels) throw FormatError("zoom level " + std::to_string(zoom));
    const auto& sprite = animation.sprites[static_cast<std::size_t>(zoom)].at(index);
    if (figure.palettes.empty()) throw FormatError("figure " + std::to_string(figure.id) + " has no palette");
    const auto data = read_sprite(zoom, sprite);
    const std::size_t which = palette.value_or(static_cast<std::size_t>(sprite.palette_slot));
    return decode_sprite(sprite, data, figure.palettes[which < figure.palettes.size() ? which : 0]);
}

}  // namespace a1503::assets
