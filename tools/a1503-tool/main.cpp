// SPDX-License-Identifier: GPL-3.0-or-later
// a1503-tool: inspects and converts the files of Anno 1503.
//   a1503-tool chunks FILE [DEPTH]           the chunk tree of any binary file
//   a1503-tool textures FILE.tex             the palettes and textures of a .tex file
//   a1503-tool export FILE.tex INDEX OUT.png one texture as PNG (needs zlib)
//   a1503-tool prices BGruppen.dat         base prices, climate bonuses and raw PreisLevel values
//   a1503-tool text Texte.dat SECTION        the lines of a section of a text file
//   a1503-tool island FILE.scp [OUT.png] [TILE]  an island's size and terrain, optionally as picture
//   a1503-tool anlage Anlagen.dat ID [OUT.png] [ZOOM]  an object of Anlagen.dat, optionally its sprites
//   a1503-tool scenario FILE.sze               a scenario's world, islands, ships and soldiers
//   a1503-tool figure Figuren.dat ID [OUT.png] [ACTION] [ZOOM]  a figure, optionally an animation
//   a1503-tool font FILE.zei [OUT.png] [TEXT]   a font's metrics, optionally TEXT written with it
#include "scenario_diff.hpp"

#include "a1503/assets/ambient.hpp"
#include "a1503/assets/anlagen_file.hpp"
#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/chunk_file.hpp"
#include "a1503/assets/figuren_file.hpp"
#include "a1503/assets/font_file.hpp"
#include "a1503/assets/game.hpp"
#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/inc_file.hpp"
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/scenario_file.hpp"
#include "a1503/assets/sprite_overlap.hpp"
#include "a1503/assets/terrain.hpp"
#include "a1503/assets/text_file.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>

#ifdef A1503_HAVE_ZLIB
#include <zlib.h>
#endif

namespace fs = std::filesystem;
using namespace a1503::assets;

namespace {

int usage() {
    std::cerr << "a1503-tool " A1503_VERSION "\n"
                 "  a1503-tool chunks FILE [DEPTH]            chunk tree of a binary file\n"
                 "  a1503-tool textures FILE.tex              palettes and textures of a .tex file\n"
                 "  a1503-tool export FILE.tex INDEX OUT.png  one texture as PNG\n"
                 "  a1503-tool save FILE [--compact|--timeline] inspect a journal, compact it or list timed actions\n"
                 "  a1503-tool waterways FILE.scp|FILE.sze [--records]  inspect FLUESSE and island metadata\n"
                 "  a1503-tool ambient FILE.scp|FILE.sze [--routes]  inspect walkers, wildlife and whale routes\n"
                 "  a1503-tool deposits FILE_OR_FOLDER [--details|--sites] survey mining records and construction sites\n"
                 "  a1503-tool graphics Anlagen.dat [--modes]  survey animation modes and sprite formats\n"
                 "  a1503-tool sprite-overlap FILE ZOOM ID:SET:INDEX ID:SET:INDEX DX DY [OUT.png] [--bias N] [--signed] [--pixel X Y] [--histogram]\n"
                 "  a1503-tool sprite-channel FILE ID SET ZOOM INDEX depth|alpha [OUT.png] [--histogram] [--shadow]\n"
                 "  a1503-tool figure-channel FILE ID ACTION ZOOM INDEX depth|alpha [OUT.png] [--histogram]\n"
                 "     Channel PNG options: --crop --normalize (depth only)\n"
                 "  a1503-tool prices BGruppen.dat            base prices, climate bonuses and PreisLevel values\n"
                 "  a1503-tool text Texte.dat SECTION         lines of a text section\n"
                 "  a1503-tool island FILE.scp [OUT.png] [TILE] [--mining|--water]  terrain PNG with optional markers\n"
                 "  a1503-tool anlage Anlagen.dat ID [OUT.png] [ZOOM]  object info, optionally its sprites as PNG\n"
                 "  a1503-tool scenario FILE.sze               world size, islands, ships and soldiers\n"
                 "  a1503-tool scenario-diff BEFORE.sze AFTER.sze [--city PLAYER CITY]  compare player and city records\n"
                 "  a1503-tool figure Figuren.dat ID [OUT.png] [ACTION] [ZOOM]  figure info, optionally an animation as PNG\n"
                 "  a1503-tool font FILE.zei [OUT.png] [TEXT]  font metrics, optionally TEXT (UTF-8) as PNG\n";
    return 2;
}

int cmd_save(const fs::path& file, std::string_view mode) {
    const auto data = read_file(file);
    std::string scenario;
    EconomyRules rules{};
    const auto actions = parse_savegame(std::string_view(reinterpret_cast<const char*>(data.data()), data.size()), scenario, &rules);
    if (mode == "--compact") {
        std::cout << format_savegame(scenario, compact_savegame(actions), rules);
        return std::cout ? 0 : 1;
    }
    if (mode == "--timeline") {
        std::istringstream journal(format_savegame(scenario, actions, rules));
        std::string line;
        std::getline(journal, line);  // version
        std::getline(journal, line);  // scenario
        std::int64_t elapsed = 0;
        for (const auto& action : actions) {
            std::getline(journal, line);
            if (action.kind == Action::Kind::Wait) {
                if (action.seconds > 0) std::cout << elapsed << "–" << elapsed + action.seconds << " s  " << line << '\n';
                elapsed += action.seconds;
            } else {
                std::cout << elapsed << " s  " << line << '\n';
            }
        }
        return std::cout ? 0 : 1;
    }
    const auto seconds = savegame_seconds(actions);
    const auto waits = std::ranges::count(actions, Action::Kind::Wait, &Action::kind);
    std::cout << "Version " << static_cast<int>(rules) << '\n'
              << "Scenario " << scenario << '\n'
              << "Game time " << seconds << " s\n"
              << "Actions " << actions.size() << " (" << waits << (waits == 1 ? " wait)\n" : " waits)\n")
              << "Compacted actions " << compact_savegame(actions).size() << '\n';
    return 0;
}

const char* animation_policy_name(BuildingAnimation policy) {
    switch (policy) {
    case BuildingAnimation::Always: return "always";
    case BuildingAnimation::Machinery: return "machinery";
    case BuildingAnimation::WorkOverlay: return "work overlay";
    case BuildingAnimation::CrewFlag: return "crew flag";
    }
    return "";
}

int cmd_graphics(const fs::path& file, bool modes) {
    const auto data = AnlagenFile::open(file);
    std::map<std::tuple<int, int, bool>, std::size_t> sets;
    std::map<std::string, std::array<std::size_t, 2>> formats;
    std::map<int, std::size_t> frame_timings;
    std::array<std::size_t, kAnlagenZoomLevels> sprite_totals{}, shadow_totals{};
    std::size_t missing_palettes = 0;
    std::map<BuildingAnimation, std::size_t> policies;
    for (const auto& [id, object] : data.objects()) {
        for (std::size_t i = 0; i < object.sets.size(); ++i) {
            const auto& set = object.sets[i];
            const auto policy = building_animation(set, object.production_seconds > 0 &&
                                                                         !object.ware.empty() && object.ware != "UNUSED");
            if (set.animated()) ++policies[policy];
            if (modes && set.anim_mode != 0) {
                std::cout << "Object " << id << "  set " << i << "  raw ANIM " << set.anim_mode << "  "
                          << animation_policy_name(policy) << "  " << set.title << '\n';
            }
            ++sets[{set.type, set.anim_mode, set.animated()}];
            if (set.animated()) ++frame_timings[set.frame_ms];
            if (!data.palettes().contains(set.palette)) ++missing_palettes;
            for (std::size_t zoom = 0; zoom < sprite_totals.size(); ++zoom) {
                const auto& sprites = set.sprites[zoom];
                const auto& shadows = set.shadows[zoom];
                sprite_totals[zoom] += sprites.size();
                shadow_totals[zoom] += shadows.size();
                for (const auto& sprite : sprites) ++formats[sprite.format][0];
                for (const auto& shadow : shadows) ++formats[shadow.format][1];
            }
        }
    }
    std::cout << data.objects().size() << " objects\n";
    for (const auto& [key, count] : sets) {
        const auto [type, mode, animated] = key;
        std::cout << "Set type " << type << "  ANIM mode " << mode << "  "
                  << (animated ? "animated" : "static or growth") << "  " << count << '\n';
    }
    for (const auto& [policy, count] : policies) {
        std::cout << animation_policy_name(policy) << "  " << count << " animated sets\n";
    }
    for (const auto& [ms, count] : frame_timings) {
        std::cout << ms << " ms/frame  " << count << " animated sets\n";
    }
    for (std::size_t zoom = 0; zoom < sprite_totals.size(); ++zoom) {
        std::cout << "Zoom " << zoom << "  " << sprite_totals[zoom] << " sprites  " << shadow_totals[zoom] << " shadows\n";
    }
    std::cout << "Sets with missing palette " << missing_palettes << '\n';
    for (const auto& [format, counts] : formats) {
        std::cout << format << "  " << counts[0] << " sprites  " << counts[1] << " shadows\n";
    }
    return 0;
}

int cmd_prices(const fs::path& file) {
    const auto data = load_bgruppen(file);
    for (const auto& [ware, base] : data.prices) {
        std::cout << ware << "  Preis=" << base;
        if (const auto bonus = data.retail_bonuses.find(ware); bonus != data.retail_bonuses.end()) {
            for (std::size_t i = 0; i < bonus->second.size(); ++i) {
                if (bonus->second[i] != 0) std::cout << "  " << climate_name(static_cast<int>(i)) << "=" << bonus->second[i];
            }
        }
        if (const auto levels = data.retail_price_levels.find(ware); levels != data.retail_price_levels.end()) {
            const auto& [low, middle, high] = levels->second;
            std::cout << "  PreisLevel=" << low << "," << middle << "," << high;
        }
        std::cout << '\n';
    }
    return 0;
}

// Chunks that start with 8 bytes of their own before their children.
bool has_id_prefix(const std::string& name) { return name == "COLOR" || name == "TEXTURE"; }

void print_tree(const std::vector<Chunk>& chunks, int depth, int max_depth) {
    std::map<std::string, int> repeats;
    for (const auto& chunk : chunks) {
        if (++repeats[chunk.name] > 3) continue;  // long lists: the first three of each name
        std::printf("%*s%-12s %10zu bytes  @0x%zx\n", depth * 2, "", chunk.name.c_str(), chunk.data.size(), chunk.offset);
        if (depth + 1 >= max_depth) continue;
        const std::size_t skip = has_id_prefix(chunk.name) ? 8 : 0;
        if (chunk.data.size() > skip && starts_with_chunk(chunk.data.subspan(skip))) {
            try {
                print_tree(children(chunk, skip), depth + 1, max_depth);
            } catch (const FormatError&) {
                std::printf("%*s(data)\n", (depth + 1) * 2, "");
            }
        }
    }
    for (const auto& [name, count] : repeats) {
        if (count > 3) std::printf("%*s... %d chunks %s in all\n", depth * 2, "", count, name.c_str());
    }
}

#ifdef A1503_HAVE_ZLIB
void put_u32(std::string& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) out += static_cast<char>((v >> shift) & 0xFF);
}

void png_chunk(std::ofstream& out, const char* type, const std::string& data) {
    std::string bytes;
    put_u32(bytes, static_cast<std::uint32_t>(data.size()));
    bytes += type;
    bytes += data;
    const auto crc = crc32(crc32(0, nullptr, 0), reinterpret_cast<const Bytef*>(bytes.data() + 4), static_cast<uInt>(bytes.size() - 4));
    put_u32(bytes, static_cast<std::uint32_t>(crc));
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

bool write_png(const fs::path& path, const RgbaImage& image) {
    std::string raw;
    const auto w = static_cast<std::size_t>(image.width);
    raw.reserve((w * 4 + 1) * static_cast<std::size_t>(image.height));
    for (int y = 0; y < image.height; ++y) {
        raw += '\0';
        raw.append(reinterpret_cast<const char*>(image.pixels.data() + static_cast<std::size_t>(y) * w), w * 4);
    }
    uLongf packed_size = compressBound(static_cast<uLong>(raw.size()));
    std::string packed(packed_size, '\0');
    if (compress2(reinterpret_cast<Bytef*>(packed.data()), &packed_size, reinterpret_cast<const Bytef*>(raw.data()),
                  static_cast<uLong>(raw.size()), 9) != Z_OK) {
        return false;
    }
    packed.resize(packed_size);

    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write("\x89PNG\r\n\x1a\n", 8);
    std::string ihdr;
    put_u32(ihdr, static_cast<std::uint32_t>(image.width));
    put_u32(ihdr, static_cast<std::uint32_t>(image.height));
    ihdr += std::string("\x08\x06\x00\x00\x00", 5);  // 8 bit, RGBA
    png_chunk(out, "IHDR", ihdr);
    png_chunk(out, "IDAT", packed);
    png_chunk(out, "IEND", "");
    return static_cast<bool>(out);
}
#endif

template <typename Number>
Number channel_number(std::string_view value, const char* field) {
    Number result{};
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) throw FormatError(std::string("invalid ") + field);
    return result;
}

struct ChannelOptions {
    SpriteChannel channel;
    fs::path output;
    bool shadow = false;
    bool histogram = false;
    bool crop = false;
    bool normalize = false;
};

ChannelOptions channel_options(int argc, char* argv[], bool figure) {
    ChannelOptions options{};
    const std::string_view name = argv[7];
    if (name == "depth") options.channel = SpriteChannel::Depth;
    else if (name == "alpha") options.channel = SpriteChannel::Alpha;
    else throw FormatError("channel must be depth or alpha");
    for (int i = 8; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--histogram" && !options.histogram) options.histogram = true;
        else if (arg == "--shadow" && !figure && !options.shadow) options.shadow = true;
        else if (arg == "--crop" && !options.crop) options.crop = true;
        else if (arg == "--normalize" && !options.normalize) options.normalize = true;
        else if (options.output.empty() && !arg.starts_with("--")) options.output = argv[i];
        else throw FormatError("invalid or duplicate channel option");
    }
    if ((options.crop || options.normalize) && options.output.empty()) throw FormatError("PNG options need an output file");
    if (options.normalize && options.channel != SpriteChannel::Depth) throw FormatError("only depth can be normalized");
    return options;
}

int output_channel(const SpriteInfo& sprite, Bytes bytes, const ChannelOptions& options) {
    auto image = decode_sprite_channel(sprite, bytes, options.channel);
    std::array<std::size_t, 256> histogram{};
    int left = image.width, top = image.height, right = 0, bottom = 0;
    std::size_t visible = 0;
    for (int y = 0; y < image.height; ++y) {
        const auto row = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width);
        for (int x = 0; x < image.width; ++x) {
            const auto& pixel = image.pixels[row + static_cast<std::size_t>(x)];
            if (options.channel == SpriteChannel::Depth && pixel.a == 0) continue;
            ++histogram[pixel.r];
            if (options.channel == SpriteChannel::Alpha && pixel.r == 0) continue;
            ++visible;
            left = std::min(left, x);
            right = std::max(right, x + 1);
            top = std::min(top, y);
            bottom = std::max(bottom, y + 1);
        }
    }
    const auto distinct = std::ranges::count_if(histogram, [](auto count) { return count > 0; });
    std::cout << sprite.format << " " << image.width << "x" << image.height
              << "  hot point " << sprite.hot_x << "," << sprite.hot_y << '\n'
              << (options.channel == SpriteChannel::Depth ? "Depth" : "Alpha")
              << "  " << visible << "/" << image.pixels.size() << " covered pixels, " << distinct << " values";
    int low = 0, high = 0;
    if (distinct > 0) {
        const auto first = std::ranges::find_if(histogram, [](auto n) { return n > 0; });
        const auto last = std::find_if(histogram.rbegin(), histogram.rend(), [](auto n) { return n > 0; });
        low = static_cast<int>(first - histogram.begin());
        high = static_cast<int>(histogram.rend() - last - 1);
        std::cout << " (" << low << ".." << high << ")";
    }
    std::cout << '\n';
    if (visible > 0) std::cout << "Coverage bounds " << left << "," << top << " + " << right - left << "x" << bottom - top << '\n';
    if (options.histogram) {
        for (std::size_t i = 0; i < histogram.size(); ++i) {
            if (histogram[i] > 0) std::cout << i << "  " << histogram[i] << '\n';
        }
    }
    if (options.output.empty()) return 0;
#ifdef A1503_HAVE_ZLIB
    if (options.normalize && high > low) {
        for (auto& pixel : image.pixels) {
            if (pixel.a == 0) continue;
            const auto value = static_cast<std::uint8_t>(255 * (static_cast<int>(pixel.r) - low) / (high - low));
            pixel.r = pixel.g = pixel.b = value;
        }
    }
    if (options.crop && visible > 0) {
        RgbaImage crop;
        crop.width = right - left;
        crop.height = bottom - top;
        crop.pixels.reserve(static_cast<std::size_t>(crop.width) * static_cast<std::size_t>(crop.height));
        for (int y = top; y < bottom; ++y) {
            const auto first = image.pixels.begin() + static_cast<std::ptrdiff_t>(y) * image.width + left;
            crop.pixels.insert(crop.pixels.end(), first, first + crop.width);
        }
        image = std::move(crop);
        std::cout << "Cropped hot point " << sprite.hot_x - left << "," << sprite.hot_y - top << '\n';
    }
    if (image.width <= 0 || image.height <= 0) throw FormatError("sprite has no image area");
    if (!write_png(options.output, image)) throw FormatError("cannot write channel image");
    std::cout << options.output.string() << '\n';
    return 0;
#else
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

int cmd_channel(int argc, char* argv[], bool figure) {
    const auto options = channel_options(argc, argv, figure);
    const auto id = channel_number<std::uint32_t>(argv[3], "object ID");
    const auto zoom = channel_number<unsigned>(argv[5], "zoom");
    const auto index = channel_number<std::size_t>(argv[6], "sprite index");
    if (zoom >= kAnlagenZoomLevels) throw FormatError("zoom must be 0, 1 or 2");
    const auto from_sprites = [&](const auto& file, const auto& sprites) {
        if (index >= sprites.size()) throw FormatError("sprite index out of range");
        return output_channel(sprites[index], file.read_sprite(static_cast<int>(zoom), sprites[index]), options);
    };
    if (figure) {
        const auto action = channel_number<int>(argv[4], "action");
        const auto file = FigurenFile::open(argv[2]);
        const auto* object = file.find(id);
        if (!object) throw FormatError("figure not found");
        const auto found = std::ranges::find(object->animations, action, &FigureAnimation::action);
        if (found == object->animations.end()) throw FormatError("figure action not found");
        return from_sprites(file, found->sprites[zoom]);
    }
    const auto set_index = channel_number<std::size_t>(argv[4], "graphic set");
    const auto file = AnlagenFile::open(argv[2]);
    const auto* object = file.find(id);
    if (!object || set_index >= object->sets.size()) throw FormatError("object or graphic set not found");
    const auto& set = object->sets[set_index];
    return from_sprites(file, (options.shadow ? set.shadows : set.sprites)[zoom]);
}

int cmd_sprite_overlap(int argc, char* argv[]) {
    const auto zoom = channel_number<unsigned>(argv[3], "zoom");
    if (zoom >= kAnlagenZoomLevels) throw FormatError("zoom must be 0, 1 or 2");
    const auto dx = channel_number<int>(argv[6], "x offset"), dy = channel_number<int>(argv[7], "y offset");
    fs::path output;
    SpriteOverlapOptions options{.dx = dx, .dy = dy};
    std::optional<int> bias;
    bool histogram = false;
    for (int i = 8; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--bias" && !bias && i + 1 < argc) bias = channel_number<int>(argv[++i], "depth bias");
        else if (argument == "--signed" && !options.signed_depth) options.signed_depth = true;
        else if (argument == "--pixel" && !options.pixel && i + 2 < argc) {
            const auto x = channel_number<int>(argv[++i], "pixel x");
            const auto y = channel_number<int>(argv[++i], "pixel y");
            options.pixel = std::pair{x, y};
        } else if (argument == "--histogram" && !histogram) histogram = true;
        else if (output.empty() && !argument.starts_with("--")) output = argv[i];
        else throw FormatError("invalid or duplicate overlap option");
    }

    const auto file = AnlagenFile::open(argv[2]);
    const auto load = [&](std::string_view token) {
        const auto first = token.find(':');
        const auto second = first == std::string_view::npos ? first : token.find(':', first + 1);
        if (second == std::string_view::npos) throw FormatError("sprite must be ID:SET:INDEX");
        const auto id = channel_number<std::uint32_t>(token.substr(0, first), "object ID");
        const auto set_index = channel_number<std::size_t>(token.substr(first + 1, second - first - 1), "graphic set");
        const auto index = channel_number<std::size_t>(token.substr(second + 1), "sprite index");
        const auto* object = file.find(id);
        if (!object || set_index >= object->sets.size()) throw FormatError("object or graphic set not found");
        const auto& set = object->sets[set_index];
        const auto& sprites = set.sprites[zoom];
        if (index >= sprites.size()) throw FormatError("sprite index out of range");
        const auto& sprite = sprites[index];
        const auto bytes = file.read_sprite(static_cast<int>(zoom), sprite);
        OverlapSprite result{decode_sprite(sprite, bytes, file.palette(set.palette)), {}, sprite.hot_x, sprite.hot_y};
        if (sprite.bytes_per_pixel == 2 && !sprite.shadow) result.depth = decode_sprite_channel(sprite, bytes, SpriteChannel::Depth);
        std::cout << token << " " << object->title << " " << sprite.format << " " << sprite.width << "x" << sprite.height
                  << " hot " << sprite.hot_x << "," << sprite.hot_y << (result.depth ? " with depth\n" : " no depth\n");
        return result;
    };
    const auto a = load(argv[4]);
    const auto b = load(argv[5]);
    options.bias = bias.value_or(0);
    options.render = !output.empty();
    const auto overlap = compare_sprite_depth(a, b, options);
    const auto& n = overlap.stats;
    std::cout << "Panel " << overlap.width << "x" << overlap.height << " at " << overlap.left << "," << overlap.top
              << " relative to A\nB offset " << dx << "," << dy << "  depth bias on B " << options.bias << '\n'
              << "Depth interpretation: " << (options.signed_depth ? "signed byte" : "unsigned byte") << '\n'
              << "Coverage: A only " << n.only_a << ", B only " << n.only_b << ", neither " << n.neither << '\n'
              << "Both: A lower " << n.a_lower << ", B lower " << n.b_lower << ", equal " << n.tied
              << ", missing depth " << n.missing_depth << ", partially transparent " << n.partially_transparent << '\n'
              << "Pixels changed from painter: low in front " << n.low_changes << ", high in front " << n.high_changes << '\n';
    if (overlap.probe) {
        std::cout << "Pixel " << options.pixel->first << "," << options.pixel->second << " relative to A\n";
        for (std::size_t i = 0; i < overlap.probe->size(); ++i) {
            const auto& pixel = (*overlap.probe)[i];
            const auto [r, g, blue, alpha] = pixel.colour;
            std::cout << (i == 0 ? "  A" : "  B") << " RGBA " << static_cast<int>(r) << "," << static_cast<int>(g)
                      << "," << static_cast<int>(blue) << "," << static_cast<int>(alpha)
                      << "  raw Z " << (pixel.raw_depth ? std::to_string(*pixel.raw_depth) : "-")
                      << "  compared Z " << (pixel.compared_depth ? std::to_string(*pixel.compared_depth) : "-") << '\n';
        }
    }
    if (histogram) {
        std::cout << "Raw depth B - A | pixels\n";
        for (std::size_t bin = 0; bin < n.raw_depth_delta.size(); ++bin) {
            if (n.raw_depth_delta[bin]) std::cout << static_cast<int>(bin) - 255 << "  " << n.raw_depth_delta[bin] << '\n';
        }
    }
    if (output.empty()) return std::cout ? 0 : 1;
#ifdef A1503_HAVE_ZLIB
    if (!write_png(output, overlap.sheet)) throw FormatError("cannot write overlap image");
    std::cout << "Top row: painter (B in front), low in front. Bottom row: high in front, comparison mask.\n"
              << "Mask: green A only, lavender B only, red A lower, blue B lower, gold equal, grey missing depth.\n"
              << output.string() << '\n';
    return std::cout ? 0 : 1;
#else
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

int cmd_chunks(const fs::path& file, int depth) {
    const auto bytes = read_file(file);
    print_tree(parse_chunks(bytes), 0, depth);
    return 0;
}

int cmd_textures(const fs::path& file) {
    const auto gfx = GfxFile::load(file);
    std::map<std::uint32_t, std::string> names;
    auto inc = file;
    inc.replace_extension(".inc");
    if (fs::exists(inc)) {
        for (const auto& entry : load_inc(inc)) names[entry.texture_id] = entry.name;
    }
    std::printf("%zu palettes, %zu textures\n", gfx.palettes().size(), gfx.textures().size());
    int failed = 0;
    for (std::size_t i = 0; i < gfx.textures().size(); ++i) {
        const auto& t = gfx.textures()[i];
        std::string status = "ok";
        try {
            gfx.decode(i);
        } catch (const FormatError& error) {
            status = error.what();
            ++failed;
        }
        const auto name = names.find(t.id);
        std::printf("%4zu  id %4u  %4ux%-4u  %-7s  palette %2u  hot %4d,%-4d  %-24s %s\n", i, t.id, t.header.width,
                    t.header.height, t.header.format_name.c_str(), t.header.palette, t.header.hot_x, t.header.hot_y,
                    name != names.end() ? name->second.c_str() : "", status.c_str());
    }
    return failed ? 1 : 0;
}

int cmd_export(const fs::path& file, std::size_t index, const fs::path& out) {
#ifdef A1503_HAVE_ZLIB
    const auto gfx = GfxFile::load(file);
    if (index >= gfx.textures().size()) {
        std::cerr << "texture " << index << " does not exist (" << gfx.textures().size() << " textures)\n";
        return 1;
    }
    if (!write_png(out, gfx.decode_rgba(index))) {
        std::cerr << "cannot write " << out << "\n";
        return 1;
    }
    std::cout << out.string() << "\n";
    return 0;
#else
    (void)file; (void)index; (void)out;
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

int cmd_text(const fs::path& file, const std::string& section) {
    const auto texts = TextFile::load(file);
    const auto* lines = texts.section(section);
    if (!lines) {
        std::cerr << "no section [" << section << "]\n";
        return 1;
    }
    for (const auto& line : *lines) std::cout << line << "\n";
    return 0;
}

// The game folder above a file of it: the first parent with Textures/Felder.tex.
fs::path game_folder_of(const fs::path& file) {
    for (auto dir = fs::absolute(file).parent_path(); !dir.empty(); dir = dir.parent_path()) {
        if (fs::exists(dir / "Textures" / "Felder.tex")) return dir;
        if (dir == dir.parent_path()) break;
    }
    return {};
}

void print_waterways(const Island& island, bool records) {
    std::map<std::uint16_t, std::array<std::size_t, 4>> orientations;
    int lower = 255, upper = 0;
    for (const auto& entry : island.waterways) {
        ++orientations[entry.id][static_cast<std::size_t>(entry.rotation & 3)];
        lower = std::min(lower, entry.height);
        upper = std::max(upper, entry.height);
    }
    const auto river = std::ranges::count_if(island.waterways, [](const auto& b) { return waterway_kind(b.id) == WaterwayKind::River; });
    const auto surf = std::ranges::count_if(island.waterways, [](const auto& b) { return waterway_kind(b.id) == WaterwayKind::Surf; });
    std::cout << "  FLUESSE " << island.waterways.size() << "  river " << river << "  surf " << surf;
    if (!island.waterways.empty()) std::cout << "  HEIGHT " << lower << ".." << upper;
    if (island.invalid_waterway_blocks) std::cout << "  damaged blocks " << island.invalid_waterway_blocks;
    std::cout << '\n';
    for (const auto& [id, turns] : orientations) {
        std::cout << "    #" << id << "  rotations " << turns[0] << "/" << turns[1] << "/" << turns[2] << "/" << turns[3] << '\n';
    }
    if (island.has_crop_records) {
        std::cout << "  ANBAU";
        for (const auto& crop : island.crop_records) std::cout << " " << crop;
        std::cout << '\n';
        if (records) {
            std::cout << "  Special crops (" << climate_name(island.climate) << "):";
            bool any = false;
            for (const auto& crop : special_crops()) {
                if (const int percent = crop_suitability(island, crop); percent > 0) {
                    std::cout << (any ? ", " : " ") << crop.label << " " << percent << "%";
                    any = true;
                }
            }
            if (!any) std::cout << " none";
            std::cout << '\n';
        }
    }
    if (island.discover_raw) {
        const auto value = *island.discover_raw;
        std::cout << "  DISCOVER " << value << "  set bits " << std::popcount(value);
        if (records) {
            std::cout << "  discovered by players";
            bool any = false;
            for (int player = 0; player < 16; ++player) {
                if (!island.discovered_by(player)) continue;
                std::cout << (any ? "," : " ") << player;
                any = true;
            }
            if (!any) std::cout << " none";
            if (value >> 16) std::cout << "  upper word " << (value >> 16);
        }
        std::cout << '\n';
    }
    if (island.warehouse_id_raw) std::cout << "  KONTORID " << *island.warehouse_id_raw << '\n';
    if (records) {
        for (const auto& b : island.waterways) {
            std::cout << "    #" << b.id << "  " << b.x << "," << b.y << "  turn " << b.rotation
                      << "  height " << b.height << "  counter " << b.counter << '\n';
        }
    }
}

int cmd_waterways(const fs::path& path, bool records) {
    const auto print = [&](const Island& island) {
        std::cout << "Island " << island.number << " (" << island.x << "," << island.y << ") " << climate_name(island.climate) << '\n';
        print_waterways(island, records);
    };
    if (path.extension() == ".scp") print(load_island(path));
    else if (path.extension() == ".sze") {
        const auto scenario = load_scenario(path);
        std::vector<int> max_warehouse(scenario.islands.size());
        for (const auto& city : scenario.cities) {
            if (city.island < 0 || static_cast<std::size_t>(city.island) >= max_warehouse.size()) continue;
            auto& highest = max_warehouse[static_cast<std::size_t>(city.island)];
            for (const auto& b : city.buildings) highest = std::max(highest, b.warehouse);
        }
        for (std::size_t index = 0; index < scenario.islands.size(); ++index) {
            const auto& island = scenario.islands[index];
            print(island);
            if (island.warehouse_id_raw && max_warehouse[index] > 0) {
                std::cout << "  highest city building KONTID " << max_warehouse[index] << '\n';
            }
        }
    } else throw FormatError("waterways expects an .scp or .sze file");
    return std::cout ? 0 : 1;
}

int cmd_ambient(const fs::path& path, bool routes) {
    const auto folder = game_folder_of(path);
    if (folder.empty()) throw FormatError("game data folder not found above input file");
    const auto buildings = AnlagenFile::open(folder / "Anlagen.dat");
    const auto addon_path = folder / "Anlagen.addon";
    std::optional<AnlagenFile> addon;
    if (fs::exists(addon_path)) addon = AnlagenFile::open(addon_path);
    const ObjectLookup lookup = [&](std::uint16_t id) {
        const auto* object = buildings.find(id);
        return object || !addon ? object : addon->find(id);
    };
    const auto survey = [&](const Island& island, std::span<const City> cities, int index) {
        const auto actors = plan_ambient(island, lookup, cities, index);
        std::map<AmbientKind, std::size_t> counts;
        std::size_t alternate = 0;
        for (const auto& actor : actors) {
            ++counts[actor.kind];
            alternate += actor.alternate_routes.size();
        }
        std::cout << "Island " << island.number << " (" << island.x << "," << island.y << ")  "
                  << climate_name(island.climate) << "  HIRSCH " << island.wildlife.size() << "  WHALE " << island.whales.size();
        for (const auto& [kind, count] : counts) std::cout << "  " << ambient_kind_name(kind) << " " << count;
        std::cout << "  alternate routes " << alternate << '\n';
        if (!island.whales.empty()) {
            std::size_t blank = 0, missing = 0, moved_missing = 0;
            for (const auto& marker : island.whales) {
                for (const auto& offset : marker.offsets) {
                    const bool stationary = offset.dx == 0 && offset.dy == 0;
                    if (stationary) ++blank;
                    if (offset.reference == 0xffff) {
                        ++missing;
                        if (!stationary) ++moved_missing;
                    }
                }
            }
            std::cout << "  WHALE zero offsets " << blank << "  ref 65535 " << missing
                      << " (nonzero offsets " << moved_missing << ")\n";
        }
        if (routes) {
            const auto print = [](const std::vector<AmbientTile>& tiles) {
                std::cout << "    " << tiles.size() << " fields";
                for (const auto& tile : tiles) std::cout << "  " << tile.x << "," << tile.y << "@" << tile.height;
                std::cout << '\n';
            };
            for (const auto& actor : actors) {
                std::cout << "  " << ambient_kind_name(actor.kind) << "  figure " << actor.figure
                          << "  " << actor.step_ms << " ms/step";
                if (actor.marker_index) std::cout << "  marker " << *actor.marker_index;
                std::cout << '\n';
                if (actor.kind == AmbientKind::Whale && actor.marker_index) {
                    const auto& source = island.whales[*actor.marker_index];
                    std::cout << "    WHALE origin " << source.x << "," << source.y;
                    for (const auto& offset : source.offsets) {
                        std::cout << "  (" << offset.dx << "," << offset.dy << " ref " << offset.reference << ")";
                    }
                    std::cout << '\n';
                } else if (actor.kind == AmbientKind::Wildlife && actor.marker_index) {
                    const auto& source = island.wildlife[*actor.marker_index];
                    std::cout << "    HIRSCH origin " << source.x << "," << source.y
                              << "  words " << source.third_word << "," << source.fourth_word << '\n';
                }
                print(actor.route);
                for (const auto& alternate_route : actor.alternate_routes) print(alternate_route);
            }
        }
    };
    if (path.extension() == ".scp") survey(load_island(path), {}, 0);
    else if (path.extension() == ".sze") {
        const auto scenario = load_scenario(path);
        for (std::size_t i = 0; i < scenario.islands.size(); ++i) {
            survey(scenario.islands[i], scenario.cities, static_cast<int>(i));
        }
    } else throw FormatError("ambient expects an .scp or .sze file");
    return 0;
}

const char* deposit_match_name(DepositMatch match) {
    switch (match) {
        case DepositMatch::NoSite: return "no site";
        case DepositMatch::TooFar: return "too far";
        case DepositMatch::Tie: return "equally near sites";
        case DepositMatch::SharedSite: return "shared site";
        case DepositMatch::Unmodelled: return "unmodelled";
        case DepositMatch::Linked: return "linked";
    }
    return "unknown";
}

int cmd_deposits(const fs::path& path, std::string_view mode) {
    using R = MountainResource;
    const auto& resources = kMountainResources;
    std::map<int, std::map<DepositMatch, std::size_t>> climates;
    std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint16_t>, std::size_t> values;
    std::size_t files = 0, sites = 0, linked = 0;
    std::map<std::uint16_t, std::array<std::size_t, 4>> existing_mines;
    std::map<int, std::map<MountainResource, std::size_t>> options;
    std::map<MountainResource, std::size_t> authored;
    const auto survey_island = [&](const fs::path& file, Island& island) {
        sites += island.mining_sites.size();
        std::set<std::pair<int, int>> linked_sites;
        const auto matches = survey_deposits(island);
        for (std::size_t i = 0; i < matches.size(); ++i) {
            const auto& match = matches[i];
            ++climates[island.climate][match.match];
            if (mode == "--details") {
                const auto& record = island.mining_occurrences[i];
                std::cout << file.string() << "  island " << island.number << " (" << island.x << "," << island.y << ")  "
                          << record.x << "," << record.y << "," << record.z << "  raw " << record.raw_value << "  "
                          << deposit_match_name(match.match);
                if (match.site && match.match != DepositMatch::Tie) {
                    const auto& site = island.mining_sites[*match.site];
                    std::cout << "  site " << site.x << "," << site.y << " rotation " << site.rotation << " distance " << match.distance;
                }
                std::cout << '\n';
            }
            if (match.match == DepositMatch::Linked) {
                const auto& site = island.mining_sites[*match.site];
                linked_sites.emplace(site.x, site.y);
            }
        }
        linked += linked_sites.size();
        std::map<MountainResource, std::set<std::tuple<int, int, int>>> original_sites;
        for (const auto& known : island.authored_mines) {
            const auto resource = mountain_resource(known.id);
            if (resource == R::Ore) continue;
            const auto& site = known.site;
            if (!original_sites[resource].emplace(site.x, site.y, site.rotation).second) continue;
            ++authored[resource];
            if (mode == "--sites") {
                std::cout << file.string() << "  island " << island.number << " (" << island.x << "," << island.y
                          << ")  site " << site.x << "," << site.y << " rotation " << site.rotation
                          << " | " << mountain_resource_name(resource) << " | scenario building\n";
            }
        }
        prepare_ore_reserves(island);
        for (const auto& site : island.mining_sites) {
            std::string names;
            for (const auto resource : resources) {
                if (mountain_resource_refusal(island, resource, site) != Refusal::None) continue;
                ++options[island.climate][resource];
                if (!names.empty()) names += ", ";
                names += mountain_resource_name(resource);
            }
            if (mode == "--sites") {
                std::cout << file.string() << "  island " << island.number << " (" << island.x << "," << island.y
                          << ")  site " << site.x << "," << site.y << " rotation " << site.rotation << " | " << names;
                if (const auto* reserve = ore_reserve_at(island, site.x, site.y)) {
                    std::cout << " | modelled shallow ore " << reserve->initial << " t";
                }
                std::cout << '\n';
            }
        }
        std::set<std::tuple<std::uint16_t, int, int>> seen;
        for (const auto& b : island.buildings) {
            const auto resource = mountain_resource(b.id);
            if (resource == R::None || !seen.emplace(b.id, b.x, b.y).second) continue;
            auto& counts = existing_mines[b.id];
            ++counts[0];
            const auto site = std::ranges::find_if(island.mining_sites, [&](const MiningSite& candidate) {
                return candidate.x == b.x && candidate.y == b.y && candidate.rotation == b.rotation;
            });
            if (site != island.mining_sites.end()) {
                ++counts[1];
                if (mountain_resource_refusal(island, resource, *site) == Refusal::None) ++counts[3];
            }
            if (linked_sites.contains({b.x, b.y})) ++counts[2];
        }
        for (const auto& occurrence : island.mining_occurrences) {
            ++values[{occurrence.raw_value, occurrence.raw_flags, occurrence.header_flags}];
        }
    };
    const auto visit = [&](const fs::path& file) {
        if (file.extension() == ".scp") {
            auto island = load_island(file);
            survey_island(file, island);
        } else if (file.extension() == ".sze") {
            for (auto& island : load_scenario(file).islands) survey_island(file, island);
        } else return;
        ++files;
    };
    if (fs::is_directory(path)) {
        std::vector<fs::path> paths;
        for (const auto& entry : fs::recursive_directory_iterator(path)) {
            if (entry.is_regular_file() && (entry.path().extension() == ".scp" || entry.path().extension() == ".sze")) {
                paths.push_back(entry.path());
            }
        }
        std::ranges::sort(paths);
        for (const auto& file : paths) visit(file);
    } else visit(path);
    if (!files) {
        std::cerr << "No .scp or .sze files found\n";
        return 1;
    }
    std::cout << files << " files, " << sites << " sites, " << linked << " modelled shallow reserves\n";
    for (const auto& [id, counts] : existing_mines) {
        std::cout << "Built mine " << id << "  total " << counts[0] << "  exact site " << counts[1]
                  << "  linked reserve " << counts[2] << "  suitable by model " << counts[3] << '\n';
    }
    for (const auto& [climate, counts] : climates) {
        std::cout << climate_name(climate);
        for (const auto& [match, count] : counts) std::cout << "  " << deposit_match_name(match) << ": " << count;
        std::cout << '\n';
    }
    for (const auto& [resource, count] : authored) {
        std::cout << "Scenario anchors for " << mountain_resource_name(resource) << ": " << count << '\n';
    }
    for (const auto& [climate, counts] : options) {
        std::cout << "Modelled sites in " << climate_name(climate);
        for (const auto& [resource, count] : counts) std::cout << "  " << mountain_resource_name(resource) << ": " << count;
        std::cout << '\n';
    }
    for (const auto& [key, count] : values) {
        const auto [value, flags, header] = key;
        std::printf("Raw value %u flags 0x%08x header 0x%04x: %zu records\n", value, flags, static_cast<unsigned>(header), count);
    }
    return 0;
}

#ifdef A1503_HAVE_ZLIB
void overlay_pixel(RgbaImage& image, int x, int y, Rgba color) {
    if (x >= 0 && y >= 0 && x < image.width && y < image.height) {
        image.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)] = color;
    }
}

void overlay_tile_marker(RgbaImage& image, int x, int y, int rotation, int size, Rgba color) {
    for (int d = -size; d <= size; ++d) {
        overlay_pixel(image, x + d, y - size, color);
        overlay_pixel(image, x + d, y + size, color);
        overlay_pixel(image, x - size, y + d, color);
        overlay_pixel(image, x + size, y + d, color);
    }
    const BridgeSpan direction{0, 0, rotation};
    for (int d = size; d <= size * 2; ++d) overlay_pixel(image, x + d * direction.dx(), y + d * direction.dy(), color);
}

void draw_mining_overlay(RgbaImage& image, Island& island, int tile) {
    prepare_ore_reserves(island);
    constexpr Rgba marker{255, 202, 90, 255}, linked{128, 255, 139, 255}, occurrence{99, 220, 248, 255},
                   authored{255, 134, 180, 255};
    const int size = std::clamp(tile / 3, 1, 10);
    for (const auto& entry : island.mining_occurrences) {
        const int x = static_cast<int>(entry.x * static_cast<float>(tile));
        const int y = static_cast<int>(entry.y * static_cast<float>(tile));
        for (int d = 0; d <= size; ++d) {
            overlay_pixel(image, x - d, y - size + d, occurrence);
            overlay_pixel(image, x + d, y - size + d, occurrence);
            overlay_pixel(image, x - d, y + size - d, occurrence);
            overlay_pixel(image, x + d, y + size - d, occurrence);
        }
    }
    const auto site_marker = [&](const MiningSite& site, Rgba color) {
        overlay_tile_marker(image, site.x * tile + tile / 2, site.y * tile + tile / 2, site.rotation, size, color);
    };
    for (const auto& site : island.mining_sites) {
        site_marker(site, ore_reserve_at(island, site.x, site.y) ? linked : marker);
    }
    for (const auto& mine : island.authored_mines) site_marker(mine.site, authored);
}
#endif

enum class IslandOverlay { None, Mining, Water };

int cmd_island(const fs::path& file, const char* out, int tile, [[maybe_unused]] IslandOverlay overlay) {
    auto island = load_island(file);
    std::map<std::uint16_t, int> textures;
    int sea = 0;
    int zero_gfx = 0;
    int invalid = 0;
    std::array<int, 4> rotations{};
    for (const auto gfx : island.gfx) {
        const auto cell = decode_gfx(gfx);
        if (!cell.valid) ++invalid;
        if (gfx == 0) ++zero_gfx;
        if ((gfx >> 8) == 0) {
            ++sea;
        } else {
            ++textures[cell.texture];
            if (cell.valid) ++rotations[static_cast<std::size_t>(cell.rotation)];
        }
    }
    int max_height = 0;
    for (const auto h : island.heights) max_height = std::max(max_height, static_cast<int>(h));
    std::printf("%s: %dx%d, %s, climate %s, %d open sea fields, %zu terrain textures, %d invalid cells, "
                "heights 0..%d, %zu objects, %zu buildings\n",
                file.filename().string().c_str(), island.width, island.height, island.format.c_str(), climate_name(island.climate),
                sea, textures.size(), invalid, max_height, island.objects.size(), island.buildings.size());
    print_waterways(island, false);
    constexpr std::array<unsigned, 6> elevations{0, 16, 32, 48, 64, 80};
    std::map<unsigned, std::size_t> heights;
    for (const auto height : island.heights) ++heights[height];
    std::printf("  GFXID zero: %d; sea texture with a subcell: %d\n", zero_gfx, sea - zero_gfx);
    std::printf("  valid non-sea texture rotations: 0=%d 1=%d 2=%d 3=%d\n",
                rotations[0], rotations[1], rotations[2], rotations[3]);
    std::printf("  reference height levels:");
    for (const auto level : elevations) {
        if (const auto count = heights.find(level); count != heights.end()) std::printf("  %u: %zu", level, count->second);
    }
    const auto land = std::ranges::count_if(island.heights, [](auto v) { return v >= BridgeSpan::deck_height; });
    std::printf("\n  %td fields at or above %d; %zu distinct height values\n", land, BridgeSpan::deck_height, heights.size());
    std::printf("  %zu mining sites, %zu occurrences (type 390)\n", island.mining_sites.size(), island.mining_occurrences.size());
    for (const auto& site : island.mining_sites) {
        std::printf("  site %3d,%-3d rotation %d\n", site.x, site.y, site.rotation);
    }
    const auto matches = survey_deposits(island);
    for (std::size_t i = 0; i < matches.size(); ++i) {
        const auto& occurrence = island.mining_occurrences[i];
        std::printf("  occurrence %.2f,%.2f,%.2f raw value %u flags 0x%08x header 0x%04x\n",
                    static_cast<double>(occurrence.x), static_cast<double>(occurrence.y), static_cast<double>(occurrence.z),
                    occurrence.raw_value, occurrence.raw_flags, static_cast<unsigned>(occurrence.header_flags));
        const auto& match = matches[i];
        std::printf("    %s", deposit_match_name(match.match));
        if (match.site && match.match != DepositMatch::Tie) {
            const auto& site = island.mining_sites[*match.site];
            std::printf(" | nearest site %d,%d at %.2f fields", site.x, site.y, match.distance);
        }
        std::printf("\n");
    }
    if (!island.wildlife.empty() || !island.whales.empty()) {
        std::printf("  %zu HIRSCH markers, %zu WHALE records\n", island.wildlife.size(), island.whales.size());
        for (const auto& whale : island.whales) {
            std::printf("  WHALE %.2f,%.2f raw z 0x%08x header 0x%04x", static_cast<double>(whale.x),
                        static_cast<double>(whale.y), whale.raw_z, static_cast<unsigned>(whale.header_flags));
            for (const auto& offset : whale.offsets) {
                std::printf("  (%+d,%+d ref %u word %u)", offset.dx, offset.dy, static_cast<unsigned>(offset.reference),
                            static_cast<unsigned>(offset.raw_word));
            }
            std::printf("\n");
        }
        std::map<std::pair<std::uint16_t, std::uint16_t>, std::size_t> marker_words;
        for (const auto& marker : island.wildlife) ++marker_words[{marker.third_word, marker.fourth_word}];
        for (const auto& [words, count] : marker_words) {
            std::printf("  HIRSCH words %u,%u: %zu records\n", static_cast<unsigned>(words.first),
                        static_cast<unsigned>(words.second), count);
        }
    }
    if (!island.fertility.empty()) {
        std::array<std::size_t, 11> levels{};
        for (int y = 0; y < island.height; ++y) {
            for (int x = 0; x < island.width; ++x) {
                if (island.height_at(x, y) >= BridgeSpan::deck_height) ++levels[static_cast<std::size_t>(island.fertility_at(x, y) / 10)];
            }
        }
        std::printf("  base fertility on land:");
        for (std::size_t i = 0; i < levels.size(); ++i) {
            if (levels[i]) std::printf("  %zu%%: %zu", i * 10, levels[i]);
        }
        std::printf("\n");
    }
    if (!out) return 0;
#ifdef A1503_HAVE_ZLIB
    const auto game = game_folder_of(file);
    if (game.empty()) {
        std::cerr << "Textures/Felder.tex not found above " << file << "\n";
        return 1;
    }
    const auto felder = GfxFile::load(game / "Textures" / "Felder.tex");
    auto image = render_top_down(island, felder, tile);
    if (overlay == IslandOverlay::Mining) draw_mining_overlay(image, island, tile);
    if (overlay == IslandOverlay::Water) {
        const int radius = std::clamp(tile / 3, 1, 8);
        for (const auto& b : island.waterways) {
            const int cx = b.x * tile + tile / 2, cy = b.y * tile + tile / 2;
            const auto kind = waterway_kind(b.id);
            const Rgba colour = kind == WaterwayKind::River ? Rgba{211, 170, 255, 255} :
                                kind == WaterwayKind::Surf ? Rgba{132, 224, 251, 255} : Rgba{185, 185, 185, 255};
            overlay_tile_marker(image, cx, cy, b.rotation, radius, colour);
        }
        std::cout << "FLUESSE overlay: violet rivers, blue surf, grey unknown records\n";
    }
    if (!write_png(out, image)) {
        std::cerr << "cannot write " << out << "\n";
        return 1;
    }
    if (overlay == IslandOverlay::Mining) {
        std::cout << "Mining overlay: gold sites, green linked reserves, cyan occurrences, pink scenario buildings\n";
    }
    std::cout << out << "\n";
    return 0;
#else
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

int cmd_anlage(const fs::path& file, std::uint32_t id, const char* out, int zoom) {
    const auto anlagen = AnlagenFile::open(file);
    const AnlageInfo* object = anlagen.find(id);
    if (!object) {
        std::cerr << "object " << id << " not found (" << anlagen.objects().size() << " objects)\n";
        return 1;
    }
    std::printf("%u \"%s\" ware %s, %dx%d fields, %zu graphic set(s)\n", object->id, object->title.c_str(),
                object->ware.c_str(), object->size_x, object->size_y, object->sets.size());
    for (const auto point : object->entrances) {
        std::printf("  entrance %.3f,%.3f\n", static_cast<double>(point.x), static_cast<double>(point.y));
    }
    for (const auto& exit : object->exits) {
        std::printf("  exit %d,%d toward %+d,%+d\n", exit.x, exit.y, exit.dx, exit.dy);
    }
    for (const auto& fire : object->fire_positions) {
        std::printf("  fire position %.3f,%.3f lift %.3f\n", static_cast<double>(fire.x),
                    static_cast<double>(fire.y), static_cast<double>(fire.lift));
    }
    for (std::size_t n = 0; n < object->sets.size(); ++n) {
        const auto& set = object->sets[n];
        std::printf("  set %zu \"%s\": type %d, palette %u%s, offset x %.2f y %.2f lift %.2f, %zu sprites", n,
                    set.title.c_str(), set.type, set.palette,
                    anlagen.palettes().count(set.palette) ? "" : " (missing, first palette used)",
                    static_cast<double>(set.offset_x), static_cast<double>(set.offset_y), static_cast<double>(set.lift),
                    set.sprites[0].size());
        if (set.frames > 1) std::printf(", %d frames x %d ms (mode %d)%s", set.frames, set.frame_ms, set.anim_mode,
                                        set.animated() ? ", animated" : set.type == kSetPlant ? ", growth stages" : "");
        if (!set.shadows[0].empty()) std::printf(", %zu shadows", set.shadows[0].size());
        std::printf("\n");
        for (const bool shadow : {false, true}) {
            const auto& sprites = (shadow ? set.shadows : set.sprites)[static_cast<std::size_t>(zoom)];
            for (std::size_t i = 0; i < sprites.size(); ++i) {
                const auto& s = sprites[i];
                std::printf("    zoom %d %s %2zu: %3dx%-3d %-10s hot %d,%d  %u bytes\n", zoom, shadow ? "shadow" : "sprite", i,
                            s.width, s.height, s.format.c_str(), s.hot_x, s.hot_y, s.size);
            }
        }
    }
    if (!out) return 0;
#ifdef A1503_HAVE_ZLIB
    // One row per set (and one per set's shadows), its sprites side by side, 4 pixels apart.
    struct Row {
        const GraphicSet* set;
        bool shadow;
    };
    std::vector<Row> rows;
    for (const auto& set : object->sets) {
        if (!set.sprites.at(static_cast<std::size_t>(zoom)).empty()) rows.push_back({&set, false});
        if (!set.shadows.at(static_cast<std::size_t>(zoom)).empty()) rows.push_back({&set, true});
    }
    if (rows.empty()) {
        std::cerr << "no sprites at zoom " << zoom << "\n";
        return 1;
    }
    RgbaImage sheet;
    std::vector<int> row_y;
    for (const auto& row : rows) {
        int width = 0;
        int height = 0;
        for (const auto& s : (row.shadow ? row.set->shadows : row.set->sprites)[static_cast<std::size_t>(zoom)]) {
            width += s.width + 4;
            height = std::max(height, s.height);
        }
        row_y.push_back(sheet.height);
        sheet.width = std::max(sheet.width, width);
        sheet.height += height + 4;
    }
    sheet.pixels.assign(static_cast<std::size_t>(sheet.width) * static_cast<std::size_t>(sheet.height), Rgba{});
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const auto& sprites = (rows[r].shadow ? rows[r].set->shadows : rows[r].set->sprites)[static_cast<std::size_t>(zoom)];
        int x0 = 0;
        for (std::size_t i = 0; i < sprites.size(); ++i) {
            auto image = anlagen.decode(*rows[r].set, zoom, i, rows[r].shadow);
            if (rows[r].shadow) {
                for (auto& p : image.pixels) p.a = p.a ? 110 : 0;
            }
            for (int y = 0; y < image.height; ++y) {
                for (int x = 0; x < image.width; ++x) {
                    sheet.pixels[static_cast<std::size_t>((row_y[r] + y) * sheet.width + x0 + x)] =
                        image.pixels[static_cast<std::size_t>(y * image.width + x)];
                }
            }
            x0 += image.width + 4;
        }
    }
    if (!write_png(out, sheet)) {
        std::cerr << "cannot write " << out << "\n";
        return 1;
    }
    std::cout << out << "\n";
    return 0;
#else
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

void print_crew(const std::vector<CrewMember>& crew, int indent) {
    for (const auto& member : crew) {
        std::printf("%*screw member %u, figure %u, third word %u\n", indent, "", member.number, member.figure,
                    member.third_word);
        print_crew(member.crew, indent + 2);
    }
}

int cmd_scenario(const fs::path& file) {
    const auto scenario = load_scenario(file);
    std::printf("%s: world %dx%d, %zu islands, %zu island links\n", file.filename().string().c_str(), scenario.width,
                scenario.height, scenario.islands.size(), scenario.links.size());
    for (const auto& i : scenario.islands) {
        std::printf("  island %2u at %4d,%-4d %3dx%-3d %-9s %6zu objects %5zu buildings %4zu mining sites %3zu occurrences %4zu wildlife %3zu whales %5zu FLUESSE\n",
                    i.number, i.x, i.y, i.width, i.height, climate_name(i.climate), i.objects.size(), i.buildings.size(),
                    i.mining_sites.size(), i.mining_occurrences.size(), i.wildlife.size(), i.whales.size(), i.waterways.size());
    }
    for (const auto& l : scenario.links) {
        std::printf("  link      at %4d,%-4d %3dx%-3d %s\n", l.x, l.y, l.width, l.height, l.path.c_str());
    }
    std::size_t ships = 0;
    for (const auto& u : scenario.units) {
        if (u.kind != UnitKind::Ship) continue;
        ++ships;
        int tons = 0;
        for (const auto& hold : u.cargo) tons += hold.tons;
        std::printf("  ship  figure %4u player %2d direction %2d at %7.1f,%-7.1f %d holds, %d t  %s\n", u.figure, u.player, u.direction,
                    static_cast<double>(u.x), static_cast<double>(u.y), u.holds, tons, u.name.c_str());
    }
    std::printf("  %zu ships, %zu soldiers\n", ships, scenario.units.size() - ships);
    for (const auto& p : scenario.players) {
        std::printf("  player %2d kind %2d %-10s colour %-9s %lld gold  %s%s%s\n", p.number, p.kind, p.people.c_str(),
                    p.colour >= 0 ? kPlayerColours[static_cast<std::size_t>(p.colour)].name : "(chosen)", static_cast<long long>(p.money), p.name.c_str(),
                    p.alias.empty() ? "" : "  alias ", p.alias.c_str());
        if (p.raw_colour) std::printf("         HEAD[76] = %u\n", static_cast<unsigned>(*p.raw_colour));
    }
    for (const auto& c : scenario.cities) {
        int fields = 0;
        for (const auto& b : c.territory) fields += std::popcount(b.mask);
        std::printf("  city %2d player %2d at %4d,%-4d on island %2d, %5d fields  %s\n", c.number, c.player, c.x, c.y,
                    c.island >= 0 ? static_cast<int>(scenario.islands[static_cast<std::size_t>(c.island)].number) : -1, fields,
                    c.name.c_str());
        const auto ware = [&](int id) {
            return static_cast<std::size_t>(id) < scenario.ware_types.size() ? scenario.ware_types[static_cast<std::size_t>(id)]
                                                                            : std::to_string(id);
        };
        std::string line;
        for (std::size_t w = 0; w < c.stock.size(); ++w) {
            if (c.stock[w]) line += " " + ware(static_cast<int>(w)) + " " + std::to_string(c.stock[w]);
        }
        if (!line.empty()) std::printf("         stock (t):%s\n", line.c_str());
        int warehouses = 0;
        for (const auto& b : c.buildings) warehouses += b.warehouse ? 1 : 0;
        if (!c.buildings.empty()) std::printf("         %zu buildings, %d with a warehouse\n", c.buildings.size(), warehouses);
        for (const auto& b : c.buildings) {
            if (b.crew.empty() && !b.slice) continue;
            std::printf("         building at %d,%d (island fields)\n", b.x, b.y);
            if (b.slice) {
                std::printf("           SLICE: %.9g, %.9g\n", static_cast<double>((*b.slice)[0]),
                            static_cast<double>((*b.slice)[1]));
            }
            print_crew(b.crew, 11);
        }
        for (const auto* list : {&c.sells, &c.buys}) {
            if (list->empty()) continue;
            std::printf("         %s:", list == &c.sells ? "VK (presumed sells)" : "EK (presumed buys)");
            for (const auto& entry : *list) {
                const auto stock = static_cast<std::size_t>(entry.ware);
                std::printf(" %s", ware(entry.ware).c_str());
                if (stock < c.stock.size()) std::printf(" [stock: %d t]", c.stock[stock]);
                if (entry.first_word || entry.third_word || entry.fourth_word) {
                    std::printf(" [other words: %u, %u, %u]", entry.first_word, entry.third_word, entry.fourth_word);
                }
            }
            std::printf("\n");
        }
    }
    return 0;
}

int cmd_font(const fs::path& file, const char* out, const std::string& text) {
    const Font font = load_font(file);
    int glyphs = 0;
    for (const auto& g : font.glyphs) glyphs += g.advance > 0;
    std::printf("%s: %d glyphs, %d rows, head %d %d, baseline %d, capitals from row %d; widths: A %d, i %d, W %d\n",
                file.filename().string().c_str(), glyphs, font.height, font.head_a, font.head_b, font.baseline, font.cap_top,
                font.glyphs['A'].advance, font.glyphs['i'].advance, font.glyphs['W'].advance);
    if (!out) return 0;
#ifdef A1503_HAVE_ZLIB
    const std::string codes = utf8_to_cp1252(text);
    RgbaImage image;
    for (const char c : codes) image.width += font.glyphs[static_cast<unsigned char>(c)].advance;
    image.width += 2;  // the last glyph's pixels may reach past its advance
    image.width = std::max(image.width, 1);
    image.height = font.height;
    image.pixels.assign(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height), Rgba{40, 60, 90, 255});
    int x0 = 0;
    for (const char c : codes) {
        const auto& g = font.glyphs[static_cast<unsigned char>(c)];
        for (int y = 0; y < font.height; ++y) {
            for (int x = 0; x < g.width; ++x) {
                const auto v = g.pixels[static_cast<std::size_t>(y * g.width + x)];
                if (v == kFontEmpty || x0 + x >= image.width) continue;
                auto& p = image.pixels[static_cast<std::size_t>(y * image.width + x0 + x)];
                if (v == kFontLetter) p = Rgba{255, 205, 90, 255};
                if (v == kFontOutline) p = Rgba{0, 0, 0, 255};
                if (v == kFontShadow) p = Rgba{static_cast<std::uint8_t>(p.r / 2), static_cast<std::uint8_t>(p.g / 2), static_cast<std::uint8_t>(p.b / 2), 255};
            }
        }
        x0 += g.advance;
    }
    if (!write_png(out, image)) {
        std::cerr << "cannot write " << out << "\n";
        return 1;
    }
    std::cout << out << "\n";
    return 0;
#else
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

int cmd_figure(const fs::path& file, std::uint32_t id, const char* out, int action, int zoom) {
    const auto figuren = FigurenFile::open(file);
    const FigureInfo* figure = figuren.find(id);
    if (!figure) {
        std::cerr << "figure " << id << " not found (" << figuren.figures().size() << " figures)\n";
        return 1;
    }
    std::printf("%u %s, %zu palettes\n", figure->id, figure->path.c_str(), figure->palettes.size());
    std::printf("  HEAD speed %.4f, LOGIC bytes 17 and 19: %d %d (ships: tons per hold, holds)\n",
                static_cast<double>(figure->speed), figure->hold_tons, figure->holds);
    for (const auto& a : figure->animations) {
        std::printf("  action %2d: %3zu sprites = %2d directions x %2d frames, %4d ms  %s\n", a.action, a.sprites[0].size(),
                    a.directions(), a.frames, a.milliseconds, a.source.c_str());
    }
    if (!out) return 0;
#ifdef A1503_HAVE_ZLIB
    const FigureAnimation* animation = figure->animation(action);
    if (!animation) {
        std::cerr << "no animation\n";
        return 1;
    }
    // Frame 0 of every direction, side by side.
    const auto& sprites = animation->sprites.at(static_cast<std::size_t>(zoom));
    const int directions = std::max(1, animation->directions());
    RgbaImage sheet;
    for (int d = 0; d < directions; ++d) {
        const auto& s = sprites.at(static_cast<std::size_t>(d * animation->frames));
        sheet.width += s.width + 4;
        sheet.height = std::max(sheet.height, s.height);
    }
    sheet.pixels.assign(static_cast<std::size_t>(sheet.width) * static_cast<std::size_t>(sheet.height), Rgba{});
    int x0 = 0;
    for (int d = 0; d < directions; ++d) {
        const auto image = figuren.decode(*figure, *animation, zoom, static_cast<std::size_t>(d * animation->frames));
        for (int y = 0; y < image.height; ++y) {
            for (int x = 0; x < image.width; ++x) {
                sheet.pixels[static_cast<std::size_t>(y * sheet.width + x0 + x)] = image.pixels[static_cast<std::size_t>(y * image.width + x)];
            }
        }
        x0 += image.width + 4;
    }
    if (!write_png(out, sheet)) {
        std::cerr << "cannot write " << out << "\n";
        return 1;
    }
    std::cout << out << "\n";
    return 0;
#else
    (void)action;
    (void)zoom;
    std::cerr << "built without zlib: PNG export is not available\n";
    return 1;
#endif
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 3) return usage();
    const std::string command = argv[1];
    try {
        if (command == "chunks") return cmd_chunks(argv[2], argc > 3 ? std::stoi(argv[3]) : 4);
        if (command == "textures") return cmd_textures(argv[2]);
        if (command == "save") {
            if (argc == 3) return cmd_save(argv[2], {});
            if (argc == 4 && (std::string_view(argv[3]) == "--compact" || std::string_view(argv[3]) == "--timeline")) {
                return cmd_save(argv[2], argv[3]);
            }
        }
        if (command == "waterways" && (argc == 3 || (argc == 4 && std::string_view(argv[3]) == "--records"))) {
            return cmd_waterways(argv[2], argc == 4);
        }
        if (command == "ambient" && (argc == 3 || (argc == 4 && std::string_view(argv[3]) == "--routes"))) {
            return cmd_ambient(argv[2], argc == 4);
        }
        if (command == "deposits") {
            if (argc == 3) return cmd_deposits(argv[2], {});
            if (argc == 4 && (std::string_view(argv[3]) == "--details" || std::string_view(argv[3]) == "--sites")) {
                return cmd_deposits(argv[2], argv[3]);
            }
        }
        if (command == "graphics" && (argc == 3 || (argc == 4 && std::string_view(argv[3]) == "--modes"))) {
            return cmd_graphics(argv[2], argc == 4);
        }
        if (command == "sprite-overlap" && argc >= 8) return cmd_sprite_overlap(argc, argv);
        if ((command == "sprite-channel" || command == "figure-channel") && argc >= 8) {
            return cmd_channel(argc, argv, command == "figure-channel");
        }
        if (command == "prices" && argc == 3) return cmd_prices(argv[2]);
        if (command == "export" && argc == 5) return cmd_export(argv[2], std::stoul(argv[3]), argv[4]);
        if (command == "text" && argc == 4) return cmd_text(argv[2], argv[3]);
        if (command == "scenario" && argc == 3) return cmd_scenario(argv[2]);
        if (command == "scenario-diff") {
            if (argc == 4) return a1503::tool::scenario_diff(argv[2], argv[3], std::cout);
            if (argc == 7 && std::string_view(argv[4]) == "--city") {
                const auto player = channel_number<int>(argv[5], "player number");
                const auto city = channel_number<unsigned>(argv[6], "city number");
                if (player < 0 || city > 65535) throw FormatError("player or city number out of range");
                return a1503::tool::scenario_diff(argv[2], argv[3], std::cout,
                                                  std::pair{player, static_cast<int>(city)});
            }
        }
        if (command == "font" && argc >= 3 && argc <= 5) {
            return cmd_font(argv[2], argc > 3 ? argv[3] : nullptr, argc > 4 ? argv[4] : "a1503 – Bärentatze, Nördl. Hoffnung, Größe 1503!");
        }
        if (command == "figure" && argc >= 4 && argc <= 7) {
            return cmd_figure(argv[2], static_cast<std::uint32_t>(std::stoul(argv[3])), argc > 4 ? argv[4] : nullptr,
                              argc > 5 ? std::stoi(argv[5]) : 0, argc > 6 ? std::stoi(argv[6]) : 0);
        }
        if (command == "anlage" && argc >= 4 && argc <= 6) {
            return cmd_anlage(argv[2], static_cast<std::uint32_t>(std::stoul(argv[3])), argc > 4 ? argv[4] : nullptr,
                              argc > 5 ? std::stoi(argv[5]) : 0);
        }
        if (command == "island" && argc >= 3 && argc <= 6) {
            const auto option = argc >= 4 ? std::string_view(argv[argc - 1]) : std::string_view{};
            const auto overlay = option == "--mining" ? IslandOverlay::Mining :
                                 option == "--water" ? IslandOverlay::Water : IslandOverlay::None;
            const bool marked = overlay != IslandOverlay::None;
            const int args = argc - (marked ? 1 : 0);
            if (marked && args < 4) return usage();
            if (args <= 5) return cmd_island(argv[2], args > 3 ? argv[3] : nullptr, args > 4 ? std::stoi(argv[4]) : 32, overlay);
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n";
        return 1;
    }
    return usage();
}
