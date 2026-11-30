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
#include "a1503/assets/anlagen_file.hpp"
#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/chunk_file.hpp"
#include "a1503/assets/figuren_file.hpp"
#include "a1503/assets/font_file.hpp"
#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/inc_file.hpp"
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/scenario_file.hpp"
#include "a1503/assets/terrain.hpp"
#include "a1503/assets/text_file.hpp"

#include <bit>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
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
                 "  a1503-tool prices BGruppen.dat            base prices, climate bonuses and PreisLevel values\n"
                 "  a1503-tool text Texte.dat SECTION         lines of a text section\n"
                 "  a1503-tool island FILE.scp [OUT.png] [TILE]  island info, optionally its terrain as PNG\n"
                 "  a1503-tool anlage Anlagen.dat ID [OUT.png] [ZOOM]  object info, optionally its sprites as PNG\n"
                 "  a1503-tool scenario FILE.sze               world size, islands, ships and soldiers\n"
                 "  a1503-tool figure Figuren.dat ID [OUT.png] [ACTION] [ZOOM]  figure info, optionally an animation as PNG\n"
                 "  a1503-tool font FILE.zei [OUT.png] [TEXT]  font metrics, optionally TEXT (UTF-8) as PNG\n";
    return 2;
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

int cmd_island(const fs::path& file, const char* out, int tile) {
    const auto island = load_island(file);
    std::map<std::uint16_t, int> textures;
    int sea = 0;
    int invalid = 0;
    for (const auto gfx : island.gfx) {
        const auto cell = decode_gfx(gfx);
        if (!cell.valid) ++invalid;
        if ((gfx >> 8) == 0) ++sea;
        else ++textures[cell.texture];
    }
    int max_height = 0;
    for (const auto h : island.heights) max_height = std::max(max_height, static_cast<int>(h));
    std::printf("%s: %dx%d, %s, climate %s, %d open sea fields, %zu terrain textures, %d invalid cells, "
                "heights 0..%d, %zu objects, %zu buildings\n",
                file.filename().string().c_str(), island.width, island.height, island.format.c_str(), climate_name(island.climate),
                sea, textures.size(), invalid, max_height, island.objects.size(), island.buildings.size());
    std::printf("  %zu mining sites, %zu occurrences (type 390)\n", island.mining_sites.size(), island.mining_occurrences.size());
    for (const auto& site : island.mining_sites) {
        std::printf("  site %3d,%-3d rotation %d\n", site.x, site.y, site.rotation);
    }
    for (const auto& occurrence : island.mining_occurrences) {
        std::printf("  occurrence %.2f,%.2f,%.2f raw value %u flags 0x%08x header 0x%04x\n",
                    static_cast<double>(occurrence.x), static_cast<double>(occurrence.y), static_cast<double>(occurrence.z),
                    occurrence.raw_value, occurrence.raw_flags, static_cast<unsigned>(occurrence.header_flags));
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
    std::printf("  %zu wildlife markers, %zu whale markers\n", island.wildlife.size(), island.whales.size());
    for (const auto& whale : island.whales) {
        std::printf("  whale %.1f,%.1f", static_cast<double>(whale.x), static_cast<double>(whale.y));
        for (const auto& offset : whale.offsets) std::printf("  (%+d,%+d / %u)", offset.dx, offset.dy, static_cast<unsigned>(offset.reference));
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
    if (!write_png(out, render_top_down(island, felder, tile))) {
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
        std::printf("  island %2u at %4d,%-4d %3dx%-3d %-9s %6zu objects %5zu buildings %4zu mining sites %3zu occurrences %4zu wildlife %3zu whales\n",
                    i.number, i.x, i.y, i.width, i.height, climate_name(i.climate), i.objects.size(), i.buildings.size(),
                    i.mining_sites.size(), i.mining_occurrences.size(), i.wildlife.size(), i.whales.size());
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
    for (const auto& player : scenario.players) {
        std::printf("  player %2d kind %2d %-16s %lld gold\n", player.number, player.kind,
                    (player.name.empty() ? player.alias : player.name).c_str(), static_cast<long long>(player.money));
    }
    for (const auto& city : scenario.cities) {
        // Fields owned, counted on its island.
        int owned = 0;
        if (city.island >= 0) {
            const auto& island = scenario.islands[static_cast<std::size_t>(city.island)];
            for (int fy = 0; fy < island.height; ++fy) {
                for (int fx = 0; fx < island.width; ++fx) owned += city.owns(fx, fy) ? 1 : 0;
            }
        }
        std::printf("  city %-20s player %2d at %4d,%-4d island %2d, %5d fields\n", city.name.c_str(), city.player, city.x, city.y,
                    city.island, owned);
    }
    for (const auto& p : scenario.players) {
        std::printf("  player %2d kind %2d %-10s colour %-9s %s%s%s\n", p.number, p.kind, p.people.c_str(),
                    p.colour >= 0 ? kPlayerColours[static_cast<std::size_t>(p.colour)].name : "(chosen)", p.name.c_str(),
                    p.alias.empty() ? "" : "  alias ", p.alias.c_str());
    }
    for (const auto& c : scenario.cities) {
        int fields = 0;
        for (const auto& b : c.territory) fields += std::popcount(b.mask);
        std::printf("  city   player %2d at %4d,%-4d on island %2d, %5d fields  %s\n", c.player, c.x, c.y,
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
            std::printf("         %s:", list == &c.sells ? "sells (presumed)" : "buys (presumed)");
            for (const auto& entry : *list) {
                std::printf(" %s", ware(entry.ware).c_str());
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
        if (command == "prices" && argc == 3) return cmd_prices(argv[2]);
        if (command == "export" && argc == 5) return cmd_export(argv[2], std::stoul(argv[3]), argv[4]);
        if (command == "text" && argc == 4) return cmd_text(argv[2], argv[3]);
        if (command == "scenario" && argc == 3) return cmd_scenario(argv[2]);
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
        if (command == "island" && argc >= 3 && argc <= 5) {
            return cmd_island(argv[2], argc > 3 ? argv[3] : nullptr, argc > 4 ? std::stoi(argv[4]) : 32);
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n";
        return 1;
    }
    return usage();
}
