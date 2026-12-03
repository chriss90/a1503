// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests, and tests against the original data when A1503_DATA names the game folder.
#include "camera.hpp"
#include "game_folder.hpp"
#include "a1503/assets/ambient.hpp"
#include "a1503/assets/anlagen_file.hpp"
#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/chunk_file.hpp"
#include "a1503/assets/construction.hpp"
#include "a1503/assets/economy.hpp"
#include "a1503/assets/shipyards.hpp"
#include "a1503/assets/game.hpp"
#include "a1503/assets/figuren_file.hpp"
#include "a1503/assets/font_file.hpp"
#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/inc_file.hpp"
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/scenario_file.hpp"
#include "a1503/assets/sprite_overlap.hpp"
#include "a1503/assets/terrain.hpp"
#include "a1503/assets/text_file.hpp"

#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <tuple>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace a1503::assets;

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        ++g_checks;                                                                       \
        if (!(cond)) {                                                                    \
            ++g_failures;                                                                 \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n";    \
        }                                                                                 \
    } while (0)

template <class E, class F>
bool throws(F&& f) {
    try {
        f();
    } catch (const E&) {
        return true;
    }
    return false;
}

using Buf = std::vector<std::uint8_t>;

void put_u16(Buf& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put_u32(Buf& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
Buf chunk(const std::string& name, const Buf& data) {
    Buf b(12, 0);
    std::memcpy(b.data(), name.data(), name.size());
    put_u32(b, static_cast<std::uint32_t>(data.size()));
    b.insert(b.end(), data.begin(), data.end());
    return b;
}
Buf cat(std::initializer_list<Buf> parts) {
    Buf out;
    for (const auto& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
Buf with_id(std::uint32_t id, const Buf& children) {
    Buf b;
    put_u32(b, 0);
    put_u32(b, id);
    b.insert(b.end(), children.begin(), children.end());
    return b;
}
Buf head(std::uint16_t w, std::uint16_t h, std::uint16_t palette, const char* format) {
    Buf b;
    put_u16(b, w);
    put_u16(b, h);
    put_u16(b, palette);
    put_u16(b, 8);
    put_u16(b, 0);
    Buf name(10, 0);
    std::memcpy(name.data(), format, std::strlen(format));
    b.insert(b.end(), name.begin(), name.end());
    put_u32(b, 0x00FF00FF);
    put_u16(b, static_cast<std::uint16_t>(-3));
    put_u16(b, 4);
    b.resize(36, 0);
    return b;
}
Buf palette_body() {
    Buf b;
    for (int i = 0; i < 256; ++i) {
        b.push_back(static_cast<std::uint8_t>(i));        // blue
        b.push_back(static_cast<std::uint8_t>(255 - i));  // green
        b.push_back(10);                                  // red
        b.push_back(0);
    }
    return b;
}

void test_chunks() {
    const Buf file = chunk("ANNO", cat({chunk("A1", {1, 2, 3}), chunk("B_2", {})}));
    const auto top = parse_chunks(file);
    CHECK(top.size() == 1 && top[0].name == "ANNO");
    const auto kids = children(top[0]);
    CHECK(kids.size() == 2);
    CHECK(kids[0].name == "A1" && kids[0].data.size() == 3 && kids[0].data[2] == 3);
    CHECK(kids[1].name == "B_2" && kids[1].data.empty());
    CHECK(kids[1].offset == 16 + 16 + 3);
    CHECK(find(kids, "B_2") == &kids[1]);
    CHECK(find(kids, "C") == nullptr);

    Buf padded = file;  // garbage after the name's zero byte, as in Textures/debug.tex
    std::memset(padded.data() + 5, 0x01, 7);
    CHECK(parse_chunks(padded).at(0).name == "ANNO");

    Buf bad = file;
    bad[0] = 'a';
    CHECK(throws<FormatError>([&] { parse_chunks(bad); }));
    Buf truncated = file;
    truncated.pop_back();
    CHECK(throws<FormatError>([&] { parse_chunks(truncated); }));
    CHECK(!starts_with_chunk(Bytes(truncated).subspan(16, 5)));
}

void test_gfx() {
    // 4x3 run-length image: row 0 "skip 1, 2 pixels", row 1 empty, row 2 "4 pixels".
    const Buf rle = {1, 2, 7, 8, 0xFE, 0xFE, 0, 4, 1, 2, 3, 4, 0xFF};
    // 2x2 raw image.
    const Buf raw = {5, 6, 7, 8};
    const Buf file = chunk("ANNO", cat({
        chunk("COLOR", with_id(1, chunk("BODY", palette_body()))),
        chunk("TEXTURE", with_id(10, cat({chunk("HEAD", head(4, 3, 1, "BSH_RGB")), chunk("BODY", rle)}))),
        chunk("TEXTURE", with_id(11, cat({chunk("HEAD", head(2, 2, 1, "TEX_RGB")), chunk("BODY", raw)}))),
    }));
    const auto gfx = GfxFile::from_bytes(file);
    CHECK(gfx.palettes().size() == 1);
    CHECK(gfx.textures().size() == 2);
    const auto* pal = gfx.palette(1);
    CHECK(pal && pal->colors[7] == (Rgba{10, 248, 7, 255}));  // stored as blue, green, red

    const auto& t0 = gfx.textures()[0];
    CHECK(t0.id == 10 && t0.header.width == 4 && t0.header.height == 3);
    CHECK(t0.header.format == PixelFormat::RunLength);
    CHECK(t0.header.hot_x == -3 && t0.header.hot_y == 4);

    const auto img = gfx.decode(0);
    CHECK(img.alpha == (std::vector<std::uint8_t>{0, 255, 255, 0, 0, 0, 0, 0, 255, 255, 255, 255}));
    CHECK(img.indices[1] == 7 && img.indices[2] == 8 && img.indices[8] == 1 && img.indices[11] == 4);

    const auto rgba = gfx.decode_rgba(1);
    CHECK(rgba.width == 2 && rgba.pixels.size() == 4);
    CHECK(rgba.pixels[3] == (Rgba{10, 247, 8, 255}));
    CHECK(gfx.find_by_size(2, 2) == std::optional<std::size_t>(1));
    CHECK(!gfx.find_by_size(9, 9));

    // A run that leaves the image is an error, not a buffer overflow.
    TextureHeader h = parse_texture_header(head(2, 1, 1, "BSH_RGB"));
    CHECK(throws<FormatError>([&] { decode_pixels(h, Buf{0, 3, 1, 1, 1, 0xFF}); }));
    CHECK(throws<FormatError>([&] { decode_pixels(h, Buf{0, 1, 1}); }));
    CHECK(throws<FormatError>([&] { decode_pixels(parse_texture_header(head(2, 1, 1, "XYZ")), Buf{0, 0}); }));
}

void test_inc() {
    const std::string list = std::string("image001.pcx,1") + '\0' + "Haus 2.pcx,12" + '\0';
    const Buf file = chunk("ANNO", chunk("ACCESS", Buf(list.begin(), list.end())));
    const auto entries = parse_inc(file);
    CHECK(entries.size() == 2);
    CHECK(entries[0].name == "image001.pcx" && entries[0].texture_id == 1);
    CHECK(entries[1].name == "Haus 2.pcx" && entries[1].texture_id == 12);
}

void test_text() {
    const auto texts = TextFile::parse("[ANLAGEN]\r\n104:Wald\r\n540:B\xFCrgerhaus\r\n[STARTUP:SPLASH]\r\nProfile: %s\r\nSingle\r\n");
    CHECK(texts.section_count() == 2);
    CHECK(texts.entry("ANLAGEN", 540) == std::optional<std::string>("B\xC3\xBCrgerhaus"));
    CHECK(!texts.entry("ANLAGEN", 5));
    CHECK(texts.line("STARTUP:SPLASH", 1, "x") == "Single");
    CHECK(texts.line("STARTUP:SPLASH", 9, "x") == "x");
    CHECK(cp1252_to_utf8("\x80") == "\xE2\x82\xAC");
}

void test_game_folder() {
    const fs::path root = fs::temp_directory_path() / "a1503_test_folder";
    fs::remove_all(root);
    const fs::path game = root / "Anno 1503 - History Edition";
    fs::create_directories(game / "ToolGfx");
    fs::create_directories(root / "bin" / "a1503.app" / "Contents" / "Resources");
    std::ofstream(game / "ToolGfx" / "Startup.tex") << "x";

    using a1503::app::FolderSearch;
    FolderSearch search;
    search.executable_dir = root / "bin" / "a1503.app" / "Contents" / "Resources";
    const auto found = a1503::app::find_game_folder(search);
    CHECK(found && fs::equivalent(*found, game));

    search.command_line = root / "elsewhere";  // an explicit folder is never replaced by a guess
    CHECK(!a1503::app::find_game_folder(search));
    fs::remove_all(root);
}


Buf block(std::uint16_t x, std::uint16_t y, std::uint8_t w, std::uint8_t h, const std::vector<std::uint16_t>& values, bool wide) {
    Buf b;
    put_u16(b, x);
    put_u16(b, y);
    b.push_back(w);
    b.push_back(h);
    for (const auto v : values) {
        if (wide) put_u16(b, v);
        else b.push_back(static_cast<std::uint8_t>(v));
    }
    return b;
}

void test_mining_data() {
    const auto mini = [](std::string_view name, const Buf& body) {
        Buf data(6, 0);
        std::copy(name.begin(), name.end(), data.begin());
        put_u16(data, static_cast<std::uint16_t>(body.size()));
        return cat({data, body});
    };
    const auto occurrence = [&](std::uint16_t kind, float x, float y, float z) {
        Buf data;
        put_u16(data, 0x8000);
        put_u16(data, kind);
        for (float value : {x, y, z}) put_u32(data, std::bit_cast<std::uint32_t>(value));
        put_u32(data, 2000);
        put_u32(data, 0x40000020);
        return mini("ENTRY2", data);
    };
    Buf head;
    put_u32(head, 0);
    put_u16(head, 512);
    put_u16(head, 512);
    put_u32(head, 1);
    const auto sites = chunk("BERGWERK2", cat({
        mini("ENTRY", {0x23, 0x51, 0x14, 3}), // x = 0x123, y = 0x145
        mini("ENTRY", {0x23, 0x51, 0x14, 4}),
        mini("ENTRY", {0x00, 0x02, 0x00, 0}),
        mini("ENTRY", {0}),
    }));
    Buf whale;
    put_u16(whale, 0xc000);
    put_u16(whale, 389);
    for (float value : {49.5f, 12.5f, 2.5f}) put_u32(whale, std::bit_cast<std::uint32_t>(value));
    whale = cat({whale, mini("WHALE", {0x34, 0x12, 0xf8, 3, 69, 0, 0, 0, 2, 0xf6, 70, 0, 0, 0, 4, 5, 71, 0})});
    auto invalid_whale = whale;
    invalid_whale[22] = 19;
    const auto occurrences = chunk("OCCUR", cat({
        occurrence(389, 0, 0, 0),
        mini("ENTRY2", invalid_whale),
        mini("ENTRY2", whale),
        occurrence(390, -0.5f, 0, 0),
        occurrence(390, 1, 1, std::bit_cast<float>(0x7FC00000u)),
        occurrence(390, 291.5f, 325.25f, 7.75f),
        Buf{'E', 'N', 'T', 'R', 'Y', '2', 24, 0, 0}, // truncated optional record
    }));
    const auto island = parse_island(chunk("ANNO", chunk("INSEL5", cat({head, sites, occurrences}))));
    CHECK(island.mining_sites.size() == 1 && island.mining_occurrences.size() == 1);
    CHECK(island.whales.size() == 1);
    if (island.whales.size() == 1) {
        const auto& entry = island.whales.front();
        CHECK(entry.x == 49.5f && entry.y == 12.5f && entry.header_flags == 0xc000);
        CHECK(entry.raw_z == std::bit_cast<std::uint32_t>(2.5f) && entry.offsets[0].raw_word == 0x1234);
        CHECK(entry.offsets[0].dx == -8 && entry.offsets[0].dy == 3 && entry.offsets[0].reference == 69);
        CHECK(entry.offsets[1].dx == 2 && entry.offsets[1].dy == -10 && entry.offsets[1].reference == 70);
    }
    if (island.mining_sites.size() == 1) {
        const auto& site = island.mining_sites.front();
        CHECK(site.x == 291 && site.y == 325 && site.rotation == 3);
    }
    if (island.mining_occurrences.size() == 1) {
        const auto& deposit = island.mining_occurrences.front();
        CHECK(deposit.x == 291.5f && deposit.y == 325.25f && deposit.z == 7.75f);
        CHECK(deposit.header_flags == 0x8000 && deposit.raw_value == 2000 && deposit.raw_flags == 0x40000020);
    }
}

void test_ambient_routes() {
    AnlageInfo road;
    road.kind = "STRASSE";
    AnlageInfo bridge;
    bridge.kind = "BRUECKE";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        return id == 1 ? &road : id == 2 ? &bridge : nullptr;
    };
    Island island;
    island.width = 16;
    island.height = 12;
    island.climate = 4;
    island.heights.assign(192, 48);
    for (int y = 0; y < island.height; ++y) {
        for (int x = 9; x < island.width; ++x) island.heights[static_cast<std::size_t>(y * island.width + x)] = 16;
    }
    island.heights[2 * 16 + 2] = 16;
    island.heights[2 * 16 + 3] = 16;
    island.heights[7 * 16 + 10] = 48; // forces a detour for the whale
    island.buildings = {{1, 0, 0, 48, 1, 2}, {2, 0, 0, 48, 2, 2}, {2, 0, 0, 56, 3, 2},
                        {1, 0, 0, 48, 4, 2}, {1, 0, 0, 48, 2, 1}};
    island.objects = {{3, 0, 0, 48, 5, 4}};
    island.wildlife = {{5, 5}, {6, 6}};
    island.whales = {{9.5f, 7.5f, {{{3, 0, 1}, {0, -1, 2}, {7, 10, 3}}}}};
    City city;
    city.island = 0;
    city.territory = {{0, 0, ~0ull}};
    const auto actors = plan_ambient(island, lookup, std::span<const City>(&city, 1), 0);
    CHECK(actors.size() == 3);
    if (actors.size() != 3) return;
    CHECK(actors[0].route.size() == 4);
    if (actors[0].route.size() == 4) {
        for (int i = 0; i < 4; ++i) {
            const auto& tile = actors[0].route[static_cast<std::size_t>(i)];
            CHECK(tile.x == i + 1 && tile.y == 2);
        }
        CHECK(actors[0].route[2].height == 56);
    }
    CHECK(actors[1].figure == 1202 && actors[1].route.size() == 6);
    CHECK(actors[0].kind == AmbientKind::Walker && actors[2].kind == AmbientKind::Wildlife);
    CHECK(actors[1].kind == AmbientKind::Whale && actors[1].alternate_routes.size() == 1);
    if (!actors[1].alternate_routes.empty()) {
        const auto& alternate = actors[1].alternate_routes[0];
        CHECK(alternate.size() == 2 && alternate.back().x == 9 && alternate.back().y == 6);
    }
    for (const auto& tile : actors[1].route) CHECK(island.height_at(tile.x, tile.y) < 48);
    CHECK(actors[2].figure == 531 && actors[2].route.size() >= 2);
    for (const auto& tile : actors[2].route) {
        CHECK((tile.x != 5 || tile.y != 4) && island.height_at(tile.x, tile.y) >= 48);
    }
    island.buildings.erase(island.buildings.begin() + 1);
    const auto after_removal = plan_ambient(island, lookup, std::span<const City>(&city, 1), 0);
    CHECK(after_removal.size() == 2);
    CHECK(plan_ambient(island, lookup, {}, 0).size() == 2);
    auto blocked_water = island;
    blocked_water.whales.front().offsets = {{{3, 0, 1}, {3, 0, 2}, {3, 0, 3}}};
    for (int y = 0; y < blocked_water.height; ++y) blocked_water.heights[static_cast<std::size_t>(y * 16 + 10)] = 48;
    const auto fallback = plan_ambient(blocked_water, lookup, {}, 0);
    CHECK(!fallback.empty() && fallback.front().kind == AmbientKind::Whale && fallback.front().alternate_routes.empty());
    if (!fallback.empty()) {
        for (const auto& tile : fallback.front().route) CHECK(tile.x == 9 && blocked_water.height_at(tile.x, tile.y) < 48);
    }
    blocked_water.heights.clear();
    CHECK(plan_ambient(blocked_water, lookup, {}, 0).empty());

    island.whales.front().offsets = {};
    const auto centre_only = plan_ambient(island, lookup, {}, 0);
    CHECK(centre_only.size() == 2 && centre_only.front().figure == 1202);
    if (!centre_only.empty()) {
        for (const auto& tile : centre_only.front().route) {
            CHECK(island.height_at(tile.x, tile.y) < 48 && std::abs(tile.x - 9) <= 2 && std::abs(tile.y - 7) <= 2);
        }
    }

    const AmbientActor sample{{{1, 1, 48}, {2, 1, 56}, {2, 2, 48}}, 501, 7, 500, 250, 0};
    auto with_alternate = sample;
    with_alternate.alternate_routes = {{{1, 1, 48}, {1, 2, 48}}};
    const auto alternate_pose = ambient_pose(with_alternate, 2750);
    CHECK(alternate_pose.x == 1.5f && alternate_pose.y == 2.0f && alternate_pose.action == 4);
    const auto repeated_pose = ambient_pose(with_alternate, 4000 + 250);
    CHECK(repeated_pose.x == 2.0f && repeated_pose.y == 1.5f);
    CHECK(ambient_pose(AmbientActor{}, 0).action == 0);
    with_alternate.step_ms = 0;
    CHECK(ambient_pose(with_alternate, 1000).action == 7);
    const auto first = ambient_pose(sample, 250);
    const auto turn = ambient_pose(sample, 750);
    const auto rest = ambient_pose(sample, 1100);
    const auto back = ambient_pose(sample, 1500);
    CHECK(first.x == 2.0f && first.y == 1.5f && first.height == 52 && first.dx == 1 && first.action == 4);
    CHECK(turn.x == 2.5f && turn.y == 2.0f && turn.dy == 1);
    CHECK(rest.x == 2.5f && rest.y == 2.5f && rest.action == 7);
    CHECK(back.x == 2.5f && back.y == 2.0f && back.dy == -1);
    CHECK(ambient_pose(sample, 2750).height == first.height);
}

void test_island() {
    // A 4x2 island in two 2x2 blocks, with junk after the chunks as in the original files.
    Buf head5;
    put_u32(head5, 0);
    put_u16(head5, 4);
    put_u16(head5, 2);
    put_u32(head5, 0);
    Buf info;
    info = {2, 1, 1, 0};  // climate 2 (Nord), then flags as in the original files
    info.resize(12, 0);
    const Buf markers{1, 0, 1, 0, 0, 0, 138, 0, 4, 0, 1, 0, 0, 0, 0, 0, 255};
    const Buf insel = cat({head5, chunk("INFO", info), chunk("HIRSCH", markers),
                           chunk("FRUCHTBAR", {0, 1, 2, 3, 4, 5, 6, 10}),
                           chunk("FRUCHTBAR", {0, 0, 0, 0, 0, 0, 0, 11}),
                           chunk("GFXID", block(0, 0, 2, 2, {0x0D00, 0x0D20, 0x0D04, 0x0D24}, true)),
                           chunk("GFXID", block(2, 0, 2, 2, {0x1701, 0x1702, 0x1703, 0x0024}, true)),
                           chunk("HEIGHT", block(0, 0, 2, 2, {1, 2, 3, 4}, false)),
                           chunk("HEIGHT", block(2, 0, 2, 2, {5, 6, 7, 8}, false))});
    Buf file = chunk("ANNO", cat({chunk("WARETYPE", {0, 0}), chunk("INSEL5", insel)}));
    file.insert(file.end(), 20, 0);  // not a chunk
    const auto island = parse_island(file);
    CHECK(island.format == "INSEL5" && island.width == 4 && island.height == 2 && island.climate == 2);
    CHECK(std::string(climate_name(island.climate)) == "Nord" && std::string(climate_name(9)) == "?");
    CHECK(island.gfx_at(1, 0) == 0x0D20 && island.gfx_at(0, 1) == 0x0D04 && island.gfx_at(3, 1) == 0x0024);
    CHECK(island.height_at(2, 0) == 5 && island.height_at(1, 1) == 4);
    CHECK(island.fertility_at(2, 0) == 20 && island.fertility_at(0, 1) == 40 && island.fertility_at(3, 1) == 100);
    CHECK(island.wildlife.size() == 1 && island.wildlife[0].x == 1 && island.wildlife[0].y == 1 &&
          island.wildlife[0].third_word == 0 && island.wildlife[0].fourth_word == 138);

    // Decorative water blocks use the object layout, including the rotation at the high bits.
    const Buf water{0, 0, 0, 0, 4, 2, 0x94, 0x4a, 7, 16, 3, 1, 0x8d, 0x8a, 0, 32, 0, 0};
    auto damaged_water = water;
    damaged_water.back() = 2;
    const auto annotated = parse_island(chunk("ANNO", chunk("INSEL5", cat({head5,
        chunk("FLUESSE", water), chunk("FLUESSE", damaged_water), chunk("FLUESSE", Buf{1, 2}),
        chunk("ANBAU", Buf{'K', 'R', 0xC4, 'U', 'T', 'E', 'R', 0, 0, 'X'}),
        chunk("DISCOVER", Buf{1, 2, 3, 4}), chunk("DISCOVER", Buf{0}),
        chunk("KONTORID", Buf{0x34, 0x12}), chunk("KONTORID", Buf{0}),
    }))));
    CHECK(annotated.waterways.size() == 2 && annotated.invalid_waterway_blocks == 2 && annotated.objects.empty() && annotated.buildings.empty());
    const auto& surf = annotated.waterways.at(0);
    CHECK(surf.id == 2708 && surf.rotation == 1 && surf.counter == 7 && surf.height == 16 && surf.x == 3 && surf.y == 1);
    CHECK(annotated.waterways.at(1).rotation == 2 && waterway_kind(annotated.waterways.at(1).id) == WaterwayKind::River);
    CHECK(waterway_kind(surf.id) == WaterwayKind::Surf && waterway_kind(2709) == WaterwayKind::Surf &&
          waterway_kind(10) == WaterwayKind::Unknown);
    CHECK(annotated.has_crop_records && annotated.crop_records == std::vector<std::string>{"KRÄUTER"});
    CHECK(!island.has_crop_records);
    const auto crops = special_crops();
    const auto herbs = std::ranges::find(crops, "KRÄUTER", &SpecialCrop::record);
    CHECK(herbs != crops.end() && herbs->icon == 11);
    if (herbs != crops.end()) {
        auto north = annotated;
        north.climate = 2;
        CHECK(crop_suitability(north, *herbs) == 100);
        north.crop_records.clear();  // explicitly empty ANBAU
        CHECK(crop_suitability(north, *herbs) == 50);
        CHECK(crop_suitability(island, *herbs) == 0);  // no ANBAU
        CHECK(crop_suitability(annotated, *herbs) == 0);  // missing INFO
        north.climate = 4;
        CHECK(crop_suitability(north, *herbs) == 0);
    }
    constexpr std::array expected_counts{0, 0, 3, 3, 4, 2};
    for (int climate = 0; climate < static_cast<int>(expected_counts.size()); ++climate) {
        Island sample;
        sample.climate = climate;
        sample.has_crop_records = true;
        const auto count = std::ranges::count_if(crops, [&](const auto& crop) { return crop_suitability(sample, crop) == 50; });
        CHECK(count == expected_counts[static_cast<std::size_t>(climate)]);
    }
    CHECK(annotated.discover_raw == 0x04030201 && annotated.warehouse_id_raw == 0x1234);
    CHECK(annotated.discovered_by(0) && annotated.discovered_by(9) && !annotated.discovered_by(1));
    CHECK(!annotated.discovered_by(-1) && !annotated.discovered_by(16) && !island.discovered_by(0));

    // INSEL4 keeps its chunks beside it.
    Buf head4;
    put_u16(head4, 2);
    put_u16(head4, 1);
    put_u32(head4, 0);
    const auto old = parse_island(chunk("ANNO", cat({chunk("INSEL4", head4), chunk("GFXID", block(0, 0, 2, 1, {7, 8}, true))})));
    CHECK(old.format == "INSEL4" && old.width == 2 && old.gfx_at(1, 0) == 8);
    CHECK(old.fertility_at(1, 0) == 100);

    // A block outside the island is an error.
    const Buf outside = chunk("ANNO", chunk("INSEL5", cat({head5, chunk("GFXID", block(3, 0, 2, 2, {0, 0, 0, 0}, true))})));
    CHECK(throws<FormatError>([&] { parse_island(outside); }));

    // GFXID: texture, cell column/row (stride 8), rotation.
    const auto cell = decode_gfx(0x17AE);  // texture 23, cell 43 = column 5, row 3, rotation 2
    CHECK(cell.texture == 23 && cell.column == 5 && cell.row == 3 && cell.rotation == 2 && cell.valid);
    CHECK(decode_gfx(0x0024).texture == kSeaTexture);
    // GFXID 0 (far sea) takes its cell from the position: (3, 1) -> column 0, row 1.
    const auto far_sea = terrain_cell(island, 3, 0);
    CHECK(island.gfx_at(3, 0) == 0x1702);  // not far sea: decoded as stored
    CHECK(far_sea.texture == 23 && far_sea.rotation == 2);
    Island sea;
    sea.width = 4;
    sea.height = 2;
    sea.gfx.assign(8, 0);
    const auto c31 = terrain_cell(sea, 3, 1);
    CHECK(c31.texture == kSeaTexture && c31.column == 0 && c31.row == 1 && c31.rotation == 0);
    CHECK(!decode_gfx(0x0D18).valid);  // cell 6: row 6 is outside the 6x6 grid

    // Rotation 1 turns the cell: the field's top-left corner shows the cell's top-right corner.
    const auto uv0 = cell_uvs(decode_gfx(0x0D00));
    const auto uv1 = cell_uvs(decode_gfx(0x0D01));
    CHECK(uv0[0].u == 0.0f && uv0[0].v == 0.0f && uv0[2].u == 1.0f / 6 && uv0[2].v == 1.0f / 6);
    CHECK(uv1[0].u == 1.0f / 6 && uv1[0].v == 0.0f && uv1[1].u == 1.0f / 6 && uv1[1].v == 1.0f / 6);
}


void test_river_surface() {
    Island island;
    island.width = 12;
    island.height = 9;
    constexpr int stride = 13;
    std::vector<float> bed(10 * stride, 48);
    std::vector<bool> coastal(bed.size());
    const auto at = [](int x, int y) { return static_cast<std::size_t>(y * stride + x); };
    // Two turns where the channel passes over a shallow sill near its outlet.
    const std::pair<int, int> route[]{{0, 5}, {1, 5}, {2, 5}, {3, 5}, {4, 5}, {5, 6}, {6, 6}, {7, 6}, {8, 6}};
    const float elevations[]{0, 8, 16, 26, 30, 32, 32, 32, 32};
    for (std::size_t i = 0; i < std::size(route); ++i) {
        const auto [x, y] = route[i];
        bed[at(x, y)] = elevations[i];
        coastal[at(x, y)] = elevations[i] < 28;
    }
    const auto marker = [&](int id, int x, int y, int height) {
        IslandObject record;
        record.id = static_cast<std::uint16_t>(id);
        record.x = x;
        record.y = y;
        record.height = height;
        island.waterways.push_back(record);
    };
    marker(2703, 0, 4, 0);
    marker(2702, 2, 4, 16);
    marker(2701, 5, 5, 32);
    marker(2701, 7, 5, 32);

    // Low terrain near the markers can form an enclosed basin of its own.
    const auto basin = at(5, 2);
    bed[basin] = 32;
    const auto water = river_surface(island, bed, coastal);
    CHECK(water.size() == bed.size());
    const auto start = at(8, 6);
    auto point = start;
    std::size_t steps = 0;
    for (; steps < water.size() && water[point].downstream >= 0; ++steps) {
        const auto next = static_cast<std::size_t>(water[point].downstream);
        CHECK(water[point].level > bed[point] && water[next].level > bed[next]);
        CHECK(water[point].level >= water[next].level && water[point].distance > water[next].distance);
        point = next;
    }
    CHECK(steps >= 6 && point == at(1, 5) && water[point].distance == 0);
    CHECK(water[at(2, 5)].foam > 0 && water[at(3, 4)].level < bed[at(3, 4)]);
    CHECK(water[basin].distance < 0 && water[basin].downstream < 0);
}

void test_river_with_two_mouths() {
    Island island;
    island.width = 25;
    island.height = 15;
    constexpr int stride = 26;
    std::vector<float> bed(16 * stride, 48);
    std::vector<bool> coastal(bed.size());
    const auto at = [](int x, int y) { return static_cast<std::size_t>(y * stride + x); };
    const auto put = [&](int x, int y, float height, bool coast = false) {
        bed[at(x, y)] = height;
        coastal[at(x, y)] = coast;
    };
    for (int x = 1; x <= 23; ++x) put(x, 7, 32);
    for (int y = 8; y <= 12; ++y) put(5, y, 32);
    put(1, 7, 8, true);
    put(2, 7, 16, true);
    put(22, 7, 16, true);
    put(23, 7, 12, true);
    put(15, 7, 38);  // highest bed sample is in an outgoing branch, not at the source

    const auto marker = [&](int x, int y, int height, std::uint16_t id = 2701) {
        IslandObject record;
        record.id = id;
        record.x = x;
        record.y = y;
        record.height = height;
        island.waterways.push_back(record);
    };
    marker(0, 6, 0, 2703);
    marker(22, 6, 0, 2703);
    for (int x = 2; x <= 20; x += 2) marker(x, 6, 32);
    marker(4, 8, 32);
    marker(4, 11, 32);

    const auto water = river_surface(island, bed, coastal);
    CHECK(water.size() == bed.size());
    CHECK(water[at(5, 10)].flow_y < -0.5f);
    CHECK(water[at(3, 7)].flow_x < -0.5f);
    // The nearest outlet is on the left here. The longer branch still draws
    // water to the right from the fork, including this stretch near its start.
    CHECK(water[at(9, 7)].downstream == static_cast<int>(at(8, 7)));
    for (int x = 7; x <= 22; ++x) {
        CHECK(water[at(x, 7)].level > bed[at(x, 7)]);
        CHECK(water[at(x, 7)].flow_x > 0.1f);
    }
    for (const int x : {1, 23}) CHECK(water[at(x, 7)].flow_x == 0);
}

bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

void test_camera() {
    using a1503::app::Camera;
    using a1503::app::Point;
    for (const bool iso : {true, false}) {
        Camera cam;
        cam.isometric = iso;
        cam.zoom = 20;
        cam.center = {30, 40};
        cam.width = 1000;
        cam.height = 700;
        // Screen <-> world round trip.
        const Point s = cam.to_screen(12.5f, 7.25f);
        const Point w = cam.to_world(s.x, s.y);
        CHECK(near(w.x, 12.5f) && near(w.y, 7.25f));
        // The centre of the world is the centre of the screen.
        const Point c = cam.to_screen(30, 40);
        CHECK(near(c.x, 500) && near(c.y, 350));
        // Zooming keeps the ground point under the cursor.
        const Point before = cam.to_world(200, 600);
        cam.zoom_at(1.7f, 200, 600);
        const Point after = cam.to_world(200, 600);
        CHECK(near(before.x, after.x) && near(before.y, after.y));
        CHECK(near(cam.zoom, 34));
        // Panning moves the picture with the mouse.
        const Point p0 = cam.to_screen(10, 10);
        cam.pan(25, -15);
        const Point p1 = cam.to_screen(10, 10);
        CHECK(near(p1.x - p0.x, 25) && near(p1.y - p0.y, -15));
        // Zoom limits.
        cam.zoom_at(1e6f, 0, 0);
        CHECK(cam.zoom == Camera::kMaxZoom);
        cam.zoom_at(1e6f, 200, 600, Camera::kGameZoom);
        CHECK(cam.zoom == Camera::kGameZoom.max);
        const Point at_limit = cam.to_world(200, 600);
        cam.zoom_at(1e-6f, 200, 600, Camera::kGameZoom);
        CHECK(cam.zoom == Camera::kGameZoom.min);
        const Point zoomed_out = cam.to_world(200, 600);
        CHECK(near(at_limit.x, zoomed_out.x) && near(at_limit.y, zoomed_out.y));
        const Point center = cam.center;
        cam.zoom_at(0.8f, 0, 0, Camera::kGameZoom);
        CHECK(cam.zoom == Camera::kGameZoom.min && cam.center.x == center.x && cam.center.y == center.y);
        // A raised point appears higher only in the isometric view.
        const Point ground = cam.to_screen(5, 5);
        const Point raised = cam.to_screen(5, 5, 2);
        CHECK(near(raised.x, ground.x) && near(ground.y - raised.y, iso ? 2 * cam.zoom : 0));
    }
    // Isometric: a field is a diamond twice as wide as high; world x runs to the lower left, y to the
    // lower right (as the game's walls and their corners show).
    Camera iso;
    iso.zoom = 10;
    const Point x_axis = iso.project(1, 0);
    const Point y_axis = iso.project(0, 1);
    CHECK(near(y_axis.x - x_axis.x, 20) && near(x_axis.y + y_axis.y, 10) && x_axis.x < 0 && x_axis.y > 0);

    // Turned views: a clockwise quarter turn shows +y where +x was; four turns are none; round trips
    // and panning hold in every turn; depth grows towards the viewer.
    for (int r = 0; r < 4; ++r) {
        Camera cam;
        cam.rotation = r;
        cam.zoom = 12;
        cam.center = {50, 60};
        cam.width = 800;
        cam.height = 600;
        const Point s = cam.to_screen(41.5f, 77.25f, 0);
        const Point w = cam.to_world(s.x, s.y);
        CHECK(near(w.x, 41.5f) && near(w.y, 77.25f));
        const Point p0 = cam.to_screen(10, 10);
        cam.pan(-30, 12);
        const Point p1 = cam.to_screen(10, 10);
        CHECK(near(p1.x - p0.x, -30) && near(p1.y - p0.y, 12));
        // The field below the screen's middle is in front of the one above it.
        const Point upper = cam.to_world(400, 200);
        const Point lower = cam.to_world(400, 400);
        CHECK(cam.depth(lower.x, lower.y) > cam.depth(upper.x, upper.y));
    }
    Camera turned;
    turned.zoom = 10;
    turned.rotation = 1;
    const Point y_turned = turned.project(0, 1);
    CHECK(near(y_turned.x, x_axis.x) && near(y_turned.y, x_axis.y));
    const Point t = Camera::turn(Point{3, -2}, 4);
    CHECK(near(t.x, 3) && near(t.y, -2));
}

void test_map_navigation() {
    using a1503::app::MinimapDiamond;
    using a1503::app::Point;
    using a1503::app::edge_scroll_vector;
    // The parchment's two triangles aren't a parallelogram. Match their corners and shared diagonal.
    const MinimapDiamond diamond{{{{110, 11}, {245, 75}, {110, 138}, {-20, 75}}}};
    for (const auto uv : {Point{0, 0}, Point{1, 0}, Point{0, 1}, Point{1, 1}, Point{0.5f, 0.5f},
                          Point{0.15f, 0.75f}, Point{0.8f, 0.2f}}) {
        const auto hit = diamond.unproject(diamond.project(uv));
        CHECK(hit && near(hit->x, uv.x) && near(hit->y, uv.y));
    }
    const auto left_tip = diamond.unproject({-20.5f, 75});
    CHECK(left_tip && near(left_tip->x, 1) && near(left_tip->y, 0));
    CHECK(!diamond.unproject({-40, 75}));
    const auto dragged_out = diamond.unproject({-40, 75}, true);
    CHECK(dragged_out && near(dragged_out->x, 1) && near(dragged_out->y, 0));
    CHECK(!diamond.unproject({240, 120}));

    const auto left = edge_scroll_vector({4, 200}, 600, 400, 24);
    const auto near_left = edge_scroll_vector({18, 200}, 600, 400, 24);
    CHECK(left.x < near_left.x && near_left.x < 0 && near(left.y, 0));
    const auto bottom_right = edge_scroll_vector({599, 399}, 600, 400, 24);
    CHECK(bottom_right.x > 0 && bottom_right.y > 0);
    const auto outside = edge_scroll_vector({601, 399}, 600, 400, 24);
    CHECK(near(outside.x, 0) && near(outside.y, 0));
    const auto center = edge_scroll_vector({300, 200}, 600, 400, 24);
    CHECK(near(center.x, 0) && near(center.y, 0));
}

void test_relief() {
    Island island;
    island.width = 4;
    island.height = 3;
    island.gfx.assign(12, 0);
    island.heights = {48, 48, 48, 48,   //
                      48, 48, 64, 80,   //
                      48, 48, 48, 48};
    CHECK(corner_height(island, 3, 1) == 80);
    CHECK(corner_height(island, 4, 1) == 0 && corner_height(island, -1, 0) == 0);  // beyond the island: sea
    // (1,1): flat around except rising to the east -> faces the light, brighter than flat.
    CHECK(corner_light(island, 1, 1) > kFlatLight);
    // (3,1): ground falls to the east (to the sea beyond) -> away from the light, darker.
    CHECK(corner_light(island, 3, 1) < kFlatLight);
    // Flat ground in the middle of a plain.
    Island flat;
    flat.width = 3;
    flat.height = 3;
    flat.gfx.assign(9, 0);
    flat.heights.assign(9, 48);
    CHECK(near(corner_light(flat, 1, 1), kFlatLight));
}


Buf sprite_record(std::uint16_t w, std::uint16_t h, const char* format, std::uint32_t offset, std::uint32_t size) {
    Buf r;
    put_u16(r, w);
    put_u16(r, h);
    put_u16(r, 0);
    put_u16(r, 8);
    Buf name(12, 0);
    std::memcpy(name.data(), format, std::strlen(format));
    r.insert(r.end(), name.begin(), name.end());
    put_u16(r, static_cast<std::uint16_t>(w / 2));
    put_u16(r, static_cast<std::uint16_t>(h - 1));
    put_u32(r, offset);
    put_u32(r, size);
    put_u32(r, 0);
    return r;
}

void test_sprite_overlap() {
    constexpr Rgba red{255,0,0,255}, blue{0,0,255,255}, half_red{255,0,0,128}, empty{};
    const auto z = [](std::uint8_t v) { return Rgba{v,v,v,255}; };
    const OverlapSprite a{{6, 1, {red, red, red, empty, half_red, red}},
                          RgbaImage{6, 1, {z(9), z(30), z(0), empty, z(200), empty}}, 1, 0};
    const OverlapSprite b{{6, 1, {empty, blue, blue, blue, blue, blue}},
                          RgbaImage{6, 1, {empty, z(100), z(0), z(3), z(150), z(10)}}, 3, 0};
    const auto out = compare_sprite_depth(a, b, {.dx = 2, .render = true});
    CHECK(out.left == -1 && out.top == 0 && out.width == 6 && out.height == 1);
    CHECK(out.sheet.width == 13 && out.sheet.height == 3);
    const auto& st = out.stats;
    CHECK(st.only_a == 1 && st.only_b == 1 && st.neither == 0);
    CHECK(st.a_lower == 1 && st.b_lower == 1 && st.tied == 1 && st.missing_depth == 1);
    CHECK(st.low_changes == 1 && st.high_changes == 1 && st.partially_transparent == 1);
    CHECK(st.raw_depth_delta[325] == 1 && st.raw_depth_delta[205] == 1 && st.raw_depth_delta[255] == 1);
    CHECK(out.sheet.pixels[1] == blue && out.sheet.pixels[8] == red);
    CHECK(out.sheet.pixels[9] == blue && out.sheet.pixels[31] == blue);
    CHECK(out.sheet.pixels[30] == (Rgba{128,0,127,255}));
    const auto biased = compare_sprite_depth(a, b, {.dx = 2, .bias = 51});
    CHECK(biased.sheet.pixels.empty() && biased.stats.a_lower == 3 && biased.stats.b_lower == 0);
    CHECK(biased.stats.raw_depth_delta == st.raw_depth_delta);
    const auto signed_probe = compare_sprite_depth(a, b, {.dx = 2, .signed_depth = true, .pixel = std::pair{3, 0}});
    CHECK(signed_probe.probe.has_value());
    if (signed_probe.probe) {
        CHECK((*signed_probe.probe)[0].raw_depth == 200 && (*signed_probe.probe)[0].compared_depth == -56);
        CHECK((*signed_probe.probe)[1].raw_depth == 150 && (*signed_probe.probe)[1].compared_depth == -106);
    }
    CHECK(signed_probe.stats.raw_depth_delta == st.raw_depth_delta);
    auto sign_flip = b;
    sign_flip.depth->pixels[1] = z(255);
    const auto flip = compare_sprite_depth(a, sign_flip, {.dx = 2, .signed_depth = true, .pixel = std::pair{0, 0}});
    CHECK(flip.stats.a_lower == 0 && flip.stats.b_lower == 2);
    CHECK(flip.probe && (*flip.probe)[1].compared_depth == -1);
    const auto off_image = compare_sprite_depth(a, b, {.dx = 2, .pixel = std::pair{-100, 8}});
    CHECK(off_image.probe && (*off_image.probe)[0].colour == empty && !(*off_image.probe)[1].compared_depth);
    auto flat = b;
    flat.depth.reset();
    const auto missing = compare_sprite_depth(a, flat, {.dx = 2}).stats;
    CHECK(missing.missing_depth == 4 && missing.low_changes == 0 && missing.high_changes == 0);
    const auto separate = compare_sprite_depth(a, b, {.dx = -8, .dy = 2});
    CHECK(separate.left == -11 && separate.height == 3 && separate.stats.only_a == 5 && separate.stats.only_b == 5 &&
          separate.stats.neither > 0 && separate.stats.a_lower == 0);
    CHECK(throws<FormatError>([&] { compare_sprite_depth(a, b, {.dx = std::numeric_limits<int>::max()}); }));
    flat.depth = RgbaImage{1, 1, {z(0)}};
    CHECK(throws<FormatError>([&] { compare_sprite_depth(a, flat, {.dx = 2, .render = true}); }));
}

void test_anlagen() {
    Palette pal;
    for (int i = 0; i < 256; ++i) pal.colors[static_cast<std::size_t>(i)] = Rgba{static_cast<std::uint8_t>(i), 0, 0, 255};

    // BSH_RGBZ: 2 bytes per pixel (depth, index), plain counts.
    const auto z = parse_sprite_record(sprite_record(3, 2, "BSH_RGBZ", 0, 0));
    CHECK(z.bytes_per_pixel == 2 && !z.alpha_runs && z.hot_x == 1 && z.hot_y == 1);
    const auto zi = decode_sprite(z, Buf{1, 2, 9, 10, 9, 11, 0xFE, 0, 1, 9, 12, 0xFF}, pal);
    CHECK(zi.pixels[0].a == 0 && zi.pixels[1].r == 10 && zi.pixels[2].r == 11 && zi.pixels[3].r == 12 && zi.pixels[4].a == 0);

    // BSH_RGBAZ: count in bits 0..5, opacity in bits 6..7.
    const auto a = parse_sprite_record(sprite_record(2, 1, "BSH_RGBAZ", 0, 0));
    CHECK(a.alpha_runs && a.bytes_per_pixel == 2);
    const auto ai = decode_sprite(a, Buf{0, 0x41, 0, 7, 0, 0xC1, 0, 8, 0xFF}, pal);
    CHECK(ai.pixels[0].r == 7 && ai.pixels[0].a == 127 && ai.pixels[1].r == 8 && ai.pixels[1].a == 255);
    const Buf packed_depth{0, 0x41, 123, 7, 0, 0xC1, 0, 8, 0xFF};
    const auto depths = decode_sprite_channel(a, packed_depth, SpriteChannel::Depth);
    CHECK(depths.pixels[0] == (Rgba{123, 123, 123, 127}) && depths.pixels[1] == (Rgba{0, 0, 0, 255}));
    const auto opacity = decode_sprite_channel(a, packed_depth, SpriteChannel::Alpha);
    CHECK(opacity.pixels[0] == (Rgba{127, 127, 127, 255}) && opacity.pixels[1] == (Rgba{255, 255, 255, 255}));

    // BSH_RGBAV / BSH_RGBV: 1 byte per pixel.
    const auto v = parse_sprite_record(sprite_record(2, 1, "BSH_RGBAV", 0, 0));
    CHECK(v.alpha_runs && v.bytes_per_pixel == 1);
    CHECK(parse_sprite_record(sprite_record(2, 1, "BSH_RGBV", 0, 0)).bytes_per_pixel == 1);
    CHECK(parse_sprite_record(sprite_record(2, 1, "BSH_RGBWZ", 0, 0)).bytes_per_pixel == 2);
    const auto vi = decode_sprite(v, Buf{1, 0xC1, 5, 0xFF}, pal);
    CHECK(vi.pixels[0].a == 0 && vi.pixels[1].r == 5);
    const Buf packed_opacity{1, 0x81, 5, 0xFF};
    const auto mask = decode_sprite_channel(v, packed_opacity, SpriteChannel::Alpha);
    CHECK(mask.pixels[0] == (Rgba{0, 0, 0, 255}) && mask.pixels[1] == (Rgba{191, 191, 191, 255}));
    CHECK(throws<FormatError>([&] { decode_sprite_channel(v, packed_opacity, SpriteChannel::Depth); }));

    GraphicSet active;
    active.type = kSetOverlay;
    active.frames = 8;
    active.frame_ms = 50;
    CHECK(building_animation(active, true) == BuildingAnimation::Always);
    active.anim_mode = 256;
    CHECK(building_animation(active, true) == BuildingAnimation::Machinery);
    CHECK(building_animation(active, false) == BuildingAnimation::Always);
    active.anim_mode = 512;
    CHECK(building_animation(active, true) == BuildingAnimation::WorkOverlay);
    active.title = "Flagge02";
    CHECK(building_animation(active, false) == BuildingAnimation::CrewFlag);
    active.type = kSetPlant;
    CHECK(building_animation(active, true) == BuildingAnimation::Always);

    // Too long runs are clipped, a missing end marker is accepted.
    const auto clipped = decode_sprite(z, Buf{2, 3, 0, 1, 0, 2, 0, 3}, pal);
    CHECK(clipped.pixels[2].r == 1 && clipped.pixels.size() == 6);
    CHECK(throws<FormatError>([&] { parse_sprite_record(sprite_record(1, 1, "TEX_RGB", 0, 0)); }));

    // Which sprite shows an object.
    CHECK(sprite_index(1, 3, 17) == 0);
    CHECK(sprite_index(4, 2, 9) == 2);
    CHECK(sprite_index(5, 1, 0) == 0 && sprite_index(5, 1, 19) == 4 && sprite_index(5, 0, 9) == 2);
    CHECK(sprite_index(20, 3, 13) == 18);
    CHECK(sprite_index(8, 3, 0) == 3);
    // With the frames from ANIM: rotation after rotation, frames each.
    CHECK(sprite_index(64, 16, 2, 5) == 37);   // river, windmill sails
    CHECK(sprite_index(30, 30, 3, 29) == 29);  // smoke: does not turn
    CHECK(sprite_index(64, 16, 1, 21) == 21);  // frames wrap around
    CHECK(sprite_index(10, 3, 1, 0) == 1);     // count not a multiple of the frames: the rotation
    CHECK(growth_stage(5, 0) == 0 && growth_stage(5, 19) == 4 && growth_stage(5, 8) == 2);
    CHECK(growth_stage(6, 19) == 5 && growth_stage(1, 19) == 0);

    // BSH_ALPHA (shadows): pairs of skip and count without pixel bytes.
    const auto shadow = parse_sprite_record(sprite_record(4, 2, "BSH_ALPHA", 0, 0));
    CHECK(shadow.shadow && shadow.bytes_per_pixel == 0);
    const auto si = decode_sprite(shadow, Buf{1, 2, 1, 0, 0xFE, 0, 1, 3, 0, 0xFF}, pal);
    CHECK(si.pixels[0].a == 0 && si.pixels[1].a == 255 && si.pixels[2].a == 255 && si.pixels[3].a == 0);
    CHECK(si.pixels[4].a == 255 && si.pixels[4].r == 0 && si.pixels[5].a == 0);
    const auto shadow_mask = decode_sprite_channel(shadow, Buf{1, 2, 0xFF}, SpriteChannel::Alpha);
    CHECK(shadow_mask.pixels[0].r == 0 && shadow_mask.pixels[1].r == 255 && shadow_mask.pixels[2].r == 255);
    CHECK(throws<FormatError>([&] { decode_sprite_channel(shadow, Buf{1, 2, 0xFF}, SpriteChannel::Depth); }));
}

void test_island_objects() {
    Buf head5;
    put_u32(head5, 0);
    put_u16(head5, 40);
    put_u16(head5, 4);
    put_u32(head5, 0);
    Buf gel;
    put_u16(gel, 32);
    put_u16(gel, 0);
    gel.push_back(8);
    gel.push_back(4);
    // id 407 with rotation 2, counter 5, height 48, at block field (3, 1).
    put_u16(gel, static_cast<std::uint16_t>(407 | (2 << 14)));
    gel.insert(gel.end(), {5, 48, 3, 1});
    const auto island = parse_island(chunk("ANNO", chunk("INSEL5", cat({head5, chunk("GELAENDE", gel), chunk("PROD2", gel)}))));
    CHECK(island.objects.size() == 1);
    CHECK(island.buildings.size() == 1 && island.buildings[0].id == 407 && island.buildings[0].x == 35);
    const auto& o = island.objects.at(0);
    CHECK(o.id == 407 && o.rotation == 2 && o.counter == 5 && o.height == 48 && o.x == 35 && o.y == 1);
    Buf bad = gel;
    bad[bad.size() - 2] = 9;  // x 9 in a block 8 wide
    CHECK(throws<FormatError>([&] { parse_island(chunk("ANNO", chunk("INSEL5", cat({head5, chunk("GELAENDE", bad)})))); }));
}


void test_scenario() {
    Buf head;
    put_u32(head, 64);
    put_u32(head, 48);
    head.resize(32, 0);
    Buf insel;  // island 4x2 at (10, 20), number 7
    put_u16(insel, 10);
    put_u16(insel, 20);
    put_u16(insel, 4);
    put_u16(insel, 2);
    put_u32(insel, 7);
    insel = cat({insel, chunk("GFXID", block(0, 0, 4, 2, {0x0D00, 0, 0, 0, 0, 0, 0, 0}, true))});
    Buf link;
    put_u16(link, 30);
    put_u16(link, 5);
    put_u16(link, 16);
    put_u16(link, 16);
    put_u32(link, 10);
    const std::string path = "islands\\Polar\\po_080x080_dummy.scp";
    link.insert(link.end(), path.begin(), path.end());
    link.push_back(0);
    const auto scenario = parse_scenario(
        chunk("ANNO", chunk("SCENE", cat({chunk("HEAD", head), chunk("INSEL5", insel), chunk("INSELLNK", link)}))));
    CHECK(scenario.width == 64 && scenario.height == 48);
    CHECK(scenario.islands.size() == 1 && scenario.links.size() == 1);
    const auto& island = scenario.islands[0];
    CHECK(island.x == 10 && island.y == 20 && island.width == 4 && island.height == 2 && island.number == 7);
    CHECK(island.gfx_at(0, 0) == 0x0D00);
    const auto& l = scenario.links[0];
    CHECK(l.x == 30 && l.y == 5 && l.width == 16 && l.path == path && link_climate_folder(l) == "polar");

    Buf far = insel;
    far[0] = 62;  // x 62 + width 4 > 64
    CHECK(throws<FormatError>([&] { parse_scenario(chunk("ANNO", chunk("SCENE", cat({chunk("HEAD", head), chunk("INSEL5", far)})))); }));
}


void test_units() {
    // A SPIELER's data with a ship somewhere inside other mini-chunks.
    Buf data;
    put_u32(data, 0);
    put_u32(data, 3);  // player 3
    auto mini = [](const char* name, const Buf& body) {
        Buf b(6, 0);
        std::memcpy(b.data(), name, std::strlen(name));
        put_u16(b, static_cast<std::uint16_t>(body.size()));
        b.insert(b.end(), body.begin(), body.end());
        return b;
    };
    Buf ship;
    put_u16(ship, 2);
    put_u16(ship, 1502);
    ship.push_back(3);   // player
    ship.push_back(11);  // direction
    put_u16(ship, 0);
    float x = 244.5f;
    float y = 622.5f;
    Buf xy(8);
    std::memcpy(xy.data(), &x, 4);
    std::memcpy(xy.data() + 4, &y, 4);
    ship.insert(ship.end(), xy.begin(), xy.end());
    Buf head = mini("HEAD", Buf(16, 0));
    Buf priv = mini("PRIVAT", mini("NAME", Buf{'A', 'b', 'a', 'r', 'i', 's', 0}));
    ship = cat({ship, head, priv});
    data = cat({data, mini("VOLK", Buf(4, 0)), mini("SCHIFF", ship), mini("SCHIFFX", Buf{1})});
    const auto units = find_units(data);
    CHECK(units.size() == 1);
    const auto& u = units.at(0);
    CHECK(u.kind == UnitKind::Ship && u.figure == 1502 && u.player == 3 && u.direction == 11);
    CHECK(u.x == 244.5f && u.y == 622.5f && u.name == "Abaris");
}

void test_cities() {
    // Territory: a whole block, then a partial one whose stored row is half the field row.
    Buf id3;
    put_u16(id3, 8);
    put_u16(id3, 0);
    put_u16(id3, 16);
    put_u16(id3, 0x4000 | 4);  // rows from field 8
    const Buf rows{0x01, 0, 0, 0, 0, 0, 0, 0x80};
    id3.insert(id3.end(), rows.begin(), rows.end());
    const auto blocks = parse_territory(id3);
    CHECK(blocks.size() == 2 && blocks[0].x == 8 && blocks[0].y == 0 && blocks[0].mask == ~0ull);
    CHECK(blocks[1].x == 16 && blocks[1].y == 8 && blocks[1].mask == ((1ull << 0) | (1ull << 63)));
    City city;
    city.territory = blocks;
    CHECK(city.owns(8, 0) && city.owns(15, 7) && !city.owns(16, 0) && !city.owns(7, 0));
    CHECK(city.owns(16, 8) && !city.owns(17, 8) && city.owns(23, 15) && !city.owns(22, 15));
    Buf cut = id3;
    cut.pop_back();
    CHECK(throws<FormatError>([&] { parse_territory(cut); }));

    // A city in a SPIELER's data, with the long header (0xFF00, then the length).
    auto mini = [](const char* name, const Buf& body) {
        Buf b(6, 0);
        std::memcpy(b.data(), name, std::strlen(name));
        put_u16(b, static_cast<std::uint16_t>(body.size()));
        b.insert(b.end(), body.begin(), body.end());
        return b;
    };
    Buf head2(64, 0);
    std::memcpy(head2.data() + 4, "Plantau", 7);
    Buf content;
    put_u16(content, 1);
    put_u16(content, 655);
    put_u16(content, 476);
    Buf ware;  // stock: ware 0 none, 1 12 t, 2 none
    for (std::uint16_t w = 0; w < 3; ++w) {
        put_u16(ware, w);
        put_u16(ware, w == 1 ? 12 : 0);
        put_u32(ware, 0);
    }
    Buf vk(8, 0);  // first slot empty, then an offer for ware 2
    for (const auto word : std::array<std::uint16_t, 4>{21, 2, 11, 256}) put_u16(vk, word);
    const Buf ek{34, 0, 1, 0, 18, 0, 0, 0, 255};  // one complete entry and an incomplete record
    Buf entry1;  // a house at (3, 4), a market at (9, 1) with warehouse 2
    put_u16(entry1, 3);
    put_u16(entry1, 4);
    entry1 = cat({entry1, mini("SLICE", Buf(7, 0))});  // bad size, ignored
    Buf entry2;
    put_u16(entry2, 9);
    put_u16(entry2, 1);
    entry2 = cat({entry2, mini("KONTID", Buf{2, 0})});
    const Buf crew_head = mini("HEAD", Buf(16, 0));
    const Buf carried = mini("ENTRY", cat({Buf{13, 0, 201, 2, 0, 0}, crew_head}));
    const Buf carrier = mini("ENTRY", cat({Buf{12, 0, 198, 2, 1, 0}, crew_head,
                                          mini("PRIVAT", mini("CREW", carried))}));
    Buf entry3{7, 0, 8, 0};
    Buf slice;
    put_u32(slice, std::bit_cast<std::uint32_t>(-0.5f));
    put_u32(slice, std::bit_cast<std::uint32_t>(2.75f));
    entry3 = cat({entry3, mini("CREW", cat({mini("ENTRY", Buf(5, 0)), carrier})), mini("SLICE", slice)});
    const Buf prod = cat({mini("ENTRY", entry1), mini("ENTRY", entry2), mini("ENTRY", entry3)});
    content = cat({content, mini("HEAD2", head2), mini("ID3", id3), mini("WARE", ware), mini("VK", vk), mini("EK", ek),
                   mini("PROD", prod), mini("STAT2", Buf(4, 0))});
    Buf stadt(6, 0);
    std::memcpy(stadt.data(), "STADT2", 6);
    put_u16(stadt, 0xFF00);
    put_u16(stadt, static_cast<std::uint16_t>(content.size()));
    stadt = cat({stadt, content});
    Buf data;
    put_u32(data, 0);
    put_u32(data, 2);
    for (int i = 0; i < 2; ++i) data = cat({data, mini(i ? "SEL_1" : "SEL_0", Buf(4, 0))});
    data = cat({data, stadt, mini("MP", Buf(2, 0))});
    const auto cities = find_cities(data, 2);
    CHECK(cities.size() == 1);
    const auto& c = cities.at(0);
    CHECK(c.player == 2 && c.number == 1 && c.x == 655 && c.y == 476 && c.name == "Plantau" && c.territory.size() == 2);
    CHECK(c.stock == std::vector<int>({0, 12, 0}));
    CHECK(c.sells.size() == 1 && c.buys.size() == 1);
    const auto& sale = c.sells.at(0);
    const auto& purchase = c.buys.at(0);
    CHECK(sale.ware == 2 && sale.first_word == 21 && sale.third_word == 11 && sale.fourth_word == 256);
    CHECK(purchase.ware == 1 && purchase.first_word == 34 && purchase.third_word == 18 && purchase.fourth_word == 0);
    CHECK(c.buildings.size() == 3 && c.buildings[0].x == 3 && c.buildings[0].y == 4 && c.buildings[0].warehouse == 0);
    CHECK(c.buildings[1].x == 9 && c.buildings[1].y == 1 && c.buildings[1].warehouse == 2);
    CHECK(c.buildings[0].crew.empty() && !c.buildings[0].slice);
    const auto& garrison = c.buildings.at(2);
    CHECK(garrison.x == 7 && garrison.y == 8 && garrison.crew.size() == 1);
    CHECK(garrison.slice && (*garrison.slice)[0] == -0.5f && (*garrison.slice)[1] == 2.75f);
    const auto& member = garrison.crew.at(0);
    CHECK(member.number == 12 && member.figure == 710 && member.third_word == 1 && member.crew.size() == 1);
    CHECK(member.crew.at(0).number == 13 && member.crew.at(0).figure == 713 && member.crew.at(0).crew.empty());

    // Preserve the stored player byte even when it has no known colour mapping.
    Buf world_head;
    put_u32(world_head, 64);
    put_u32(world_head, 64);
    for (const std::uint8_t raw : {std::uint8_t{0}, std::uint8_t{3}, std::uint8_t{19}}) {
        Buf player_head(80, 0);
        player_head[0] = 8;
        player_head[76] = raw;
        Buf player;
        put_u32(player, 0);
        put_u32(player, 7);
        const auto scenario = parse_scenario(chunk("ANNO", chunk("SCENE", cat({
            chunk("HEAD", world_head), chunk("SPIELER", cat({player, mini("HEAD", player_head)})),
        }))));
        CHECK(scenario.players.size() == 1 && scenario.players[0].number == 7);
        CHECK(scenario.players[0].raw_colour == raw && scenario.players[0].colour == (raw == 3 ? 2 : -1));
    }

    // Ware names: uint16 id and a German name each; the installation's names replace those not UNUSED.
    Buf types;
    std::uint16_t id = 0;
    for (const char* name : {"UNUSED", "EISENERZ", "UNUSED", "NAHRUNG"}) {
        put_u16(types, id++);
        types.insert(types.end(), name, name + std::strlen(name));
        types.push_back(0);
    }
    const auto ware_types = parse_ware_types(types);
    CHECK(ware_types == std::vector<std::string>({"UNUSED", "EISENERZ", "UNUSED", "NAHRUNG"}));
    const auto texts = TextFile::parse("[WARE_ROHSTOFF]\r\nIron ore\r\n[WARE_BEDARF]\r\nFood\r\n");
    CHECK(ware_display_names(ware_types, texts) == std::vector<std::string>({"UNUSED", "Iron ore", "UNUSED", "Food"}));
    types[2 + 7] = 5;  // the second id is not 1
    CHECK(throws<FormatError>([&] { parse_ware_types(types); }));

    // Player colour on flags: pure greens take the colour, keeping their brightness.
    Palette palette;
    for (int i = 0; i < 20; ++i) palette.colors[static_cast<std::size_t>(i)] = Rgba{0, static_cast<std::uint8_t>(100 + i * 5), 8, 255};
    palette.colors[30] = Rgba{60, 200, 70, 255};  // a leaf: not player colour
    CHECK(is_player_palette(palette));
    const auto red = with_player_colour(palette, 255, 0, 0);
    CHECK(red.colors[0].r == 100 && red.colors[0].g == 0 && red.colors[30].g == 200);
    palette.colors[5] = palette.colors[6] = palette.colors[7] = palette.colors[8] = palette.colors[9] = Rgba{90, 90, 90, 255};
    CHECK(!is_player_palette(palette));  // 15 greens are not enough
}

void test_fonts() {
    // A font with two glyphs, 'x' (2 wide) and 'H' (3 wide, its pixels one column wider), 3 rows.
    Buf head;
    put_u16(head, 11);
    put_u16(head, 17);
    head.resize(16, 0);
    Buf body;
    const Buf x_glyph{0, 2, 1, 2, 0xFE, 0, 1, 1, 0xFE, 1, 1, 3, 0xFF};  // row 0 "12", row 1 "1", row 2 " 3"
    const Buf h_glyph{0, 4, 2, 1, 1, 3, 0xFE, 0xFE, 0xFF};               // row 0 "2113", rows 1-2 empty
    for (int code = 0; code < 256; ++code) {
        const Buf* data = code == 'x' ? &x_glyph : code == 'H' ? &h_glyph : nullptr;
        put_u32(head, data ? (code == 'x' ? 2u : 3u) : 0u);
        put_u32(head, data ? static_cast<std::uint32_t>(data->size()) : 0u);
    }
    body = cat({h_glyph, x_glyph});  // in code order: 'H' (72) before 'x' (120)
    const auto font = parse_font(chunk("CHARSET", cat({chunk("HEAD", head), chunk("BODY", body)})));
    CHECK(font.height == 3 && font.head_a == 11 && font.head_b == 17 && font.has('x') && !font.has('y'));
    const auto& x = font.glyphs['x'];
    CHECK(x.advance == 2 && x.width == 2 && x.pixels == Buf({1, 2, 1, 0, 0, 3}));
    const auto& h = font.glyphs['H'];
    CHECK(h.advance == 3 && h.width == 4 && h.pixels[3] == kFontShadow);
    CHECK(font.baseline == 2 && font.cap_top == 0);  // 'x' has ink in rows 0-1; 'H' starts at row 0
    Buf bad = x_glyph;
    bad[2] = 7;  // no such pixel
    CHECK(throws<FormatError>([&] { parse_font(chunk("CHARSET", cat({chunk("HEAD", head), chunk("BODY", cat({h_glyph, bad}))}))); }));

    // Windows-1252 and back.
    const std::string latin = "Gr\xF6\xDF" "e \x80 \x96";
    CHECK(cp1252_to_utf8(latin) == "Größe € –" && utf8_to_cp1252("Größe € –") == latin);
    CHECK(utf8_to_cp1252("\xE2\x98\x83") == "?");  // a snowman has no code
}

void test_bgruppen() {
    const auto b = parse_bgruppen(
        "[WAREN]\r\n  Id:\t\tEISENERZ\r\n  Preis:    15\r\n  PreisLevel: 0, -5, 12 ; raw\r\n"
        "\r\n  Id: GOLD ; ore\r\n  Preis: 50\r\n  PreisLevel: 0,bad,9\r\n"
        "[BGRUPPE]\r\n;=====\r\n  BGruppeNr:  PIONIER\r\n  Wohnmax:    8\r\n  Ware: NAHRUNG\r\n  Menge: 1.0\r\n"
        "  BGruppeNr: SIEDLER\r\n  Wohnmax: 15\r\n[BAUSTUFEN]\r\n  Stufe: INFRA_EVER, 0, 0\r\n");
    CHECK(b.prices.size() == 2 && b.prices.at("EISENERZ") == 15 && b.prices.at("GOLD") == 50);
    CHECK(b.classes.size() == 2 && b.find_class("SIEDLER") && b.find_class("SIEDLER")->max_inhabitants == 15);
    CHECK(!b.find_class("ADEL"));
    CHECK(b.retail_price_levels.size() == 1);
    CHECK(b.retail_price_levels.at("EISENERZ") == (std::array<int, 3>{0, -5, 12}));
}


void test_construction() {
    AnlageInfo house;
    house.id = 501;
    house.size_x = 3;
    house.size_y = 2;
    house.infra_min = "INFRA_EVER";
    house.kind = "PIONIER";
    const auto f0 = footprint(house, 5, 6, 0);
    const auto f1 = footprint(house, 5, 6, 1);
    CHECK(f0.width == 3 && f0.height == 2 && f1.width == 2 && f1.height == 3 && f1.contains(6, 8) && !f1.contains(7, 6));

    AnlageInfo tree;
    tree.id = 104;
    tree.ware = "BAUM";
    tree.kind = "ROHSTOFF";
    AnlageInfo rock;
    rock.id = 1573;
    rock.kind = "FELSEN";
    rock.sprites[0].push_back(SpriteInfo{});
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        return id == 501 ? &house : id == 104 ? &tree : id == 1573 ? &rock : nullptr;
    };
    Island island;
    island.width = 12;
    island.height = 10;
    island.gfx.assign(120, 0);
    island.heights.assign(120, 48);
    island.heights[static_cast<std::size_t>(0 * 12 + 11)] = 64;  // a hill at (11, 0)
    island.heights[static_cast<std::size_t>(9 * 12 + 0)] = 16;   // the beach at (0, 9)
    island.objects.push_back(IslandObject{104, 0, 0, 48, 2, 2});  // a tree
    island.objects.push_back(IslandObject{1573, 0, 0, 48, 8, 5}); // a rock

    auto check = check_placement(island, lookup, house, 1, 1, 0);
    CHECK(check.ok() && check.cleared.size() == 1);               // the tree goes
    CHECK(check_placement(island, lookup, house, 7, 4, 0).refusal == Refusal::Rocks);
    CHECK(check_placement(island, lookup, house, 9, 0, 0).refusal == Refusal::NotLevel);
    CHECK(check_placement(island, lookup, house, 0, 8, 0).refusal == Refusal::Water);
    CHECK(check_placement(island, lookup, house, 10, 8, 0).refusal == Refusal::OutsideIsland);
    place_building(island, 501, 1, 1, 0, check);
    CHECK(island.buildings.size() == 1 && island.objects.size() == 1 && island.buildings[0].height == 48);
    CHECK(check_placement(island, lookup, house, 2, 2, 1).refusal == Refusal::Occupied);
    CHECK(check_placement(island, lookup, house, 4, 1, 0).ok());

    // Shore buildings: a 4x4 warehouse on an island whose rows 0..5 are beach (48), rows 6..11 sea,
    // with a hill at (11, 4). Its sea side: +y for rotation 0, -y for 2.
    AnlageInfo kontor;
    kontor.id = 1302;
    kontor.size_x = 4;
    kontor.size_y = 4;
    kontor.infra_min = "INFRA_EVER";
    kontor.kind = "KONTOR";
    AnlageInfo pier = kontor;
    pier.id = 2529;
    pier.kind = "PIER";
    pier.size_x = pier.size_y = 1;
    const ObjectLookup shore_lookup = [&](std::uint16_t id) -> const AnlageInfo* { return id == 1302 ? &kontor : id == 2529 ? &pier : nullptr; };
    Island shore;
    shore.width = 12;
    shore.height = 12;
    shore.gfx.assign(144, 0);
    shore.heights.assign(144, 48);
    for (int y = 6; y < 12; ++y) {
        for (int x = 0; x < 12; ++x) shore.heights[static_cast<std::size_t>(y * 12 + x)] = 24;
    }
    shore.heights[static_cast<std::size_t>(4 * 12 + 11)] = 64;
    CHECK(is_shore_building(kontor) && !is_shore_building(pier) && is_coastal(pier));
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 4, 0).ok());                           // 2 rows beach, 2 sea
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 3, 0).ok());                           // 3 rows beach, 1 sea
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 6, 0).ok());                           // in the shallows, backed onto the beach
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 2, 0).refusal == Refusal::Shore);       // front row on land
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 7, 0).refusal == Refusal::Shore);       // no land behind it
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 4, 2).refusal == Refusal::Shore);       // facing the land
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 4, 1).refusal == Refusal::Shore);       // facing along the coast
    CHECK(check_placement(shore, shore_lookup, kontor, 8, 4, 0).refusal == Refusal::NotLevel);    // the hill
    CHECK(check_placement(shore, shore_lookup, pier, 3, 7, 0).refusal == Refusal::Pier);
    shore.heights[static_cast<std::size_t>(9 * 12 + 1)] = 48;                                    // an islet in front
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 6, 0).refusal == Refusal::Shore);
    CHECK(check_placement(shore, shore_lookup, kontor, 0, 3, 2).refusal == Refusal::Shore);
}


void test_roads_and_costs() {
    // Road pieces 1..5 of one kind: straight 1, 2; end 3; curve 4; tee 5; cross 6.
    std::map<std::uint16_t, AnlageInfo> objects;
    const std::pair<std::uint16_t, const char*> pieces[] = {
        {1, "Feldweg01"}, {2, "Feldweg02"}, {3, "Feldweg Endstueck"}, {4, "FeldwegKurve01"}, {5, "FeldwegTKreuzung01"}, {6, "FeldwegKreuzung01"}};
    for (const auto& [id, title] : pieces) {
        AnlageInfo o;
        o.id = id;
        o.kind = "STRASSE";
        o.title = title;
        o.infra_min = "INFRA_EVER";
        objects[id] = o;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const auto kind = road_kind(1, lookup, {1, 2, 3, 4, 5, 6});
    CHECK(kind.complete() && kind.straight.size() == 2 && kind.end == 3 && kind.curve == 4 && kind.tee == 5 && kind.cross == 6);
    CHECK(road_piece(kind, 0b0001, 0, 0).id == 3 && road_piece(kind, 0b1000, 0, 0).rotation == 1);
    CHECK(road_piece(kind, 0b0110, 0, 0).id == 4 && road_piece(kind, 0b0110, 0, 0).rotation == 3);
    CHECK(road_piece(kind, 0b1011, 0, 0).id == 5 && road_piece(kind, 0b1011, 0, 0).rotation == 1);
    CHECK(road_piece(kind, 0b1010, 0, 0).rotation == 3 && kind.contains(road_piece(kind, 0b1010, 3, 4).id));

    Island island;
    island.width = 8;
    island.height = 8;
    island.gfx.assign(64, 0);
    island.heights.assign(64, 48);
    // An L: (1,1) (2,1) (3,1) then down (3,2) (3,3).
    for (const auto& [x, y] : {std::pair{1, 1}, {2, 1}, {3, 1}, {3, 2}, {3, 3}}) {
        const auto check = check_placement(island, lookup, objects[1], x, y, 0);
        CHECK(check.ok());
        place_road(island, lookup, kind, x, y, check);
    }
    auto piece_at = [&](int x, int y) {
        for (const auto& b : island.buildings) {
            if (b.x == x && b.y == y) return std::pair<int, int>{b.id, b.rotation};
        }
        return std::pair<int, int>{0, 0};
    };
    CHECK(piece_at(1, 1) == (std::pair<int, int>{3, 0}));  // end, its neighbour at +x
    CHECK(piece_at(2, 1).second == 0 && kind.contains(static_cast<std::uint16_t>(piece_at(2, 1).first)));
    CHECK(piece_at(3, 1) == (std::pair<int, int>{4, 3}));  // curve: neighbours at -x and +y
    CHECK(piece_at(3, 3) == (std::pair<int, int>{3, 1}));  // end, its neighbour at -y
    CHECK(island.buildings.size() == 5);

    // Costs.
    AnlageInfo farm;
    farm.build_gold = 100;
    farm.build_materials = {2, 3, 0, 0};
    const std::array<int, 4> wares{41, 42, 43, 44};
    std::vector<int> stock(60, 0);
    stock[42] = 5;
    CHECK(missing_for(costs(farm), 40, stock, wares) == "60 gold, 2 tools");
    stock[41] = 2;
    CHECK(missing_for(costs(farm), 100, stock, wares).empty());
    CHECK(material_wares({"UNUSED", "WERKZEUG", "HOLZ"})[1] == 2 && material_wares({"HOLZ"})[3] == -1);
}


void test_road_line() {
    AnlageInfo road;
    road.id = 2520;
    road.kind = "STRASSE";
    road.title = "Feldweg01";
    road.infra_min = "INFRA_EVER";
    road.build_gold = 3;
    AnlageInfo house;
    house.id = 501;
    house.kind = "PIONIER";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        if (id == house.id) return &house;
        return id == road.id ? &road : nullptr;
    };
    const std::vector<std::string> wares;
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.heights.assign(64, 48);
    island.buildings = {{2520, 0, 0, 48, 1, 1}, {501, 0, 0, 48, 4, 1}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 13;
    const World world{islands, cities, players, wares};
    auto other_islands = islands;
    auto other_cities = cities;
    auto other_players = players;
    const World other{other_islands, other_cities, other_players, wares};

    const auto preview = preview_road_line(world, lookup, {}, 2520, 0, 1, 1, 5, 3);
    CHECK(preview.fields.size() == 7 && preview.actions.size() == 2 && preview.refusal == Refusal::Occupied);
    CHECK(preview.fields[0].state == RoadLineState::Existing && preview.fields[1].state == RoadLineState::New &&
          preview.fields[3].state == RoadLineState::Blocked && preview.fields.back().state == RoadLineState::Blocked);
    CHECK(preview.cost.gold == 6 && players[0].money == 13 && island.buildings.size() == 2);
    const auto alternate = preview_road_line(world, lookup, {}, 2520, 0, 1, 1, 5, 3, true);
    CHECK(alternate.actions.size() == 4 && alternate.refusal == Refusal::TooExpensive && alternate.cost.gold == 12);
    CHECK(alternate.fields[1].x == 1 && alternate.fields[1].y == 2);

    const auto built = build_road_line(world, lookup, {}, 2520, 0, 1, 1, 5, 3, true);
    CHECK(built.actions == alternate.actions && players[0].money == 1);
    CHECK(building_covering(island, lookup, 3, 3).has_value() && !building_covering(island, lookup, 4, 3).has_value());
    CHECK(demolish(world, lookup, {}, 0, 2, 3).ok);
    auto history = built.actions;
    history.push_back({Action::Kind::Demolish, 0, 0, 2, 3});
    std::string scenario;
    const auto parsed = parse_savegame(format_savegame("test.sze", history), scenario);
    CHECK(replay(other, lookup, {}, parsed) == history.size());
    CHECK(!building_covering(other_islands[0], lookup, 2, 3).has_value() &&
          building_covering(other_islands[0], lookup, 3, 3).has_value() && other_players[0].money == 1);
}

void test_clear_area() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware] : {
             std::tuple<std::uint16_t, const char*, const char*>{501, "PIONIER", ""},
             {2520, "STRASSE", ""}, {105, "ROHSTOFF", "BAUM"}, {712, "ROHSTWACHS", ""},
             {401, "FELSEN", ""}, {11, "ROHSTOFF", "FISCH"}}) {
        auto& info = objects[id];
        info.id = id;
        info.kind = kind;
        info.ware = ware;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares;
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.heights.assign(64, 48);
    island.buildings = {{501, 0, 0, 48, 1, 1}, {2520, 0, 0, 48, 2, 1}, {712, 0, 0, 48, 4, 1}};
    island.objects = {{105, 0, 0, 48, 3, 1}, {105, 0, 0, 48, 3, 1}, {401, 0, 0, 48, 2, 2},
                      {105, 0, 0, 48, 5, 1}, {105, 0, 0, 48, 5, 3}, {11, 0, 0, 0, 3, 2}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~(1ull << 13)}};  // (5,1) is outside the city
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 100;
    const World world{islands, cities, players, wares};
    auto original_islands = islands;
    auto original_cities = cities;
    auto original_players = players;
    const World restored{original_islands, original_cities, original_players, wares};

    const Footprint selection{1, 1, 5, 2};
    CHECK(preview_clear_area(world, lookup, 0, selection).size() == 3);
    CHECK(island.objects.size() == 6 && island.buildings.size() == 3);
    CHECK(clear_area(world, lookup, {}, 0, selection).size() == 3);
    CHECK(island.objects.size() == 4 && island.buildings.size() == 1 && island.buildings[0].id == 501);
    CHECK(!check_demolish(world, lookup, 0, 5, 1).ok);
    CHECK(!check_demolish(world, lookup, 0, 2, 2).ok && !check_demolish(world, lookup, 0, 3, 2).ok);
    CHECK(demolish(world, lookup, {}, 0, 5, 3).ok && island.objects.size() == 3 && players[0].money == 100);

    Action clear{Action::Kind::ClearArea, 0, 0, 5, 2};
    clear.end_x = 1;
    clear.end_y = 1;
    const std::vector<Action> actions{clear, {Action::Kind::Demolish, 0, 0, 5, 3}};
    std::string scenario;
    EconomyRules version;
    const auto save = format_savegame("test.sze", actions, EconomyRules::Pastures);
    const auto parsed = parse_savegame(save, scenario, &version);
    CHECK(parsed == actions && version == EconomyRules::Pastures && save.starts_with("a1503-save 10\n"));
    CHECK(replay(restored, lookup, {}, parsed) == 2 && original_islands[0].objects.size() == 3 &&
          original_islands[0].buildings.size() == 1 && original_players[0].money == 100);
}

void test_planting_area() {
    AnlageInfo field;
    field.id = 708;
    field.kind = "ROHSTWACHS";
    field.infra_min = "INFRA_EVER";
    field.build_gold = 4;
    AnlageInfo road;
    road.id = 2520;
    road.kind = "STRASSE";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        if (id == field.id) return &field;
        return id == road.id ? &road : nullptr;
    };
    const std::vector<std::string> wares;
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.heights.assign(64, 48);
    island.buildings = {{2520, 0, 0, 48, 2, 1}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~(1ull << 19)}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 11;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};
    const Footprint rectangle{1, 1, 3, 2};
    const auto preview = preview_plant_area(world, lookup, {}, 708, 0, rectangle);
    CHECK(preview.actions.size() == 2 && preview.skipped == 4 && preview.cost.gold == 8);
    CHECK(island.buildings.size() == 1 && players[0].money == 11);
    const auto planted = plant_area(world, lookup, {}, 708, 0, rectangle);
    CHECK(planted.actions == preview.actions && players[0].money == 3 && island.buildings.size() == 3);
    CHECK(island.buildings[0].id == 2520 && island.buildings[1].x == 1 && island.buildings[2].x == 3);
    CHECK(replay(restored, lookup, {}, planted.actions) == planted.actions.size() &&
          saved_islands[0].buildings.size() == 3 && saved_players[0].money == 3);
    CHECK(plant_area(world, lookup, {}, 2520, 0, rectangle).refusal == Refusal::NotABuilding);
}

void test_piers() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, title] : {
             std::tuple<std::uint16_t, const char*, const char*>{2520, "STRASSE", "Feldweg01"},
             {2500, "STRASSE", "Pflasterstrasse01"}, {2529, "PIER", "HolzPier01"}, {2509, "PIER", "SteinPier01"}}) {
        auto& info = objects[id];
        info.id = id;
        info.kind = kind;
        info.title = title;
        info.infra_min = "INFRA_EVER";
    }
    objects[2529].build_gold = 5;
    objects[2529].build_materials[1] = 1;
    objects[2509].build_gold = 10;
    objects[2509].build_materials[2] = 1;
    const auto lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto at = objects.find(id);
        return at == objects.end() ? nullptr : &at->second;
    };
    const std::vector<std::uint16_t> ids{2500, 2509, 2520, 2529};
    std::vector<Island> islands(1);
    auto& island = islands[0];
    island.width = island.height = 8;
    island.heights.assign(64, 0);
    std::fill_n(island.heights.begin(), 32, 48);
    island.buildings = {{2520, 0, 0, 48, 2, 3}, {2500, 0, 0, 48, 5, 3}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {0, 2, 1};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 50;
    const std::vector<std::string> wares{"UNUSED", "HOLZ", "ZIEGEL"};
    const World world{islands, cities, players, wares};
    auto replay_islands = islands;
    auto replay_cities = cities;
    auto replay_players = players;
    const World restored{replay_islands, replay_cities, replay_players, wares};

    CHECK(check_build(world, lookup, objects[2520], 0, 2, 6, 0).placement.refusal == Refusal::Pier);
    const auto preview = check_build(world, lookup, objects[2520], 0, 2, 4, 0);
    CHECK(preview.ok() && preview.id == 2529 && preview.placement.pier_rotation == 1);
    CHECK(build(world, lookup, ids, 2520, 0, 2, 4, 0).ok());
    CHECK(build(world, lookup, ids, 2520, 0, 2, 5, 0).ok());
    CHECK(check_build(world, lookup, objects[2520], 0, 2, 6, 0).placement.refusal == Refusal::TooExpensive);
    CHECK(build(world, lookup, ids, 2500, 0, 5, 4, 0).id == 2509);
    CHECK(island.buildings.size() == 5 && island.buildings.back().id == 2509 && island.buildings.back().height == 48);
    CHECK(island.buildings[3].id == 2529 && island.buildings[3].height == 48 && island.buildings[3].rotation == 1);
    CHECK(island.height_at(2, 5) == 0 && players[0].money == 30 && cities[0].stock[1] == 0 && cities[0].stock[2] == 0);
    CHECK(demolish(world, lookup, ids, 0, 2, 5).ok);

    const std::vector<Action> actions{{Action::Kind::Build, 2529, 0, 2, 4, 1}, {Action::Kind::Build, 2529, 0, 2, 5, 1},
                                      {Action::Kind::Build, 2509, 0, 5, 4, 1}, {Action::Kind::Demolish, 0, 0, 2, 5}};
    std::string scenario;
    CHECK(replay(restored, lookup, ids, parse_savegame(format_savegame("test.sze", actions), scenario)) == actions.size());
    CHECK(replay_islands[0].buildings.size() == island.buildings.size() &&
          replay_cities[0].stock == cities[0].stock && replay_players[0].money == players[0].money);
}

void test_bridges() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const std::uint16_t id : std::array<std::uint16_t, 4>{2518, 2519, 2536, 2537}) {
        auto& info = objects[id];
        info.id = id;
        info.kind = "BRUECKE";
        info.infra_min = "INFRA_EVER";
        info.build_gold = id == 2537 ? 20 : 15;
        info.build_materials[1] = 1;
    }
    auto& road = objects[2520];
    road.id = 2520;
    road.kind = "STRASSE";
    road.title = "Feldweg01";
    road.infra_min = "INFRA_EVER";
    const auto lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto at = objects.find(id);
        return at == objects.end() ? nullptr : &at->second;
    };
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = land.height = 8;
    land.heights.assign(64, 48);
    for (int x = 3; x <= 5; ++x) land.heights[static_cast<std::size_t>(3 * 8 + x)] = 32;
    land.buildings = {{2520, 0, 0, 48, 2, 3}, {2520, 0, 0, 48, 6, 3}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {0, 3};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 100;
    const std::vector<std::string> wares{"UNUSED", "HOLZ"};
    const std::vector<std::uint16_t> ids{2518, 2519, 2520, 2536, 2537};
    const World world{islands, cities, players, wares};
    auto replay_islands = islands;
    auto replay_cities = cities;
    auto replay_players = players;
    const World restored{replay_islands, replay_cities, replay_players, wares};

    const auto stroke = preview_road_line(world, lookup, ids, 2520, 0, 2, 3, 7, 3);
    CHECK(stroke.refusal == Refusal::None && stroke.fields.size() == 6 && stroke.actions.size() == 2);
    CHECK(stroke.actions.size() == 2 && stroke.fields.size() == 6 && stroke.actions.front().id == 2536 &&
          stroke.actions.front().rotation == 2 && stroke.cost.gold == 50 && stroke.fields[2].deck == 48 &&
          land.built_bridges.empty() && cities[0].stock[1] == 3);
    CHECK(check_build(world, lookup, objects[2518], 0, 3, 3, 0).placement.refusal == Refusal::Bridge);
    CHECK(check_build(world, lookup, objects[2518], 0, 3, 3, 2).ok());
    land.heights[30] = 64;  // the far bank is too high
    CHECK(check_build(world, lookup, objects[2518], 0, 3, 3, 2).placement.refusal == Refusal::Bridge);
    land.heights[30] = 48;
    cities[0].territory[0].mask &= ~(1ull << 30);
    CHECK(check_build(world, lookup, objects[2518], 0, 3, 3, 2).placement.refusal == Refusal::NotYourLand);
    cities[0].territory[0].mask |= 1ull << 30;
    land.buildings.push_back({2520, 0, 0, 32, 4, 3});
    CHECK(build(world, lookup, ids, 2520, 0, 3, 3, 0).placement.refusal == Refusal::Occupied);
    CHECK(land.buildings.size() == 3 && land.built_bridges.empty() && players[0].money == 100);
    land.buildings.pop_back();
    players[0].money = 49;
    CHECK(build(world, lookup, ids, 2520, 0, 3, 3, 0).placement.refusal == Refusal::TooExpensive);
    CHECK(land.buildings.size() == 2 && land.built_bridges.empty() && cities[0].stock[1] == 3 && players[0].money == 49);
    players[0].money = 100;

    const auto built = build(world, lookup, ids, 2520, 0, 3, 3, 0);
    CHECK(built.ok() && built.id == 2536 && built.bridge.size() == 3 && built.bridge_cost.gold == 50);
    CHECK(land.built_bridges.size() == 1 && land.buildings[2].rotation == 2 && land.buildings[3].id == 2537 &&
          land.buildings[3].height == 48 && land.buildings[4].rotation == 0);
    CHECK(players[0].money == 50 && cities[0].stock[1] == 0 && land.height_at(4, 3) == 32);
    CHECK(road_neighbours(land, lookup, 2, 3) == 1 && road_neighbours(land, lookup, 6, 3) == 4);
    CHECK(check_demolish(world, lookup, 0, 4, 3).bridge.has_value());
    CHECK(demolish(world, lookup, ids, 0, 4, 3).ok && land.buildings.size() == 2 && land.built_bridges.empty());
    CHECK(road_neighbours(land, lookup, 2, 3) == 0);

    const std::vector<Action> actions{{Action::Kind::Build, 2536, 0, 3, 3, 2},
                                      {Action::Kind::Demolish, 0, 0, 4, 3}};
    std::string scenario;
    const auto parsed = parse_savegame(format_savegame("test.sze", actions), scenario);
    CHECK(replay(restored, lookup, ids, {parsed.front()}) == 1 && replay_islands[0].built_bridges.size() == 1);
    CHECK(replay(restored, lookup, ids, {parsed.back()}) == 1 && replay_islands[0].built_bridges.empty());
    CHECK(replay_islands[0].buildings.size() == land.buildings.size() && replay_cities[0].stock == cities[0].stock &&
          replay_players[0].money == players[0].money);
}

void test_stone_bridge_research() {
    const auto classes = parse_bgruppen(
        "[BGRUPPE]\nBGruppeNr: PIONIER\nWohnmax: 8\nBGruppeNr: SIEDLER\nWohnmax: 15\n"
        "BGruppeNr: BUERGER\nWohnmax: 200\n[BAUSTUFEN]\n"
        "Stufe: INFRA_STUFE_2E, 1, 170\nStufe: INFRA_STUFE_3B, 2, 200\n"
        "Wissen: INFRA_STUFE_2E, 25\nWissen: INFRA_STUFE_3B, 50\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    const auto add = [&](std::uint16_t id, const char* kind, const char* title) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.title = title;
        object.infra_min = "INFRA_EVER";
    };
    add(540, "BUERGER", "House");
    add(1318, "SCHULE", "School");
    add(2500, "STRASSE", "Pflasterstrasse01");
    add(2509, "PIER", "SteinPier01");
    for (const auto id : {std::uint16_t{2516}, std::uint16_t{2517}}) {
        add(id, "BRUECKE", "Stone bridge");
        objects[id].infra_min = "INFRA_STUFE_FORSCH";
        objects[id].build_gold = 25;
        objects[id].build_materials[2] = 1;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto at = objects.find(id);
        return at == objects.end() ? nullptr : &at->second;
    };
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = land.height = 8;
    land.heights.assign(64, 48);
    for (int x = 3; x <= 5; ++x) land.heights[static_cast<std::size_t>(3 * 8 + x)] = 32;
    land.buildings = {{540, 0, 0, 48, 0, 0}, {1318, 0, 0, 48, 1, 1}, {2500, 0, 0, 48, 2, 3}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {0, 3};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 300;
    const std::vector<std::string> wares{"UNUSED", "ZIEGEL"};
    const std::vector<std::uint16_t> ids{540, 1318, 2500, 2509, 2516, 2517};
    Economy economy;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes, nullptr, &economy};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    Economy restored_economy;
    const World restored{saved_islands, saved_cities, saved_players, wares, nullptr, nullptr, &classes};
    settle(economy, world, lookup);

    economy.inhabitants.at({0, 0, 0, 540}) = 199;
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::StoneBridge).capacity == 25);
    economy.inhabitants.at({0, 0, 0, 540}) = 200;
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::StoneBridge).capacity == 50);
    CHECK(!start_research(economy, world, lookup, 0, ResearchTopic::StoneBridge));
    CHECK(check_build(world, lookup, objects[2516], 0, 3, 3, 2).placement.refusal == Refusal::NotYet);
    CHECK(check_build(world, lookup, objects[2500], 0, 3, 3, 2).id == 2509);

    const auto wait = [](int seconds) {
        Action action;
        action.kind = Action::Kind::Wait;
        action.seconds = seconds;
        return action;
    };
    const auto study = wait(kStoneBridgeKnowledge * kKnowledgeSecondsPerPoint);
    CHECK(replay(world, lookup, ids, {study}, &economy) == 1);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::StoneBridge).knowledge == kStoneBridgeKnowledge);
    const auto gold = players[0].money;
    players[0].money = kStoneBridgeResearchGold - 1;
    CHECK(!start_research(economy, world, lookup, 0, ResearchTopic::StoneBridge));
    players[0].money = gold;
    CHECK(start_research(economy, world, lookup, 0, ResearchTopic::StoneBridge));
    CHECK(economy.study_seconds.at(0) == 0 && players[0].money == gold - kStoneBridgeResearchGold);
    CHECK(!start_research(economy, world, lookup, 0, ResearchTopic::StoneBridge) && !economy.research(ResearchTopic::StoneBridge).complete);
    const auto part = wait(25);
    const auto pause = wait(5);
    const auto finish = wait(kStoneBridgeResearchSeconds - part.seconds);
    const Action research{Action::Kind::ResearchStoneBridge};
    const Action remove_school{Action::Kind::Demolish, 0, 0, 1, 1};
    const Action rebuild_school{Action::Kind::Build, 1318, 0, 1, 1};
    CHECK(replay(world, lookup, ids, {part, remove_school, pause}, &economy) == 3);
    CHECK(economy.research(ResearchTopic::StoneBridge).seconds_left == kStoneBridgeResearchSeconds - part.seconds);
    CHECK(replay(world, lookup, ids, {rebuild_school, finish}, &economy) == 2 && economy.research(ResearchTopic::StoneBridge).complete);
    const auto built = build(world, lookup, ids, 2500, 0, 3, 3, 2);
    CHECK(built.ok() && built.id == 2516 && built.bridge.size() == 3 && built.bridge[1].id == 2517);

    const Action bridge{Action::Kind::Build, 2516, 0, 3, 3, 2};
    const std::vector<Action> history{study, research, part, remove_school, pause};
    std::string scenario;
    const auto loaded = parse_savegame(format_savegame("test.sze", history), scenario);
    CHECK(loaded == history && replay(restored, lookup, ids, loaded, &restored_economy) == history.size());
    CHECK(!restored_economy.research(ResearchTopic::StoneBridge).complete && restored_economy.research(ResearchTopic::StoneBridge).seconds_left == finish.seconds);
    CHECK(replay(restored, lookup, ids, {rebuild_school, finish, bridge}, &restored_economy) == 3);
    CHECK(restored_economy.research(ResearchTopic::StoneBridge).complete && saved_islands[0].built_bridges.size() == 1 &&
          saved_cities[0].stock == cities[0].stock && saved_players[0].money == players[0].money);

    add(1005, "HANDWERK", "Weaving mill");
    auto mill_ids = ids;
    mill_ids.push_back(1005);
    Economy weaving;
    const World weaving_world{islands, cities, players, wares, nullptr, nullptr, &classes, nullptr, &weaving};
    const auto weaving_topic = ResearchTopic::WeavingMill;
    CHECK(check_build(weaving_world, lookup, objects[1005], 0, 5, 6, 0).ok());
    weaving.economy_rules = EconomyRules::ResearchUnlocks;
    players[0].money = 1000;
    CHECK(check_build(weaving_world, lookup, objects[1005], 0, 5, 6, 0).placement.refusal == Refusal::WeavingResearch);
    const Action begin_weaving{Action::Kind::ResearchWeavingMill};
    const Action build_mill{Action::Kind::Build, 1005, 0, 5, 6};
    const std::vector<Action> with_weaving{wait(50 * kKnowledgeSecondsPerPoint), begin_weaving, part, remove_school, pause};
    const auto weaving_save = format_savegame("test.sze", with_weaving, weaving.economy_rules);
    EconomyRules restored_rules;
    const auto restored_weaving = parse_savegame(weaving_save, scenario, &restored_rules);
    CHECK(weaving_save.starts_with("a1503-save 12\n") && restored_rules == weaving.economy_rules && restored_weaving == with_weaving);
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 11\nscenario test.sze\nresearch_weaving_mill 0\n", scenario); }));
    CHECK(replay(weaving_world, lookup, mill_ids, {build_mill}, &weaving) == 0);
    CHECK(replay(weaving_world, lookup, mill_ids, restored_weaving, &weaving) == restored_weaving.size());
    CHECK(!weaving.research(weaving_topic).complete && weaving.research(weaving_topic).seconds_left == 35);
    CHECK(replay(weaving_world, lookup, mill_ids, {rebuild_school}, &weaving) == 1);
    CHECK(!research_status(weaving, weaving_world, lookup, 0, ResearchTopic::StoneBridge).can_start);
    CHECK(replay(weaving_world, lookup, mill_ids, {finish, build_mill}, &weaving) == 2);
    CHECK(weaving.research(weaving_topic).complete && !weaving.research(ResearchTopic::StoneBridge).complete);

    add(1205, "BERGWERK", "Small ore mine");
    add(1216, "BERGWERK", "Large ore mine");
    add(1217, "BERGWERK", "Large ore mine");
    auto mining_ids = ids;
    mining_ids.insert(mining_ids.end(), {1205, 1216, 1217});
    auto mine_islands = saved_islands;
    auto mine_cities = saved_cities;
    std::vector<Player> mine_players = players;
    mine_players[0].money = 1000;
    Economy mining;
    const World mine_world{mine_islands, mine_cities, mine_players, wares, nullptr, nullptr, &classes, nullptr, &mining};
    constexpr auto mine_topic = ResearchTopic::LargeOreMine;
    mining.economy_rules = EconomyRules::ResearchUnlocks;
    CHECK(check_build(mine_world, lookup, objects[1216], 0, 5, 5, 0).ok());
    CHECK(!start_research(mining, mine_world, lookup, 0, mine_topic));
    mining.economy_rules = EconomyRules::MiningResearch;
    CHECK(check_build(mine_world, lookup, objects[1205], 0, 5, 5, 0).ok());
    for (const auto id : {std::uint16_t{1216}, std::uint16_t{1217}}) {
        CHECK(check_build(mine_world, lookup, objects[id], 0, 5, 5, 0).placement.refusal == Refusal::MiningResearch);
    }
    const Action mine_research{Action::Kind::ResearchLargeOreMine};
    const Action mine_north{Action::Kind::Build, 1216, 0, 5, 5};
    const Action mine_south{Action::Kind::Build, 1217, 0, 6, 5};
    const std::vector<Action> with_mine{wait(50 * kKnowledgeSecondsPerPoint), mine_research, part};
    const auto mine_save = format_savegame("test.sze", with_mine, mining.economy_rules);
    const auto mine_actions = parse_savegame(mine_save, scenario, &restored_rules);
    CHECK(mine_save.starts_with("a1503-save 13\n") && restored_rules == mining.economy_rules && mine_actions == with_mine);
    CHECK(throws<FormatError>([&] {
        parse_savegame("a1503-save 12\nscenario test.sze\nresearch_large_ore_mine 0\n", scenario);
    }));
    CHECK(replay(mine_world, lookup, mining_ids, {mine_north}, &mining) == 0);
    CHECK(replay(mine_world, lookup, mining_ids, mine_actions, &mining) == mine_actions.size());
    CHECK(mining.research(mine_topic).seconds_left == 35 && mine_players[0].money == 500);
    CHECK(research_status(mining, mine_world, lookup, 0, mine_topic).knowledge == 10);
    CHECK(replay(mine_world, lookup, mining_ids, {finish, mine_north, mine_south}, &mining) == 3);
    CHECK(mining.research(mine_topic).complete && !mining.research(weaving_topic).complete);
}

void test_civic_research() {
    const auto classes = parse_bgruppen(
        "[BGRUPPE]\nBGruppeNr: BUERGER\nWohnmax: 200\n[BAUSTUFEN]\n"
        "Stufe: INFRA_STUFE_3B, 0, 200\nStufe: INFRA_STUFE_3D, 0, 200\n"
        "Wissen: INFRA_STUFE_3B, 50\nWissen: INFRA_STUFE_3D, 70\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, gold] : {
             std::tuple<std::uint16_t, const char*, int>{540, "BUERGER", 0}, {1318, "SCHULE", 0},
             {1379, "HOCHSCHULE", 0}, {1341, "BRUNNEN", 100}, {1342, "BRUNNEN", 150},
             {1350, "FEUERWEHR", 200}, {1378, "BIBLIOTHEK", 2000}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.infra_min = "INFRA_EVER";
        object.build_gold = gold;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::uint16_t> ids{540, 1318, 1341, 1342, 1350, 1378, 1379};
    std::vector<Island> islands(2);
    for (auto& island : islands) {
        island.width = island.height = 8;
        island.heights.assign(64, 48);
        island.buildings = {{540, 0, 0, 48, 0, 0}, {1318, 0, 0, 48, 1, 0}};
    }
    islands[0].buildings.push_back({1379, 0, 0, 48, 2, 0});
    std::vector<City> cities(2);
    for (int i = 0; i < 2; ++i) {
        cities[static_cast<std::size_t>(i)].island = i;
        cities[static_cast<std::size_t>(i)].territory = {{0, 0, ~0ull}};
    }
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 10000;
    const std::vector<std::string> wares;
    Economy economy;
    economy.economy_rules = EconomyRules::CivicResearch;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes, nullptr, &economy};
    auto copy = islands;
    auto restored_cities = cities;
    auto restored_players = players;
    const World restored{copy, restored_cities, restored_players, wares, nullptr, nullptr, &classes};
    CHECK(check_build(world, lookup, objects.at(1341), 0, 3, 2, 0).placement.refusal == Refusal::CivicResearch);
    CHECK(check_build(world, lookup, objects.at(1350), 0, 3, 2, 0).missing == "Fire brigade");
    economy.economy_rules = EconomyRules::MountainMines;
    CHECK(check_build(world, lookup, objects.at(1341), 0, 3, 2, 0).ok());
    economy.economy_rules = EconomyRules::CivicResearch;

    const auto wait = [](int seconds) {
        Action a{Action::Kind::Wait};
        a.seconds = seconds;
        return a;
    };
    const Action well{Action::Kind::ResearchWell}, deep{Action::Kind::ResearchDeepWell};
    const Action fire{Action::Kind::ResearchFireBrigade}, library{Action::Kind::ResearchLibrary};
    const Action remove_university{Action::Kind::Demolish, 0, 0, 2, 0};
    const Action rebuild_university{Action::Kind::Build, 1379, 0, 2, 0};
    const Action build_well{Action::Kind::Build, 1341, 0, 3, 2};
    const Action upgrade_well{Action::Kind::Build, 1342, 0, 3, 2};
    const Action build_fire{Action::Kind::Build, 1350, 0, 4, 2};
    const Action build_library{Action::Kind::Build, 1378, 0, 5, 2};

    const Action study = wait(70 * kKnowledgeSecondsPerPoint);
    CHECK(replay(world, lookup, ids, {study}, &economy) == 1);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::Library).can_start);
    CHECK(research_status(economy, world, lookup, 1, ResearchTopic::DeepWell).needs_university);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::FireBrigade).missing_prerequisite == ResearchTopic::Well);
    const std::vector<Action> first{well, wait(60), build_well, fire, wait(60), build_fire, library,
                                    wait(25), remove_university, wait(90)};
    CHECK(replay(world, lookup, ids, first, &economy) == first.size());
    CHECK(economy.research(ResearchTopic::Library).seconds_left == 35);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::Library).needs_university);
    const std::vector<Action> finish{rebuild_university, wait(35), build_library, wait(20 * kKnowledgeSecondsPerPoint),
                                     deep, wait(60), upgrade_well};
    CHECK(replay(world, lookup, ids, finish, &economy) == finish.size());
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::Library).capacity == 80);
    CHECK(research_status(economy, world, lookup, 1, ResearchTopic::DeepWell).capacity == 60);
    CHECK(research_status(economy, world, lookup, 1, ResearchTopic::DeepWell).needs_university);
    CHECK(std::ranges::none_of(islands[0].buildings, [](const auto& b) { return b.id == 1341; }));
    CHECK(std::ranges::count_if(islands[0].buildings, [](const auto& b) { return b.id == 1342 && b.x == 3 && b.y == 2; }) == 1);

    std::vector<Action> history{study};
    history.insert(history.end(), first.begin(), first.end());
    history.insert(history.end(), finish.begin(), finish.end());
    const auto save = format_savegame("civic.sze", history, economy.economy_rules);
    Economy loaded;
    std::string scenario;
    const auto actions = parse_savegame(save, scenario, &loaded.economy_rules);
    CHECK(save.starts_with("a1503-save 15\n") && actions == history && loaded.economy_rules == economy.economy_rules);
    CHECK(replay(restored, lookup, ids, actions, &loaded) == actions.size());
    CHECK(restored_players[0].money == players[0].money && copy[0].buildings.size() == islands[0].buildings.size());
    CHECK(loaded.research(ResearchTopic::DeepWell).complete && loaded.research(ResearchTopic::Library).complete);
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 14\nscenario civic.sze\nresearch_well 0\n", scenario); }));

    CHECK(build(world, lookup, ids, 1378, 1, 5, 2, 0).ok());
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::Library).capacity == 80);
    CHECK(demolish(world, lookup, ids, 0, 5, 2).ok);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::Library).capacity == 80);
    CHECK(demolish(world, lookup, ids, 1, 5, 2).ok);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::Library).capacity == 70);
}


void test_research_access() {
    const auto classes = parse_bgruppen(
        "[BGRUPPE]\nBGruppeNr: BUERGER\nWohnmax: 200\n[BAUSTUFEN]\n"
        "Stufe: INFRA_STUFE_3D, 0, 1\nWissen: INFRA_STUFE_3D, 70\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind] : {std::pair{540, "BUERGER"}, {1318, "SCHULE"}, {1379, "HOCHSCHULE"}}) {
        auto& info = objects[static_cast<std::uint16_t>(id)];
        info.id = static_cast<std::uint16_t>(id);
        info.kind = kind;
    }
    objects[1318].size_x = 2;
    objects[1379].size_x = 2;
    objects[1379].reach = 4;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = 32; land.height = 16; land.heights.assign(512, 48);
    land.buildings = {{540, 0, 0, 48, 0, 0}, {1318, 0, 0, 48, 3, 3}, {1379, 0, 0, 48, 20, 3}};
    std::vector<City> cities(2);
    cities[0].island = cities[1].island = 0;
    cities[1].player = 1;
    for (int y = 0; y < 16; y += 8) for (int x = 0; x < 32; x += 8)
        cities[0].territory.push_back({x, y, ~0ull});
    std::vector<Player> players(1);
    players[0].kind = 8; players[0].money = 10000;
    const std::vector<std::string> wares;
    Economy economy;
    economy.economy_rules = EconomyRules::CivicResearch;
    economy.settled = true;
    economy.inhabitants[{0, 0, 0, 540}] = 200;
    economy.study_seconds[0] = 70*kKnowledgeSecondsPerPoint;
    World world{islands, cities, players, wares, nullptr, nullptr, &classes, nullptr, &economy};
    const auto topic = ResearchTopic::Library;
    const auto site = [&] { return research_site(world, lookup, 0, 3, 3, 1318); };
    const auto status = [&] { return research_status_at(economy, world, lookup, 0, 3, 3, 1318, topic); };
    const auto start = [&] { return start_research_at(economy, world, lookup, 0, 3, 3, 1318, topic); };
    CHECK(site() && site()->city == 0 && !site()->is_university && !site()->university_access);
    CHECK((site()->linked_university == std::tuple{20, 3, std::uint16_t{1379}}));
    CHECK(research_status(economy, world, lookup, 0, topic).can_start);
    CHECK(status().needs_university && !status().can_start);
    CHECK(research_status_at(economy, world, lookup, 0, 3, 3, 1318, ResearchTopic::Well).can_start);
    const auto original_gold = players[0].money;
    CHECK(!start() && players[0].money == original_gold && economy.study_seconds[0] == 70*kKnowledgeSecondsPerPoint);
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::NotStarted);
    CHECK(!research_site(world, lookup, -1, 3, 3, 1318));
    CHECK(!research_site(world, lookup, 1, 3, 3, 1318));
    CHECK(!research_site(world, lookup, 0, 4, 3, 1318));
    CHECK(!research_site(world, lookup, 0, 0, 0, 540));
    CHECK(!research_site(world, lookup, 0, 0, 0, 999));
    CHECK(!start_research_at(economy, world, lookup, 0, 4, 3, 1318, topic));
    cities[0].territory.clear(); cities[1].territory = {{0, 0, ~0ull}};
    CHECK(!site());
    cities[0].territory = {{0, 0, ~(1ull << (3*8+4))}};
    CHECK(!site()); // Anchor is owned; the second field of the school is foreign.
    cities[0].territory = {{0, 0, ~0ull}, {8, 0, ~0ull}, {16, 0, ~0ull}, {24, 0, ~0ull}};
    land.buildings[2].x = 7;
    CHECK(site()->university_access && status().can_start);
    cities[0].territory.erase(cities[0].territory.begin()+1);
    CHECK(!site()->linked_university && status().needs_university); // University's footprint crosses the border.
    cities[0].territory.push_back({8, 0, ~0ull});
    land.buildings[2].rotation = 1;
    CHECK(site()->university_access); // Rotated footprint is used.
    land.buildings[2].x = 20;
    land.buildings.push_back({1379, 0, 0, 48, 7, 3});
    CHECK((site()->linked_university == std::tuple{7, 3, std::uint16_t{1379}}));
    land.buildings.push_back({1379, 0, 0, 48, 3, 7});
    const auto chosen = site()->linked_university;
    std::reverse(land.buildings.begin(), land.buildings.end());
    CHECK(site()->linked_university == chosen); // Stable navigation independent of file order.
    std::reverse(land.buildings.begin(), land.buildings.end());
    CHECK(research_site(world, lookup, 0, 20, 3, 1379)->is_university);
    CHECK(research_status_at(economy, world, lookup, 0, 20, 3, 1379, topic).can_start);
    const auto saved_buildings = land.buildings;
    const auto saved_territory = cities[0].territory;
    land.buildings.resize(3);
    std::erase_if(cities[0].territory, [](const auto& territory) { return territory.x == 16; });
    cities[1].territory = {{16, 0, ~0ull}};
    CHECK(!site()->linked_university); // A neighbouring foreign university never grants access.
    cities[1].player = 0;
    CHECK(!site()->linked_university); // Nor does a university in a second city of the same player.
    cities[0].territory = saved_territory;
    objects[1379].reach = 1;
    land.buildings[2].x = 6;
    objects[1380] = objects[1379]; objects[1380].id = 1380; objects[1380].reach = 30;
    land.buildings.push_back({1380, 0, 0, 48, 20, 3});
    CHECK(site()->university_access);
    CHECK((site()->linked_university == std::tuple{20, 3, std::uint16_t{1380}}));
    // The farther supporting university wins over a nearer one whose reach is too short.
    land.buildings = saved_buildings; objects[1379].reach = 4; objects.erase(1380);
    players[0].kind = 0;
    CHECK(!site() && !start());
    players[0].kind = 8;
    economy.study_seconds[0] = 10*kKnowledgeSecondsPerPoint; players[0].money = 5;
    CHECK(status().missing_knowledge == research_cost(topic).knowledge - 10);
    CHECK(status().missing_gold == research_cost(topic).gold - 5);
    CHECK(!start());
    economy.study_seconds[0] = 70*kKnowledgeSecondsPerPoint; players[0].money = original_gold;
    CHECK(start());
    CHECK(players[0].money == original_gold - research_cost(topic).gold);
    const auto paid_gold = players[0].money;
    CHECK(status().busy && !start());
    CHECK(players[0].money == paid_gold && economy.research(topic).seconds_left == research_cost(topic).seconds);
    auto progress = research_progress(economy, world, lookup, topic);
    CHECK(progress.phase == ResearchPhase::Active && progress.percent == 0);
    step(economy, world, lookup);
    CHECK(economy.research(topic).seconds_left == research_cost(topic).seconds - 1);
    // Viewing a distant school must not label a university's active city project as paused.
    land.buildings.resize(3); land.buildings[2].x = 20;
    CHECK(status().needs_university && research_progress(economy, world, lookup, topic).phase == ResearchPhase::Active);
    economy.research(topic).seconds_left = research_cost(topic).seconds/2;
    CHECK(research_progress(economy, world, lookup, topic).percent == 50);
    land.buildings.pop_back();
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::NoUniversity);
    step(economy, world, lookup);
    CHECK(economy.research(topic).seconds_left == research_cost(topic).seconds/2);
    land.buildings.pop_back();
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::NoSchool);
    land.buildings.clear();
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::NoHousing);
    cities[0].player = 1;
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::NoCity);
    cities[0].player = 0; world.classes = nullptr;
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::NoData);
    economy.research(topic).seconds_left = research_cost(topic).seconds+100;
    CHECK(research_progress(economy, world, lookup, topic).percent == 0);
    economy.research(topic) = {-1, 0, true};
    CHECK(research_progress(economy, world, lookup, topic).phase == ResearchPhase::Complete);
    CHECK(research_progress(economy, world, lookup, topic).percent == 100);
    CHECK(std::string(research_pause_reason(ResearchPhase::Active)).empty());
    CHECK(!std::string(research_pause_reason(ResearchPhase::NoUniversity)).empty());
}

void test_city_fires() {
    AnlageInfo home;
    home.id = 501;
    home.kind = "PIONIER";
    home.infra_min = "INFRA_EVER";
    AnlageInfo stone_home = home;
    stone_home.id = 540;
    stone_home.kind = "BUERGER";
    AnlageInfo station;
    station.id = 1350;
    station.kind = "FEUERWEHR";
    station.reach = 15;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        return id == 501 ? &home : id == 540 ? &stone_home : id == 1350 ? &station : nullptr;
    };
    Island town;
    town.width = town.height = 8;
    town.heights.assign(64, 48);
    for (int y : {4, 5}) {
        for (int x = 1; x <= 4; ++x) town.buildings.push_back({501, 0, 0, 48, x, y});
    }
    town.buildings.push_back({540, 0, 0, 48, 6, 4}); // empty column between the buildings
    std::vector<Island> islands{town};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const std::vector<std::string> wares;
    const std::vector<std::uint16_t> ids{501, 540, 1350};
    const World world{islands, cities, players, wares};
    auto& land = islands.front();

    Economy economy;
    economy.economy_rules = EconomyRules::MountainMines;
    economy.seconds = kFireInterval - 1;
    CHECK(step(economy, world, lookup).fires_started == 0 && land.fires.empty());
    economy.economy_rules = EconomyRules::CityFires;
    economy.seconds = kFireInterval - 1;
    const auto ignition = step(economy, world, lookup);
    CHECK(ignition.fires_started == 1 && land.fires.size() == 1);
    if (land.fires.empty()) return;
    const auto [fire_x, fire_y] = land.fires.begin()->first;
    economy.inhabitants[{0, fire_x, fire_y, 501}] = 7;
    for (int t = 0; t < kFireSpreadAge - 1; ++t) step(economy, world, lookup);
    CHECK(land.fires.size() == 1 && economy.inhabitants.at({0, fire_x, fire_y, 501}) == 6);
    CHECK(step(economy, world, lookup).fires_started == 1 && land.fires.size() == 2 && !land.fires.contains({6, 4}));
    int lost = 0;
    for (int t = kFireSpreadAge; t < kFireBurnAge + 2 * kFireSpreadAge; ++t) lost += step(economy, world, lookup).houses_burned;
    CHECK(lost == 3 && land.fires.empty() && land.buildings.size() == 6);
    CHECK(!economy.inhabitants.contains({0, fire_x, fire_y, 501}));
    CHECK(std::ranges::any_of(land.buildings, [](const auto& b) { return b.id == 540; }));

    land = town;
    land.buildings.push_back({1350, 0, 0, 48, 2, 2});
    land.heights[3 * 8 + 2] = 16; // crew must take a detour, with no roads
    const auto protected_town = land;
    auto copy = islands;
    auto copy_cities = cities;
    auto copy_players = players;
    const World restored{copy, copy_cities, copy_players, wares};

    economy = {};
    economy.economy_rules = EconomyRules::CityFires;
    Action burn{Action::Kind::Wait};
    burn.seconds = kFireInterval + 5;
    const auto text = format_savegame("fire.sze", {burn}, economy.economy_rules);
    Economy loaded;
    std::string scenario;
    const auto actions = parse_savegame(text, scenario, &loaded.economy_rules);
    CHECK(text.starts_with("a1503-save 16\n") && actions == std::vector<Action>{burn});
    CHECK(replay(world, lookup, ids, actions, &economy) == 1);
    CHECK(replay(restored, lookup, ids, actions, &loaded) == 1);
    CHECK(land.fires.size() == 1 && land.fire_crews.size() == 1);
    CHECK(copy[0].fires == land.fires && copy[0].fire_crews == land.fire_crews);
    if (!land.fire_crews.empty()) {
        for (const auto& [x, y] : land.fire_crews.begin()->second.route) CHECK(land.height_at(x, y) >= 48);
    }
    int extinguished = 0;
    for (int t = 0; t < 20; ++t) {
        extinguished += step(economy, world, lookup).fires_extinguished;
        step(loaded, restored, lookup);
        CHECK(copy[0].fires == land.fires && copy[0].fire_crews == land.fire_crews);
    }
    CHECK(extinguished == 1 && land.fires.empty() && land.fire_crews.empty());
    CHECK(land.buildings.size() == protected_town.buildings.size());

    // Demolishing one burning house removes the fire immediately, even if it is rebuilt before the next tick.
    land = town;
    land.fires.emplace(std::pair{1, 4}, HouseFire{kFireSpreadAge - 1});
    CHECK(demolish(world, lookup, ids, 0, 1, 4).ok && land.fires.empty());
    CHECK(build(world, lookup, ids, 501, 0, 1, 4, 0).ok());
    CHECK(step(economy, world, lookup).fires_started == 0 && land.fires.empty());

    // An unreachable station leaves the fire active instead of sending a crew through water.
    land = protected_town;
    for (int x = 0; x < land.width; ++x) land.heights[3 * 8 + static_cast<std::size_t>(x)] = 16;
    economy.seconds = kFireInterval - 1;
    CHECK(step(economy, world, lookup).fires_started == 1);
    for (int t = 0; t < 8; ++t) step(economy, world, lookup);
    CHECK(land.fire_crews.empty() && land.fires.size() == 1);
}

void test_mountain_resources() {
    using R = MountainResource;
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, resource] : {
             std::pair<std::uint16_t, R>{1201, R::Stone}, {1208, R::Stone}, {1203, R::Salt},
             {1206, R::Gold}, {1212, R::Gold}, {1214, R::Gems}, {1218, R::Marble}, {1220, R::Marble}}) {
        auto& object = objects[id];
        object.id = id;
        object.infra_min = "INFRA_EVER";
        object.size_x = 3;
        object.size_y = 4;
        CHECK(mountain_resource(id) == resource);
    }
    objects[33].id = 33;
    objects[33].kind = "FELSEN";
    objects[33].sprites[0].push_back({});
    objects[1206].size_x = objects[1212].size_x = 2;
    objects[1203].ware = "SALZSTEIN";
    objects[1203].production_seconds = 1;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    Island land;
    land.width = land.height = 8;
    land.climate = 2;
    land.gfx.assign(64, 0);
    land.heights.assign(64, 48);
    land.heights[18] = 80;
    land.objects = {{33, 0, 0, 80, 2, 2}};
    land.mining_sites = {{2, 2, 1}, {5, 5, 0}};
    land.mining_occurrences = {{2, 2, 0, 0, 1, 0}};
    const auto classify = [&](std::uint16_t id) {
        return mountain_resource_refusal(land, mountain_resource(id), land.mining_sites[0]);
    };
    CHECK(!land.ore_reserves && classify(1203) == Refusal::None);
    prepare_ore_reserves(land);
    CHECK(classify(1218) == Refusal::None && classify(1206) == Refusal::MineralClimate);
    CHECK(classify(1214) == Refusal::MineralClimate && classify(1201) == Refusal::None);
    CHECK(mountain_resource_refusal(land, R::Salt, land.mining_sites[1]) == Refusal::MineralDeposit);
    CHECK(mountain_resource_refusal(land, R::Stone, land.mining_sites[1]) == Refusal::None);
    land.climate = 1;
    CHECK(classify(1203) == Refusal::None && classify(1220) == Refusal::MineralClimate);
    land.climate = 4;
    CHECK(classify(1212) == Refusal::None && classify(1214) == Refusal::MineralClimate);
    land.climate = 5;
    CHECK(classify(1212) == Refusal::None && classify(1214) == Refusal::None && classify(1203) == Refusal::MineralClimate);
    land.climate = 0;
    CHECK(classify(1201) == Refusal::None && classify(1203) == Refusal::MineralClimate);
    land.climate = 2;

    std::vector<Island> islands{land};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const std::vector<std::string> wares{"SALZSTEIN"};
    Economy economy;
    const World world{islands, cities, players, wares, nullptr, nullptr, nullptr, nullptr, &economy};
    economy.economy_rules = EconomyRules::OreReserves;
    CHECK(check_build(world, lookup, objects.at(1203), 0, 2, 2, 1).placement.refusal == Refusal::NotLevel);
    economy.economy_rules = EconomyRules::MountainResources;
    CHECK(check_build(world, lookup, objects.at(1203), 0, 2, 2, 0).placement.refusal == Refusal::MiningSite);
    CHECK(check_build(world, lookup, objects.at(1203), 0, 5, 5, 0).placement.refusal == Refusal::MineralDeposit);
    CHECK(check_build(world, lookup, objects.at(1214), 0, 2, 2, 1).placement.refusal == Refusal::MineralClimate);
    islands[0].heights[19] = 0;
    CHECK(check_build(world, lookup, objects.at(1203), 0, 2, 2, 1).placement.refusal == Refusal::Water);
    islands[0].heights[19] = 48;
    const Action mine{Action::Kind::Build, 1203, 0, 2, 2, 1};
    Action wait;
    wait.kind = Action::Kind::Wait;
    wait.seconds = 2;
    std::string scene;
    EconomyRules decoded{};
    const auto log = parse_savegame(format_savegame("mineral.sze", {mine, wait}, economy.economy_rules), scene, &decoded);
    CHECK(scene == "mineral.sze" && decoded == EconomyRules::MountainResources);
    CHECK(replay(world, lookup, {}, log, &economy) == 2);
    CHECK(islands[0].buildings.size() == 1 && islands[0].buildings[0].height == 48 &&
          islands[0].buildings[0].rotation == 1 && islands[0].buildings[0].local_stock == 2);
    CHECK(islands[0].objects.size() == 1 && ore_reserve_at(islands[0], 2, 2)->remaining == 1);
    CHECK(check_build(world, lookup, objects.at(1218), 0, 2, 2, 1).placement.refusal == Refusal::Occupied);
    auto& actual = islands[0];
    actual.authored_mines.push_back({{0, 4, 0}, 1212});
    actual.buildings.push_back({1212, 0, 0, 48, 0, 4});
    CHECK(demolish(world, lookup, {}, 0, 0, 4).ok);
    CHECK(check_build(world, lookup, objects.at(1214), 0, 0, 4, 0).placement.refusal == Refusal::MiningSite);
    CHECK(check_build(world, lookup, objects.at(1206), 0, 0, 4, 1).placement.refusal == Refusal::MiningSite);
    CHECK(build(world, lookup, {}, 1206, 0, 0, 4, 0).ok());
    CHECK(actual.authored_mines.size() == 1);
}

void test_ore_reserves() {
    Island sample;
    sample.climate = 2;
    sample.mining_sites = {{1, 1, 0}, {8, 8, 0}, {12, 8, 0}, {20, 20, 0}};
    sample.mining_occurrences = {{1, 1, 0, 0, 2, 0}, {10, 8, 0, 0, 400, 0},
                                 {8, 8, 0, 0, 400, 0}, {20, 20, 0, 0, 0, 0}, {30, 30, 0, 0, 400, 0}};
    const auto survey = survey_deposits(sample);
    CHECK(survey.size() == 5 && survey[0].match == DepositMatch::Linked);
    CHECK(survey[1].match == DepositMatch::Tie && survey[2].match == DepositMatch::SharedSite);
    CHECK(survey[3].match == DepositMatch::Unmodelled && survey[4].match == DepositMatch::TooFar);
    prepare_ore_reserves(sample);
    CHECK(sample.ore_reserves->size() == 1 && ore_reserve_at(sample, 1, 1)->remaining == 2);
    CHECK(!ore_reserve_at(sample, 8, 8));
    Island polar = sample;
    polar.climate = 0;
    CHECK(survey_deposits(polar)[0].match == DepositMatch::Unmodelled);
    polar.mining_sites.clear();
    CHECK(survey_deposits(polar)[0].match == DepositMatch::NoSite);

    sample.width = sample.height = 8;
    sample.heights.assign(64, 48);
    sample.gfx.assign(64, 0);
    sample.buildings = {{1205, 0, 0, 48, 1, 1}};
    AnlageInfo small;
    small.id = 1205;
    small.kind = "BERGWERK";
    small.ware = "EISENERZ";
    small.infra_min = "INFRA_EVER";
    small.production_seconds = 1;
    auto large = small;
    large.id = 1216;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        return id == small.id ? &small : id == large.id ? &large : nullptr;
    };
    const std::vector<std::string> wares{"EISENERZ"};
    std::vector<Island> islands{sample};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    Economy economy;
    economy.economy_rules = EconomyRules::OreReserves;
    const World world{islands, cities, players, wares, nullptr, nullptr, nullptr, nullptr, &economy};
    auto& land = islands[0];
    land.buildings[0].production.paused = true;
    CHECK(step(economy, world, lookup).produced == 0 && ore_reserve_at(land, 1, 1)->remaining == 2);
    land.buildings[0].production.paused = false;
    CHECK(step(economy, world, lookup).produced == 1 && ore_reserve_at(land, 1, 1)->remaining == 1);
    const auto last_ton = step(economy, world, lookup);
    CHECK(last_ton.produced == 1 && last_ton.shallow_ore_depleted == 1 && last_ton.small_mines_depleted == 1);
    CHECK(step(economy, world, lookup).produced == 0 && land.buildings[0].local_stock == 2);
    CHECK(land.buildings[0].production_state[0] == ProductionState::Waiting);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::DepletedOre);
    CHECK(demolish(world, lookup, {}, 0, 1, 1).ok);
    CHECK(build(world, lookup, {}, 1205, 0, 1, 1, 0).ok());
    CHECK(step(economy, world, lookup).produced == 0 && ore_reserve_at(land, 1, 1)->remaining == 0);
    economy.research(ResearchTopic::LargeOreMine).complete = true;
    CHECK(build(world, lookup, {}, 1216, 0, 1, 1, 0).ok());
    CHECK(step(economy, world, lookup).produced == 1 && step(economy, world, lookup).produced == 1);
    CHECK(ore_reserve_at(land, 1, 1)->remaining == 0);

    Action wait;
    wait.kind = Action::Kind::Wait;
    wait.seconds = 5;
    std::string scenario;
    Economy restored;
    const auto journal = parse_savegame(format_savegame("ore.sze", {wait}, economy.economy_rules), scenario, &restored.economy_rules);
    auto restored_islands = std::vector<Island>{sample};
    restored_islands[0].ore_reserves.reset();
    const World restored_world{restored_islands, cities, players, wares};
    CHECK(scenario == "ore.sze" && restored.economy_rules == EconomyRules::OreReserves);
    CHECK(replay(restored_world, lookup, {}, journal, &restored) == 1);
    CHECK(restored_islands[0].buildings[0].local_stock == 2 && ore_reserve_at(restored_islands[0], 1, 1)->remaining == 0);
    economy.economy_rules = EconomyRules::CityHealth;
    restored_islands[0].buildings[0].local_stock = 0;
    CHECK(step(economy, restored_world, lookup).produced == 1);
}

void test_ore_mine_construction() {
    constexpr std::uint16_t small_id = 1210, large_id = 1216, large_south_id = 1217;
    AnlageInfo small;
    small.id = small_id;
    small.kind = "MINE";
    small.infra_min = "INFRA_EVER";
    small.size_x = 3;
    small.size_y = 4;
    small.build_gold = 100;
    small.build_materials = {1, 2, 0, 0};
    auto large = small;
    large.id = large_id;
    large.build_gold = 180;
    large.build_materials = {2, 3, 0, 0};
    auto large_south = large;
    large_south.id = large_south_id;
    AnlageInfo rock;
    rock.id = 33;
    rock.kind = "FELSEN";
    rock.sprites[0].push_back({});
    auto shrub = rock;
    shrub.id = 34;
    shrub.kind = "ROHSTOFF";
    auto house = rock;
    house.id = 501;
    house.kind = "PIONIER";
    house.infra_min = "INFRA_EVER";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        for (const auto* info : {&small, &large, &large_south, &rock, &shrub, &house}) {
            if (id == info->id) return info;
        }
        return nullptr;
    };
    const std::vector<std::uint16_t> ids{small_id, large_id, large_south_id, 33, 34, 501};
    std::vector<Island> islands(1);
    auto& land = islands.front();
    land.width = land.height = 8;
    land.climate = 2;
    land.heights.assign(64, 48);
    land.heights[2 * 8 + 2] = 80;
    land.heights[2 * 8 + 3] = 64;
    land.mining_sites = {{2, 2, 1}};
    land.objects = {{33, 0, 0, 80, 2, 2}, {34, 0, 0, 48, 3, 3}};
    std::vector<City> cities(1);
    cities.front().island = 0;
    cities.front().territory = {{0, 0, ~0ull}};
    cities.front().stock = {10, 10};
    std::vector<Player> players(1);
    players.front().kind = 8;
    players.front().money = 1000;
    const std::vector<std::string> wares{"WERKZEUG", "HOLZ"};
    Economy economy;
    const World world{islands, cities, players, wares, nullptr, nullptr, nullptr, nullptr, &economy};
    auto restored_islands = islands;
    auto restored_cities = cities;
    auto restored_players = players;
    economy.economy_rules = EconomyRules::MiningResearch;
    CHECK(check_build(world, lookup, small, 0, 2, 2, 1).placement.refusal == Refusal::NotLevel);
    CHECK(check_build(world, lookup, small, 0, 0, 5, 1).ok());
    economy.economy_rules = EconomyRules::MountainMines;
    CHECK(check_build(world, lookup, small, 0, 0, 5, 1).placement.refusal == Refusal::MiningSite);
    CHECK(check_build(world, lookup, small, 0, 2, 2, 0).placement.refusal == Refusal::MiningSite);
    land.climate = 0;
    CHECK(check_build(world, lookup, small, 0, 2, 2, 1).placement.refusal == Refusal::MiningSite);
    land.climate = 2;
    land.buildings.push_back({501, 0, 0, 48, 4, 3});
    CHECK(check_build(world, lookup, small, 0, 2, 2, 1).placement.refusal == Refusal::Occupied);
    land.buildings.clear();
    land.heights[3 * 8 + 4] = 32;
    CHECK(check_build(world, lookup, small, 0, 2, 2, 1).placement.refusal == Refusal::Water);
    land.heights[3 * 8 + 4] = 48;
    cities.front().territory.clear();
    CHECK(check_build(world, lookup, small, 0, 2, 2, 1).placement.refusal == Refusal::NotYourLand);
    cities.front().territory = {{0, 0, ~0ull}};
    const auto placed = build(world, lookup, ids, small_id, 0, 2, 2, 1);
    CHECK(placed.ok() && placed.placement.mine_base_height == 48 && !placed.placement.replaced_building);
    CHECK(land.buildings.size() == 1 && land.objects.size() == 1);
    if (land.buildings.empty() || land.objects.empty()) return;
    CHECK(land.buildings.front().height == 48 && land.buildings.front().rotation == 1 && land.objects.front().id == rock.id);

    CHECK(check_build(world, lookup, large, 0, 2, 2, 1).placement.refusal == Refusal::MiningResearch);
    economy.research(ResearchTopic::LargeOreMine).complete = true;
    land.mining_sites.clear(); // existing scenario mines can be offset from the marked site
    land.buildings.front().local_stock = 7;
    land.buildings.front().production.paused = true;
    land.buildings.front().production_progress[0] = 12;
    land.buildings.push_back(land.buildings.front()); // duplicate records in scenario data
    players.front().money = 150;
    CHECK(build(world, lookup, ids, large_id, 0, 2, 2, 1).placement.refusal == Refusal::TooExpensive);
    CHECK(land.buildings.front().id == small.id && players.front().money == 150);
    players.front().money = 900;
    const auto upgraded = build(world, lookup, ids, large_id, 0, 2, 2, 1);
    CHECK(upgraded.ok() && upgraded.placement.replaced_building.has_value() && upgraded.id == large_south.id);
    CHECK(land.buildings.size() == 2 && land.buildings[1].id == large_south.id);
    CHECK(land.buildings.front().id == large_south.id && land.buildings.front().height == 48 &&
          land.buildings.front().local_stock == 7 && land.buildings.front().production.paused &&
          land.buildings.front().production_progress[0] == 0);
    CHECK(players.front().money == 720 && cities.front().stock == std::vector<int>({7, 5}));
    CHECK(!build(world, lookup, ids, large_id, 0, 2, 2, 1).ok() && players.front().money == 720);

    Economy restored;
    const std::vector<Action> history{{Action::Kind::Build, small_id, 0, 2, 2, 1},
                                      {Action::Kind::Build, large_south_id, 0, 2, 2, 1}};
    std::string scenario;
    const auto save = format_savegame("mines.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(save, scenario, &restored.economy_rules);
    CHECK(save.starts_with("a1503-save 14\n") && actions == history && restored.economy_rules == economy.economy_rules);
    restored.research(ResearchTopic::LargeOreMine).complete = true;
    const World restored_world{restored_islands, restored_cities, restored_players, wares};
    CHECK(replay(restored_world, lookup, ids, actions, &restored) == actions.size());
    CHECK(restored_islands.front().buildings.size() == 1 && restored_islands.front().buildings.front().id == large_south.id);
    CHECK(restored_players.front().money == players.front().money && restored_cities.front().stock == cities.front().stock);
}

void test_founding() {
    // Island 0: 60x60, land (48) in rows 0..29, sea below; another player's city owns the block at
    // (40, 24). Island 1: the human player's city, which could pay in old saves.
    AnlageInfo kontor;
    kontor.id = 1302;
    kontor.size_x = kontor.size_y = 4;
    kontor.infra_min = "INFRA_EVER";
    kontor.kind = "KONTOR";
    kontor.build_gold = 100;
    kontor.build_materials = {3, 5, 0, 0};  // tools, wood
    AnlageInfo farm = kontor;
    farm.id = 809;
    farm.kind = "PLANTAGE";
    farm.size_x = farm.size_y = 2;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* { return id == 1302 ? &kontor : id == 809 ? &farm : nullptr; };
    std::vector<Island> islands(2);
    islands[0].x = 100;
    islands[0].y = 200;
    islands[0].width = islands[0].height = 60;
    islands[0].gfx.assign(3600, 0);
    islands[0].heights.assign(3600, 48);
    for (int y = 30; y < 60; ++y) {
        for (int x = 0; x < 60; ++x) islands[0].heights[static_cast<std::size_t>(y * 60 + x)] = 20;
    }
    islands[1].width = islands[1].height = 8;
    islands[1].gfx.assign(64, 0);
    islands[1].heights.assign(64, 48);
    std::vector<Player> players(2);
    players[0].number = 0;
    players[0].kind = 8;
    players[0].money = 1000;
    players[1].number = 1;
    players[1].kind = 11;
    const std::vector<std::string> wares = {"UNUSED", "WERKZEUG", "HOLZ", "ZIEGEL", "MAMOR"};
    std::vector<City> cities(2);
    cities[0].player = 0;
    cities[0].name = "Alpha";
    cities[0].island = 1;
    cities[0].territory = {TerritoryBlock{0, 0, ~0ull}};
    cities[0].stock = {0, 10, 10, 0, 0};
    cities[1].player = 1;
    cities[1].name = "Other";
    cities[1].island = 0;
    cities[1].territory = {TerritoryBlock{40, 24, ~0ull}};
    const std::vector<std::string> names = {"", "Alpha", "Beta"};
    World world{islands, cities, players, wares, &names};

    CHECK(check_build(world, lookup, kontor, 0, 40, 28, 0).placement.refusal == Refusal::OthersLand);
    CHECK(check_build(world, lookup, farm, 0, 20, 20, 0).placement.refusal == Refusal::NotYourLand);
    CHECK(check_build(world, lookup, kontor, 0, 20, 28, 0).placement.refusal == Refusal::NoShip);
    CHECK(!build(world, lookup, {1302}, 1302, 0, 20, 28, 0).ok());
    CHECK(cities.size() == 2 && players[0].money == 1000 && cities[0].stock[1] == 10);
    std::string scenario;
    const auto old = parse_savegame("a1503-save 1\nscenario test.sze\nbuild 0 1302 20 28 0\n", scenario);
    CHECK(replay(world, lookup, {1302}, old) == 1 && cities.size() == 3);
    const City& city = cities.back();
    CHECK(city.name == "Beta" && city.player == 0 && city.number == 1 && city.island == 0 && city.x == 120 && city.y == 228);
    CHECK(city.stock == std::vector<int>(5, 0) && city.buildings.size() == 1 && city.buildings[0].warehouse == 1);
    // A disc of 25 fields around the warehouse's centre (22, 30), less the other city's block.
    CHECK(city.owns(22, 30) && city.owns(22, 5) && !city.owns(22, 4) && city.owns(0, 30) && city.owns(46, 34) && !city.owns(48, 34));
    CHECK(city.owns(39, 26) && !city.owns(41, 26));
    CHECK(players[0].money == 900 && cities[0].stock == (std::vector<int>{0, 7, 5, 0, 0}));
    // Now it builds in its own land (paid from its own empty stock), and not a second city.
    CHECK(check_build(world, lookup, farm, 0, 20, 20, 0).placement.refusal == Refusal::TooExpensive);
    CHECK(check_build(world, lookup, kontor, 0, 52, 28, 0).placement.refusal == Refusal::SecondCity);  // beyond its land
    CHECK(!check_demolish(world, lookup, 0, 21, 29).ok);  // warehouses stay

    // A new game pays from the nearby ship even with enough materials in a city on another island.
    std::vector<City> settlements = {cities[0], cities[1]};
    std::vector<Player> players2 = {players[0], players[1]};
    players2[0].money = 1000;
    std::vector<Unit> units(2);
    units[0].kind = UnitKind::Ship;
    units[0].player = 1;  // not the player's
    units[0].x = 154.5f;
    units[0].y = 239.5f;
    units[0].cargo = {{1, 50}, {2, 50}};
    units[1].kind = UnitKind::Ship;
    units[1].player = 0;
    units[1].cargo = {{1, 2}, {2, 10}, {1, 2}, {3, 5}};  // tools in two holds, wood, food (ware 3)
    const std::vector<std::string> wares2 = {"UNUSED", "WERKZEUG", "HOLZ", "NAHRUNG", "ZIEGEL", "MAMOR"};
    settlements[0].stock = {0, 10, 10, 0, 0, 0};
    const auto remote_stock = settlements[0].stock;
    World with_ships{islands, settlements, players2, wares2, &names, &units};
    // The ship lies far away (at 0, 0), then 8 fields off the warehouse (152..155, 228..231).
    CHECK(check_build(with_ships, lookup, kontor, 0, 52, 28, 0).placement.refusal == Refusal::NoShip);
    units[1].x = 154.5f;
    units[1].y = 239.5f;
    units[1].cargo[2].tons = 0;
    const auto shortfall = check_build(with_ships, lookup, kontor, 0, 52, 28, 0);
    CHECK(shortfall.placement.refusal == Refusal::TooExpensive && shortfall.founds &&
          shortfall.ship == -1 && shortfall.nearby_ship == 1);
    units[1].cargo[2].tons = 2;
    const auto ship_check = check_build(with_ships, lookup, kontor, 0, 52, 28, 0);
    CHECK(ship_check.ok() && ship_check.founds && ship_check.city == -1 && ship_check.ship == 1);
    auto replay_islands = islands;
    auto replay_cities = settlements;
    auto replay_players = players2;
    auto replay_units = units;
    World restored{replay_islands, replay_cities, replay_players, wares2, &names, &replay_units};
    CHECK(build(with_ships, lookup, {1302}, 1302, 0, 52, 28, 0).ok() && settlements.size() == 3 && units[1].cargo.empty());
    CHECK(settlements.back().stock == (std::vector<int>{0, 1, 5, 5, 0, 0}) &&
          settlements[0].stock == remote_stock && players2[0].money == 900 && units[0].cargo.size() == 2);
    const std::vector<Action> actions{{Action::Kind::Found, 1302, 0, 52, 28, 0}};
    const auto loaded = parse_savegame(format_savegame("test.sze", actions), scenario);
    CHECK(loaded == actions && replay(restored, lookup, {1302}, loaded) == 1);
    CHECK(replay_cities.size() == 3 && replay_cities.back().stock == settlements.back().stock &&
          replay_cities[0].stock == remote_stock && replay_players[0].money == 900 && replay_units[1].cargo.empty());
    CHECK(replay(restored, lookup, {809}, {{Action::Kind::Found, 809, 1, 2, 2, 0}}) == 0 && replay_islands[1].buildings.empty());
}

void test_warehouse_upgrade() {
    const auto classes = parse_bgruppen(
        "[BGRUPPE]\nBGruppeNr: PIONIER\nWohnmax: 8\nBGruppeNr: SIEDLER\nWohnmax: 15\n"
        "BGruppeNr: BUERGER\nWohnmax: 200\n[BAUSTUFEN]\n"
        "Stufe: INFRA_STUFE_2B, 1, 50\nStufe: INFRA_STUFE_3B, 2, 200\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, level, gold, materials] : {
             std::tuple<std::uint16_t, const char*, int, std::array<int, 4>>{1302, "INFRA_EVER", 350, {5, 12, 0, 0}},
             {1304, "INFRA_STUFE_2B", 500, {5, 12, 0, 0}}, {1306, "INFRA_STUFE_3B", 800, {10, 8, 12, 0}}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = "KONTOR";
        object.size_x = object.size_y = 4;
        object.infra_min = level;
        object.build_gold = gold;
        object.build_materials = materials;
    }
    objects[540].id = 540;
    objects[540].kind = "BUERGER";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    std::vector<Island> islands(2);
    for (auto& island : islands) {
        island.width = island.height = 8;
        island.heights.assign(64, 48);
    }
    islands[0].buildings = {{1302, 1, 0, 48, 2, 3}, {1302, 1, 0, 40, 2, 3}};
    islands[1].buildings = {{540, 0, 0, 48, 1, 1}};
    std::vector<City> cities(2);
    for (int i = 0; i < 2; ++i) {
        auto& city = cities[static_cast<std::size_t>(i)];
        city.island = i;
        city.territory = {{0, 0, ~0ull}};
        city.stock = {0, 8, 20, 15, 7};
    }
    cities[0].buildings = {{2, 3, 7}};
    cities[0].buying.emplace(4, 20);
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 1000;
    std::vector<Unit> units(1);
    units[0].x = 7.5f;
    units[0].y = 5.5f;
    const std::vector<std::string> wares{"UNUSED", "WERKZEUG", "HOLZ", "ZIEGEL", "NAHRUNG"};
    Economy economy;
    const World world{islands, cities, players, wares, nullptr, &units, &classes, nullptr, &economy};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    Economy restored_economy;
    const World restored{saved_islands, saved_cities, saved_players, wares, nullptr, &units, &classes};
    settle(economy, world, lookup);

    cities[0].player = 1;
    CHECK(check_warehouse_upgrade(world, lookup, 0, 3, 4).refusal == Refusal::NotYourLand);
    cities[0].player = 0;
    economy.inhabitants.at({1, 1, 1, 540}) = 0;
    CHECK(check_warehouse_upgrade(world, lookup, 0, 3, 4).refusal == Refusal::Locked);
    economy.inhabitants.at({1, 1, 1, 540}) = 200;
    CHECK(!upgrade_warehouse(world, lookup, 0, 3, 4, 1306).ok() && players[0].money == 1000);
    CHECK(docked_city(world, lookup, 0) == 0);
    CHECK(upgrade_warehouse(world, lookup, 0, 3, 4, 1304).ok() && players[0].money == 850);
    CHECK(cities[0].stock == saved_cities[0].stock);
    CHECK(!upgrade_warehouse(world, lookup, 0, 3, 4, 1304).ok() && players[0].money == 850);
    cities[0].stock[3] = 11;
    CHECK(upgrade_warehouse(world, lookup, 0, 3, 4, 1306).refusal == Refusal::TooExpensive);
    CHECK(islands[0].buildings.front().id == 1304 && players[0].money == 850 && cities[1].stock[3] == 15);
    cities[0].stock[3] = 15;
    CHECK(upgrade_warehouse(world, lookup, 0, 3, 4, 1306).ok());
    CHECK(!check_warehouse_upgrade(world, lookup, 0, 3, 4).id && docked_city(world, lookup, 0) == 0);
    CHECK(islands[0].buildings.size() == 2 && islands[0].buildings[0].id == 1306 && islands[0].buildings[1].id == 1306);
    CHECK(islands[0].buildings[0].rotation == 1 && islands[0].buildings[1].height == 40);
    CHECK(cities[0].buildings[0].warehouse == 7 && cities[0].territory[0].mask == ~0ull && cities[0].buying.at(4) == 20);
    CHECK(cities[0].stock == (std::vector<int>{0, 3, 20, 3, 7}) && players[0].money == 550);

    const std::vector<Action> actions{{Action::Kind::UpgradeWarehouse, 1304, 0, 2, 3},
                                      {Action::Kind::UpgradeWarehouse, 1306, 0, 2, 3}};
    std::string scenario;
    const auto saved = parse_savegame(format_savegame("test.sze", actions), scenario);
    CHECK(saved == actions && replay(restored, lookup, {}, saved, &restored_economy) == actions.size());
    CHECK(saved_islands[0].buildings.front().id == 1306 && saved_players[0].money == players[0].money &&
          saved_cities[0].stock == cities[0].stock);
}

void test_market_territory() {
    AnlageInfo market;
    market.id = 1301;
    market.kind = "MARKT";
    market.infra_min = "INFRA_EVER";
    market.size_x = market.size_y = 2;
    market.reach = 5;
    market.build_gold = 100;
    market.build_materials[1] = 1;
    AnlageInfo house;
    house.id = 501;
    house.kind = "PIONIER";
    house.infra_min = "INFRA_EVER";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        if (id == market.id) return &market;
        return id == house.id ? &house : nullptr;
    };
    const std::vector<std::uint16_t> ids{1301, 501};
    const std::vector<std::string> wares{"UNUSED", "HOLZ"};
    std::vector<Island> islands(1);
    islands[0].width = 40;
    islands[0].height = 24;
    islands[0].gfx.assign(40 * 24, 0);
    islands[0].heights.assign(40 * 24, 48);
    std::vector<City> cities(2);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {0, 5};
    cities[1].player = 1;
    cities[1].island = 0;
    cities[1].territory = {{8, 8, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 300;
    World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    World restored{saved_islands, saved_cities, saved_players, wares};

    CHECK(check_build(world, lookup, house, 0, 12, 3, 0).placement.refusal == Refusal::NotYourLand);
    CHECK(check_build(world, lookup, market, 0, 8, 8, 0).placement.refusal == Refusal::NotYourLand);
    const auto preview = check_build(world, lookup, market, 0, 6, 4, 0);
    CHECK(preview.ok() && !preview.market_territory.empty() && !cities[0].owns(12, 3));
    CHECK(build(world, lookup, ids, 1301, 0, 6, 4, 0).ok());
    CHECK(cities[0].owns(12, 3) && cities[0].owns(5, 10) && !cities[0].owns(9, 8) && cities[1].owns(9, 8));
    CHECK(build(world, lookup, ids, 501, 0, 12, 3, 0).ok());
    CHECK(!demolish(world, lookup, ids, 0, 6, 4).ok && cities[0].market_claims.size() == 1);
    CHECK(build(world, lookup, ids, 1301, 0, 9, 4, 0).ok());
    CHECK(cities[0].buildings.size() == 2 && cities[0].buildings[1].warehouse == 2);
    CHECK(demolish(world, lookup, ids, 0, 6, 4).ok);
    CHECK(cities[0].owns(12, 3) && !cities[0].owns(5, 10) && cities[0].buildings.size() == 1);
    CHECK(!check_demolish(world, lookup, 0, 9, 4).ok);
    CHECK(demolish(world, lookup, ids, 0, 12, 3).ok && demolish(world, lookup, ids, 0, 9, 4).ok);
    CHECK(cities[0].owns(7, 7) && !cities[0].owns(12, 3) && cities[0].territory.size() == 1);
    CHECK(cities[0].market_claims.empty() && cities[0].buildings.empty() && cities[0].stock[1] == 3 && players[0].money == 100);

    const std::vector<Action> actions{
        {Action::Kind::Market, 1301, 0, 6, 4, 0},
        {Action::Kind::Build, 501, 0, 12, 3, 0},
        {Action::Kind::Market, 1301, 0, 9, 4, 0},
        {Action::Kind::Demolish, 0, 0, 6, 4},
        {Action::Kind::Demolish, 0, 0, 12, 3},
        {Action::Kind::Demolish, 0, 0, 9, 4},
    };
    std::string scenario;
    const auto loaded = parse_savegame(format_savegame("test.sze", actions), scenario);
    CHECK(loaded == actions && replay(restored, lookup, ids, loaded) == actions.size());
    CHECK(saved_islands[0].buildings.empty() && saved_cities[0].market_claims.empty() &&
          saved_cities[0].territory.size() == 1 && saved_cities[0].stock == cities[0].stock &&
          saved_players[0].money == players[0].money);
    CHECK(replay(restored, lookup, ids, {{Action::Kind::Build, 1301, 0, 6, 4, 0}}) == 1);
    CHECK(saved_cities[0].market_claims.empty() && !saved_cities[0].owns(12, 3));
}

void test_economy() {
    // A city with a fisherman (no ware for raw material: always works), a weaver (wool -> cloth), a
    // market stall (sells cloth: produces nothing) and, outside the city, another fisherman.
    std::map<std::uint16_t, AnlageInfo> objects;
    const auto add = [&](std::uint16_t id, const char* kind, const char* ware, const char* raw, float seconds, int working, int idle) {
        AnlageInfo o;
        o.id = id;
        o.kind = kind;
        o.ware = ware;
        o.raw = raw;
        o.production_seconds = seconds;
        o.upkeep_working = working;
        o.upkeep_idle = idle;
        objects[id] = o;
    };
    add(810, "FISCHER", "NAHRUNG", "FISCH", 15, 20, 12);
    add(1001, "HANDWERK", "STOFFE", "WOLLE", 10, 15, 10);
    add(1314, "MARKTSTAND", "STOFFE", "UNUSED", 5, 0, 0);
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares = {"UNUSED", "NAHRUNG", "WOLLE", "STOFFE"};
    CHECK(production_wares(objects[810], wares).product == 1 && production_wares(objects[810], wares).input == -1);
    CHECK(production_wares(objects[1001], wares).product == 3 && production_wares(objects[1001], wares).input == 2);
    CHECK(production_wares(objects[1314], wares).product == -1);
    std::vector<Island> islands(1);
    islands[0].width = islands[0].height = 16;
    islands[0].gfx.assign(256, 0);
    islands[0].heights.assign(256, 48);
    islands[0].buildings = {IslandObject{810, 0, 0, 48, 1, 1}, IslandObject{810, 0, 0, 48, 1, 1},  // stored twice
                            IslandObject{1001, 0, 0, 48, 4, 4}, IslandObject{1314, 0, 0, 48, 6, 1},
                            IslandObject{810, 0, 0, 48, 12, 12}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 1000;
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {TerritoryBlock{0, 0, ~0ull}};
    cities[0].stock = {0, 0, 1, 0};
    World world{islands, cities, players, wares};
    Economy economy;
    for (int s = 0; s < 60; ++s) step(economy, world, lookup);
    // 4 tons of food; 1 ton of cloth from the one ton of wool, then the weaver waits.
    CHECK(economy.seconds == 60 && cities[0].stock == (std::vector<int>{0, 4, 0, 1}));
    // Upkeep: fisherman 20 a minute; weaver 10 s working (15 a minute), 50 s idle (10 a minute): 30.83.
    CHECK(players[0].money == 970 && economy.owed > 0.8 && economy.owed < 0.9);
    const auto first_minute = recent_cash_flow(economy);
    CHECK(first_minute.upkeep == 30 && first_minute.operating() == -30 && first_minute.net() == -30);
    const auto report = step(economy, world, lookup);
    CHECK(report.working == 1 && report.idle == 1);

    // Waits in savegames run the economy again.
    std::vector<City> cities2(1, cities[0]);
    cities2[0].stock = {0, 0, 1, 0};
    std::vector<Player> players2(1, players[0]);
    players2[0].money = 1000;
    World world2{islands, cities2, players2, wares};
    Economy again;
    Action wait;
    wait.kind = Action::Kind::Wait;
    wait.seconds = 61;
    CHECK(replay(world2, lookup, {}, {wait}, &again) == 1 && again.seconds == 61 && cities2[0].stock == cities[0].stock &&
          players2[0].money == players[0].money);
    CHECK(recent_cash_flow(again).net() == recent_cash_flow(economy).net());
    const auto opening_balance = players[0].money;
    for (int s = 0; s < 60; ++s) step(economy, world, lookup);
    CHECK(recent_cash_flow(economy).net() == players[0].money - opening_balance);
}

void test_market_supply() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds, reach] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float, int>{1001, "HANDWERK", "STOFFE", "WOLLE", 2, 3},
             {815, "FARM", "WOLLE", "", 1, 0}, {1302, "KONTOR", "", "", 0, 2},
             {1301, "MARKT", "", "", 0, 4}, {1303, "MARKT", "", "", 0, 20}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.infra_min = "INFRA_EVER";
        object.ware = ware;
        object.raw = raw;
        object.production_seconds = seconds;
        object.reach = reach;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"UNUSED", "WOLLE", "STOFFE"};
    std::vector<Island> islands(1);
    auto& island = islands[0];
    island.width = 16;
    island.height = 8;
    island.heights.assign(128, 48);
    island.buildings = {{1001, 0, 0, 48, 11, 1}, {815, 0, 0, 48, 13, 1},
                        {1302, 0, 0, 48, 0, 1}, {1303, 0, 0, 48, 12, 3}};
    std::vector<City> cities(2);
    cities[0].island = 0;
    const auto foreign_field = 1ull << (3 * 8 + 4);
    cities[0].territory = {{0, 0, ~0ull}, {8, 0, ~foreign_field}};
    cities[0].stock = {0, 1, 0};
    cities[1].island = 0;
    cities[1].player = 1;
    cities[1].territory = {{8, 0, foreign_field}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 100;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};
    auto old_islands = islands;
    auto old_cities = cities;
    auto old_players = players;
    const World old_world{old_islands, old_cities, old_players, wares};
    Economy economy;
    economy.economy_rules = EconomyRules::MarketRange;

    CHECK(step(economy, world, lookup).idle == 1);
    CHECK(cities[0].stock[1] == 1 && island.buildings[1].local_stock == 1);
    CHECK(step(economy, world, lookup).produced == 2);
    CHECK(cities[0].stock == (std::vector<int>{0, 1, 0}) &&
          island.buildings[0].local_stock == 1 && island.buildings[1].local_stock == 1);
    CHECK(build(world, lookup, {}, 1301, 0, 10, 1, 0).ok());
    step(economy, world, lookup);
    CHECK(cities[0].stock == (std::vector<int>{0, 2, 1}) && island.buildings[0].local_stock == 0);
    CHECK(demolish(world, lookup, {}, 0, 13, 1).ok);
    step(economy, world, lookup);
    CHECK(cities[0].stock == (std::vector<int>{0, 1, 1}) && island.buildings[0].local_stock == 1);
    step(economy, world, lookup);
    CHECK(demolish(world, lookup, {}, 0, 10, 1).ok);
    CHECK(step(economy, world, lookup).idle == 1);
    CHECK(cities[0].stock == (std::vector<int>{0, 1, 2}) && island.buildings[0].local_stock == 0);

    const auto wait = [](int seconds) {
        Action a{Action::Kind::Wait};
        a.seconds = seconds;
        return a;
    };
    const std::vector<Action> history{wait(2), {Action::Kind::Market, 1301, 0, 10, 1}, wait(1),
        {Action::Kind::Demolish, 0, 0, 13, 1}, wait(2), {Action::Kind::Demolish, 0, 0, 10, 1}, wait(1)};
    std::string scenario;
    Economy replay_economy;
    const auto saved = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(saved, scenario, &replay_economy.economy_rules);
    CHECK(saved.starts_with("a1503-save 2\n") && actions == history &&
          replay_economy.economy_rules == EconomyRules::MarketRange);
    CHECK(replay(restored, lookup, {}, actions, &replay_economy) == actions.size());
    CHECK(saved_cities[0].stock == cities[0].stock && saved_islands[0].buildings[0].local_stock == island.buildings[0].local_stock);
    Economy old_economy;
    const auto old_actions = parse_savegame("a1503-save 1\r\nscenario test.sze\r\nwait 2\r\n", scenario, &old_economy.economy_rules);
    CHECK(old_economy.economy_rules == EconomyRules::SharedStock && replay(old_world, lookup, {}, old_actions, &old_economy) == 1);
    CHECK(old_cities[0].stock == (std::vector<int>{0, 2, 1}) && old_islands[0].buildings[0].local_stock == 0);
}

void test_natural_resources() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float>{801, "PLANTAGE", "HOLZ", "BAUM", 2},
             {811, "PLANTAGE", "KORN", "GETREIDE", 2}, {810, "FISCHER", "NAHRUNG", "FISCH", 1},
             {712, "ROHSTWACHS", "UNUSED", "", 0}, {713, "ROHSTOFF", "GETREIDE", "", 0},
             {714, "ROHSTDUERR", "UNUSED", "", 0}, {705, "ROHSTOFF", "FLACHSBAUM", "", 0},
             {105, "ROHSTOFF", "BAUM", "", 0}, {2550, "ZIERDE", "", "", 0}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.infra_min = "INFRA_EVER";
        object.ware = ware;
        object.raw = raw;
        object.production_seconds = seconds;
        object.reach = 3;
        object.upkeep_idle = 5;
        object.upkeep_working = 10;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"HOLZ", "KORN", "NAHRUNG"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 16;
    island.gfx.assign(256, 0);
    island.heights.assign(256, 48);
    island.objects = {{105, 0, 0, 48, 7, 2}, {713, 0, 0, 48, 1, 2}};
    island.buildings = {{811, 0, 0, 48, 2, 2}, {801, 0, 0, 48, 5, 2}, {810, 0, 0, 48, 0, 0},
                        {705, 0, 0, 48, 2, 3}, {713, 0, 0, 48, 5, 3}, {714, 0, 0, 48, 3, 3}};
    std::vector<City> cities(2);
    const auto foreign_field = 1ull << (2 * 8 + 1);
    cities[0].island = cities[1].island = 0;
    cities[0].territory = {{0, 0, ~foreign_field}};
    cities[1].territory = {{0, 0, foreign_field}};
    cities[1].player = 1;
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 100;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};

    Economy economy;
    economy.economy_rules = EconomyRules::NaturalResources;
    const auto first = step(economy, world, lookup);
    CHECK(first.working == 2 && first.idle == 1 && first.produced == 1);
    CHECK(step(economy, world, lookup).produced == 2);
    CHECK(island.buildings[0].local_stock == 0 && island.buildings[1].local_stock == 1);
    CHECK(build(world, lookup, {}, 712, 0, 3, 2, 0).ok());
    CHECK(step(economy, world, lookup).produced == 1 && island.buildings[0].local_stock == 0);
    CHECK(step(economy, world, lookup).produced == 3 && island.buildings[0].local_stock == 1);
    CHECK(demolish(world, lookup, {}, 0, 3, 2).ok);
    CHECK(build(world, lookup, {}, 2550, 0, 7, 2, 0).ok());
    CHECK(step(economy, world, lookup).idle == 2 && island.buildings[1].local_stock == 2);

    Action wait{Action::Kind::Wait};
    wait.seconds = 2;
    Action last = wait;
    last.seconds = 1;
    const std::vector<Action> history{wait, {Action::Kind::Build, 712, 0, 3, 2}, wait,
        {Action::Kind::Demolish, 0, 0, 3, 2}, {Action::Kind::Build, 2550, 0, 7, 2}, last};
    std::string scenario;
    Economy loaded;
    const auto saved = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(saved, scenario, &loaded.economy_rules);
    CHECK(saved.starts_with("a1503-save 4\n") && actions == history && loaded.economy_rules == EconomyRules::NaturalResources);
    CHECK(replay(restored, lookup, {}, actions, &loaded) == actions.size());
    CHECK(saved_islands[0].buildings[0].local_stock == 1 && saved_islands[0].buildings[1].local_stock == 2 &&
          saved_islands[0].buildings[2].local_stock == 5 && saved_players[0].money == players[0].money);
    Economy old;
    const auto old_actions = parse_savegame("a1503-save 3\nscenario test.sze\nwait 2\n", scenario, &old.economy_rules);
    CHECK(old.economy_rules == EconomyRules::ResidentSales && replay(restored, lookup, {}, old_actions, &old) == 1);
    CHECK(saved_islands[0].buildings[0].local_stock == 2 && saved_islands[0].buildings[1].local_stock == 3);
}

void test_crop_growth() {
    std::map<std::uint16_t, AnlageInfo> objects;
    auto& farm = objects[811];
    farm.id = 811;
    farm.kind = "PLANTAGE";
    farm.ware = "KORN";
    farm.raw = "GETREIDE";
    farm.reach = 3;
    farm.production_seconds = 1;
    auto& growing = objects[712];
    growing.id = 712;
    growing.kind = "ROHSTWACHS";
    growing.infra_min = "INFRA_EVER";
    growing.production_seconds = 4;
    growing.sets.emplace_back();
    growing.sets.back().type = kSetPlant;
    growing.sets.back().frames = 5;
    auto& mature = objects[713];
    mature.id = 713;
    mature.kind = "ROHSTOFF";
    mature.ware = "GETREIDE";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"KORN"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.heights.assign(64, 48);
    island.buildings = {{811, 0, 0, 48, 2, 2}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};
    auto old_islands = islands;
    auto old_cities = cities;
    auto old_players = players;
    const World previous{old_islands, old_cities, old_players, wares};

    Economy economy;
    economy.economy_rules = EconomyRules::CropGrowthAndTaverns;
    const auto advance = [&](int seconds) {
        for (int s = 0; s < seconds; ++s) step(economy, world, lookup);
    };
    CHECK(build(world, lookup, {}, 712, 0, 3, 2, 0).ok());
    const auto first = step(economy, world, lookup);
    CHECK(first.idle == 1 && first.plant_islands_changed == std::vector<int>{0} && island.buildings[1].counter == 5);
    advance(2);
    CHECK(island.buildings[1].id == 712 && island.buildings[0].local_stock == 0);
    CHECK(step(economy, world, lookup).working == 1 && island.buildings[1].id == 713 &&
          island.buildings[0].crop_yield_percent == 4);
    CHECK(build(world, lookup, {}, 712, 0, 2, 3, 0).ok());
    advance(11);
    CHECK(island.buildings[2].id == 713 && island.buildings[0].local_stock == 0 &&
          island.buildings[0].crop_yield_percent == 9);
    advance(1);
    CHECK(island.buildings[0].local_stock == 1);
    CHECK(demolish(world, lookup, {}, 0, 2, 3).ok);
    advance(21);
    CHECK(island.buildings[0].local_stock == 1);
    advance(1);
    CHECK(island.buildings[0].local_stock == 2);

    const auto wait = [](int seconds) {
        Action action{Action::Kind::Wait};
        action.seconds = seconds;
        return action;
    };
    const Action plant{Action::Kind::Build, 712, 0, 3, 2};
    const std::vector<Action> history{plant, wait(4), {Action::Kind::Build, 712, 0, 2, 3},
        wait(12), {Action::Kind::Demolish, 0, 0, 2, 3}, wait(22)};
    std::string scenario;
    Economy loaded;
    const auto save = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(save, scenario, &loaded.economy_rules);
    CHECK(save.starts_with("a1503-save 7\n") && loaded.economy_rules == EconomyRules::CropGrowthAndTaverns);
    CHECK(replay(restored, lookup, {}, actions, &loaded) == history.size());
    CHECK(saved_islands[0].buildings[0].local_stock == 2 && saved_islands[0].buildings[1].id == 713);
    Economy old;
    old.economy_rules = EconomyRules::TimedCollection;
    CHECK(replay(previous, lookup, {}, {plant, wait(3)}, &old) == 2);
    CHECK(old_islands[0].buildings[1].id == 712 && old_islands[0].buildings[0].local_stock == 3);
}

void test_harvest_cycles() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float>{104, "ROHSTWACHS", "", "", 3},
             {105, "ROHSTOFF", "BAUM", "", 0}, {712, "ROHSTWACHS", "", "", 3},
             {713, "ROHSTOFF", "GETREIDE", "", 0}, {801, "PLANTAGE", "HOLZ", "BAUM", 1},
             {811, "PLANTAGE", "KORN", "GETREIDE", 0.02f}, {2520, "STRASSE", "", "", 0}}) {
        auto& info = objects[id];
        info.id = id;
        info.kind = kind;
        info.ware = ware;
        info.raw = raw;
        info.infra_min = "INFRA_EVER";
        info.production_seconds = seconds;
        info.reach = 3;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"HOLZ", "KORN"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.heights.assign(64, 48);
    island.objects = {{105, 0, 0, 48, 2, 3}, {105, 0, 0, 48, 2, 3}};
    island.buildings = {{801, 0, 0, 48, 2, 2}, {801, 0, 0, 48, 3, 3}, {811, 0, 0, 48, 5, 4},
                        {713, 0, 19, 48, 5, 5}, {713, 0, 19, 48, 5, 5}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};
    auto old_islands = islands;
    auto old_cities = cities;
    auto old_players = players;
    const World old_world{old_islands, old_cities, old_players, wares};

    Economy economy;
    economy.economy_rules = EconomyRules::HarvestCycles;
    const auto first = step(economy, world, lookup);
    CHECK(first.produced == 2 && first.idle == 1 && first.plant_islands_changed == std::vector<int>{0});
    CHECK(island.objects[0].id == 104 && island.objects[1].id == 104 &&
          island.buildings[0].local_stock == 1 && island.buildings[1].local_stock == 0);
    CHECK(island.buildings[0].ready_trees == 0 && island.buildings[1].ready_trees == 0);
    CHECK(island.buildings[2].crop_yield_percent == 4 && island.buildings[3].harvested_tons == 1);
    CHECK(step(economy, world, lookup).produced == 1 && island.buildings[3].harvested_tons == 2);
    CHECK(step(economy, world, lookup).produced == 1 && island.buildings[3].id == 712 && island.buildings[4].id == 712);
    CHECK(step(economy, world, lookup).produced == 1 && island.buildings[0].local_stock == 2);
    CHECK(build(world, lookup, {}, 2520, 0, 2, 3, 0).ok() && island.objects.empty());
    CHECK(step(economy, world, lookup).produced == 0 && island.buildings[2].crop_yield_percent == 0);
    CHECK(step(economy, world, lookup).produced == 1 && island.buildings[3].id == 713 && island.buildings[2].local_stock == 4);

    Action wait{Action::Kind::Wait};
    wait.seconds = 4;
    Action more = wait;
    more.seconds = 2;
    const std::vector<Action> actions{wait, {Action::Kind::Build, 2520, 0, 2, 3}, more};
    Economy loaded;
    std::string scenario;
    const auto save = format_savegame("test.sze", actions, economy.economy_rules);
    const auto restored_actions = parse_savegame(save, scenario, &loaded.economy_rules);
    CHECK(save.starts_with("a1503-save 9\n") && loaded.economy_rules == EconomyRules::HarvestCycles);
    CHECK(replay(restored, lookup, {}, restored_actions, &loaded) == actions.size());
    CHECK(saved_islands[0].objects.empty() && saved_islands[0].buildings[2].local_stock == 4 &&
          saved_islands[0].buildings[3].harvested_tons == 1);
    CHECK(saved_islands[0].buildings[2].natural_inputs == island.buildings[2].natural_inputs);
    Economy old;
    old.economy_rules = EconomyRules::TavernDeliveries;
    CHECK(step(old, old_world, lookup).produced == 3 && old_islands[0].objects[0].id == 105);
}

void test_resource_growth_status() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float>{104, "ROHSTWACHS", "", "", 10},
             {105, "ROHSTOFF", "BAUM", "", 0}, {712, "ROHSTWACHS", "", "", 10},
             {713, "ROHSTOFF", "GETREIDE", "", 0}, {801, "PLANTAGE", "HOLZ", "BAUM", 100},
             {811, "PLANTAGE", "KORN", "GETREIDE", 100}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.ware = ware;
        object.raw = raw;
        object.production_seconds = seconds;
        object.reach = 3;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto found = objects.find(id);
        return found == objects.end() ? nullptr : &found->second;
    };
    const std::vector<std::string> wares{"HOLZ", "KORN"};
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = land.height = 8;
    land.heights.assign(64, 48);
    land.gfx.assign(64, 0);
    land.fertility.assign(64, 60);
    land.fertility[4*8 + 4] = 0;
    land.buildings = {{811, 0, 0, 48, 3, 3}, {712, 0, 0, 48, 3, 4},
                      {713, 0, 0, 48, 4, 3}, {713, 0, 0, 48, 4, 4}, {713, 0, 0, 48, 7, 7},
                      {712, 0, 0, 48, 2, 3}};
    land.objects = {{712, 0, 0, 48, 3, 4}}; // duplicated scenario record
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~(1ull << (3*8 + 2))}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    Economy economy;
    economy.economy_rules = EconomyRules::CropSuitability;
    const World world{islands, cities, players, wares, nullptr, nullptr, nullptr, nullptr, &economy};
    CHECK(step(economy, world, lookup).produced == 0);
    const auto status = land.buildings[0].natural_inputs[0];
    CHECK(status.ready == 1 && status.growing == 1 && status.infertile == 1 && status.dormant == 0);
    CHECK(status.required == 22 && status.next_ready_seconds == 9 && status.next_x == 3 && status.next_y == 4);
    CHECK(land.buildings[0].production_state[0] == ProductionState::Working);
    CHECK(set_production(world, lookup, 0, 3, 3, 811, {true, true, true}));
    const auto progress = land.buildings[0].production_progress;
    step(economy, world, lookup);
    CHECK(land.buildings[0].natural_inputs[0].next_ready_seconds == 8);
    CHECK(land.buildings[0].production_progress == progress);
    for (int i = 0; i < 8; ++i) step(economy, world, lookup);
    CHECK(land.buildings[0].natural_inputs[0].ready == 2 && land.buildings[0].natural_inputs[0].growing == 0);
    CHECK(land.buildings[0].natural_inputs[0].next_ready_seconds == -1);
    land.objects.clear();
    land.buildings = {{811, 0, 0, 48, 3, 3}, {712, 0, 0, 48, 3, 4}};
    step(economy, world, lookup);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::ResourcesGrowing);
    CHECK(production_description(objects[811], land.buildings[0], wares, economy.economy_rules) == "Waiting for growth");
    CHECK(!production_has_problem(objects[811], land.buildings[0], wares, economy.economy_rules));
    land.fertility.assign(64, 0);
    step(economy, world, lookup);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::InfertileFields);
    CHECK(land.buildings[0].natural_inputs[0].infertile == 1 && land.buildings[0].natural_inputs[0].growing == 0);
    CHECK(production_has_problem(objects[811], land.buildings[0], wares, economy.economy_rules));
    land.buildings.resize(1);
    step(economy, world, lookup);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::NoResources);
    CHECK(land.buildings[0].natural_inputs[0].required == 22 && land.buildings[0].natural_inputs[0].ready == 0);
    land.buildings = {{801, 0, 0, 48, 3, 3}};
    land.objects = {{104, 0, 0, 48, 3, 4}};
    step(economy, world, lookup);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::ResourcesDormant);
    CHECK(land.buildings[0].natural_inputs[0].dormant == 1 && land.buildings[0].natural_inputs[0].growing == 0);
    CHECK(production_has_problem(objects[801], land.buildings[0], wares, economy.economy_rules));
    land.objects[0].growth_seconds = 0;
    step(economy, world, lookup);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::ResourcesGrowing);
    CHECK(land.buildings[0].natural_inputs[0].growing == 1 && land.buildings[0].natural_inputs[0].next_ready_seconds == 9);
    CHECK(!production_has_problem(objects[801], land.buildings[0], wares, economy.economy_rules));
    land.objects.clear();
    land.buildings.push_back({104, 0, 0, 48, 3, 4});
    step(economy, world, lookup);
    CHECK(land.buildings[0].natural_inputs[0].growing == 1); // planted trees grow under these rules
    economy.economy_rules = EconomyRules::CropGrowthAndTaverns;
    step(economy, world, lookup);
    CHECK(land.buildings[0].natural_inputs[0].required == 0); // no unsupported survey in older rules
}

void test_irrigation() {
    std::map<std::uint16_t, AnlageInfo> objects;
    objects[811].id = 811;
    objects[811].kind = "PLANTAGE";
    objects[811].ware = "KORN";
    objects[811].raw = "GETREIDE";
    objects[811].production_seconds = 1;
    objects[811].reach = 3;
    objects[713].id = 713;
    objects[713].kind = "ROHSTOFF";
    objects[713].ware = "GETREIDE";
    for (auto id : {std::uint16_t{1341}, std::uint16_t{1342}}) {
        objects[id].id = id;
        objects[id].kind = "BRUNNEN";
        objects[id].reach = 4;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.heights.assign(64, 48);
    island.fertility.assign(64, 10);
    island.fertility[3 * 8 + 4] = 5;
    island.buildings = {{811, 0, 0, 48, 4, 2}, {713, 0, 19, 48, 4, 3}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const std::vector<std::string> wares{"KORN"};
    const World world{islands, cities, players, wares};
    Economy economy;
    economy.economy_rules = EconomyRules::MountainMines;
    step(economy, world, lookup);
    CHECK(island.buildings[0].crop_yield_percent == 4);
    economy.economy_rules = EconomyRules::CivicResearch;
    step(economy, world, lookup);
    CHECK(island.buildings[0].crop_yield_percent == 2);
    island.buildings.push_back({1341, 0, 0, 48, 5, 3});
    step(economy, world, lookup);
    CHECK(island.buildings[0].crop_yield_percent == 3);
    island.buildings.push_back({1342, 0, 0, 48, 5, 4});
    island.buildings[0].production_progress[0] = 0;
    for (int i = 0; i < 39; ++i) step(economy, world, lookup);
    CHECK(island.buildings[0].local_stock == 1);
    CHECK(std::abs(island.buildings[0].production_progress[0] - (39 * 0.9 / 22 - 1)) < 1e-9);
    island.fertility[3 * 8 + 4] = 0;
    island.buildings.resize(2);
    step(economy, world, lookup);
    CHECK(island.buildings[0].crop_yield_percent == 0 &&
          island.buildings[0].production_state[0] == ProductionState::Waiting);
}

void test_crop_suitability_production() {
    Island sample;
    sample.width = sample.height = 1;
    sample.has_crop_records = true;
    for (const auto& crop : special_crops()) {
        for (int climate = 0; climate < 6; ++climate) {
            sample.climate = climate;
            for (const bool native : {false, true}) {
                sample.crop_records = native ? std::vector<std::string>{std::string(crop.record)} : std::vector<std::string>{};
                const int factor = !(crop.climates & (1u << climate)) ? 0 : native ? 100 : 50;
                for (const int soil : {0, 5, 10}) {
                    sample.fertility = {static_cast<std::uint8_t>(soil)};
                    for (const int bonus : {0, 20, 40}) {
                        CHECK(effective_crop_fertility(sample, crop.record, 0, 0, bonus) ==
                              std::min(100, soil*10 + bonus)*factor/100);
                    }
                }
            }
        }
    }
    sample.climate = 2;
    sample.crop_records = {"KRÄUTER"};
    sample.fertility = {10};
    CHECK(effective_crop_fertility(sample, "KR\xC4UTER", 0, 0) == 100);
    CHECK(effective_crop_fertility(sample, "GETREIDE", 0, 0) == 100);
    sample.has_crop_records = false;
    CHECK(effective_crop_fertility(sample, "WEINTRAUBEN", 0, 0) == 100);
    sample.has_crop_records = true;
    sample.climate = -1;
    CHECK(effective_crop_fertility(sample, "WEINTRAUBEN", 0, 0) == 100);

    std::map<std::uint16_t, AnlageInfo> objects;
    objects[811] = AnlageInfo{.id = 811, .kind = "PLANTAGE"};
    objects[811].ware = "KORN";
    objects[811].raw = "WEINTRAUBEN";
    objects[811].production_seconds = 1;
    objects[811].reach = 4;
    objects[713] = AnlageInfo{.id = 713, .kind = "ROHSTOFF"};
    objects[713].ware = "WEINTRAUBEN";
    objects[1341] = AnlageInfo{.id = 1341, .kind = "BRUNNEN"};
    objects[1341].reach = 4;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = land.height = 8;
    land.heights.assign(64, 48);
    land.fertility.assign(64, 10);
    land.has_crop_records = true;
    land.climate = 2;
    land.buildings = {{811, 0, 0, 48, 4, 2}, {713, 0, 19, 48, 4, 3}};
    const auto initial = islands;
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const std::vector<std::string> wares{"KORN"};
    const World world{islands, cities, players, wares};
    Economy economy;
    economy.economy_rules = EconomyRules::CropSuitability;
    step(economy, world, lookup);
    CHECK(std::abs(land.buildings[0].production_progress[0] - 0.5/49) < 1e-9);
    land.crop_records = {"WEINTRAUBEN"};
    land.buildings[0].production_progress[0] = 0;
    step(economy, world, lookup);
    CHECK(std::abs(land.buildings[0].production_progress[0] - 1.0/49) < 1e-9);
    land.crop_records.clear();
    land.fertility.assign(64, 5);
    land.buildings.push_back({1341, 0, 0, 48, 5, 3});
    land.buildings[0].production_progress[0] = 0;
    step(economy, world, lookup);
    CHECK(std::abs(land.buildings[0].production_progress[0] - 0.35/49) < 1e-9);
    land.climate = 0;
    land.buildings[0].production_progress[0] = 0;
    step(economy, world, lookup);
    CHECK(land.buildings[0].production_progress[0] == 0 &&
          land.buildings[0].production_state[0] == ProductionState::Waiting);
    CHECK(land.buildings[0].production_issue[0] == ProductionIssue::InfertileFields);
    islands = initial;
    Economy legacy;
    legacy.economy_rules = EconomyRules::ShipCapacity;
    step(legacy, world, lookup);
    CHECK(std::abs(islands[0].buildings[0].production_progress[0] - 1.0/49) < 1e-9);
    islands = initial;
    Economy replayed;
    const Action wait{.kind = Action::Kind::Wait, .seconds = 60};
    std::string scenario;
    const auto saved = format_savegame("crops.sze", {wait}, EconomyRules::CropSuitability);
    const auto actions = parse_savegame(saved, scenario, &replayed.economy_rules);
    CHECK(replayed.economy_rules == EconomyRules::CropSuitability && replay(world, lookup, {}, actions, &replayed) == 1);
    CHECK(islands[0].buildings[0].local_stock == 0);
    CHECK(std::abs(islands[0].buildings[0].production_progress[0] - 30.0/49) < 1e-9);
}

void test_crop_site_survey() {
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = land.height = 8;
    land.heights.assign(64, 48);
    land.fertility.assign(64, 5);
    land.has_crop_records = true;
    land.climate = 2;
    std::vector<City> cities(2);
    for (auto& city : cities) {
        city.island = 0;
        city.territory = {{0, 0, ~0ull}};
    }
    cities[1].territory.clear();
    std::vector<Player> players(1);
    players[0].kind = 8;
    const std::vector<std::string> wares;
    Economy economy;
    economy.economy_rules = EconomyRules::CropSuitability;
    const World world{islands, cities, players, wares, nullptr, nullptr, nullptr, nullptr, &economy};
    AnlageInfo farm;
    farm.id = 822;
    farm.kind = "PLANTAGE";
    farm.raw = "WEINTRAUBEN";
    farm.production_seconds = 1;
    farm.size_x = 2;
    farm.size_y = 3;
    farm.reach = 3;
    AnlageInfo well;
    well.id = 1341;
    well.reach = 20;
    well.size_x = well.size_y = 1;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* { return id == well.id ? &well : nullptr; };
    for (int rotation = 0; rotation < 4; ++rotation) {
        const auto report = survey_crop_site(world, lookup, farm, 0, 3, 3, rotation, 0);
        CHECK(report && report->fields > 0 && report->fertility == 25 && report->minimum == 25 && report->maximum == 25);
    }
    CHECK(!survey_crop_site(world, lookup, farm, -1, 3, 3, 0, 0));
    CHECK(!survey_crop_site(world, lookup, farm, 0, 3, 3, 0, -1));
    const auto empty = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 1);
    CHECK(empty && empty->fields == 0 && empty->fertility == 0 && empty->minimum == 0);
    land.buildings.push_back({1341, 0, 0, 48, 1, 1});
    auto report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fertility == 35 && report->irrigated_fields == report->fields);
    land.buildings.push_back({1341, 0, 0, 48, 2, 1});
    report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fertility == 35); // well bonuses do not stack
    land.crop_records = {"WEINTRAUBEN"};
    report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fertility == 70);
    economy.economy_rules = EconomyRules::ShipCapacity;
    land.crop_records.clear();
    report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fertility == 70); // older rules ignore ANBAU
    economy.economy_rules = EconomyRules::CropSuitability;
    land.climate = 0;
    report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fertility == 0);
    land.has_crop_records = false;
    report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fertility == 70);
    const int count = report->fields;
    land.heights.assign(64, 0);
    report = survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0);
    CHECK(report && report->fields == 0 && count > 0); // water excluded
    land.heights.assign(64, 48);
    land.climate = 2;
    land.has_crop_records = true;
    land.crop_records.clear();
    land.fertility.assign(64, 5);
    land.buildings.clear();
    AnlageInfo seed;
    seed.id = 712;
    seed.kind = "ROHSTWACHS";
    AnlageInfo mature;
    mature.id = 713;
    mature.kind = "ROHSTOFF";
    mature.ware = "WEINTRAUBEN";
    const ObjectLookup plants = [&](std::uint16_t id) -> const AnlageInfo* {
        if (id == seed.id) return &seed;
        if (id == mature.id) return &mature;
        return lookup(id);
    };
    CHECK(crop_field_fertility(world, plants, seed, 0, 3, 3) == 25);
    CHECK(crop_field_fertility(world, plants, mature, 0, 3, 3) == 25);
    land.buildings.push_back({1341, 0, 0, 48, 1, 1});
    CHECK(crop_field_fertility(world, plants, seed, 0, 3, 3) == 35);
    land.crop_records = {"WEINTRAUBEN"};
    CHECK(crop_field_fertility(world, plants, seed, 0, 3, 3) == 70);
    economy.economy_rules = EconomyRules::MountainMines;
    CHECK(crop_field_fertility(world, plants, seed, 0, 3, 3) == 100);
    economy.economy_rules = EconomyRules::ShipCapacity;
    land.crop_records.clear();
    CHECK(crop_field_fertility(world, plants, seed, 0, 3, 3) == 70);
    economy.economy_rules = EconomyRules::CropSuitability;
    for (int climate = 0; climate < 6; ++climate) {
        land.climate = climate;
        for (int soil = 0; soil <= 10; ++soil) {
            land.fertility.assign(64, static_cast<std::uint8_t>(soil));
            CHECK(crop_field_fertility(world, plants, seed, 0, 3, 3) ==
                  effective_crop_fertility(land, mature.ware, 3, 3, 20));
        }
    }
    CHECK(!crop_field_fertility(world, plants, seed, -1, 3, 3));
    CHECK(!crop_field_fertility(world, plants, seed, 0, -1, 3));
    CHECK(!crop_field_fertility(world, plants, seed, 0, 8, 3));
    land.heights[3*8+3] = 0;
    CHECK(!crop_field_fertility(world, plants, seed, 0, 3, 3));
    land.heights[3*8+3] = 48;
    cities[0].player = 1;
    CHECK(!crop_field_fertility(world, plants, seed, 0, 3, 3));
    cities[0].player = 0;
    seed.id = 104;
    CHECK(!crop_field_fertility(world, plants, seed, 0, 3, 3));
    farm.raw = "BAUM";
    CHECK(!survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0));
    farm.raw = "UNUSED";
    CHECK(!survey_crop_site(world, lookup, farm, 0, 3, 3, 0, 0));
}

void test_pastures_and_small_farm() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*>{807, "SCHAFFARM", "WOLLE", "GRAS"},
             {820, "PLANTAGE", "FLEISCH", "GRAS"}, {809, "UNIVERSAL", "ALKOHOL", "KARTOFFEL"},
             {708, "ROHSTWACHS", "", ""}, {709, "ROHSTOFF", "KARTOFFEL", ""},
             {104, "ROHSTWACHS", "", ""}, {105, "ROHSTOFF", "BAUM", ""},
             {1302, "KONTOR", "", ""}, {2520, "STRASSE", "", ""}}) {
        auto& info = objects[id];
        info.id = id;
        info.kind = kind;
        info.ware = ware;
        info.raw = raw;
        info.infra_min = "INFRA_EVER";
        info.production_seconds = 0.01f;
        info.reach = 6;
    }
    objects[104].production_seconds = 3;
    objects[708].production_seconds = 2;
    objects[809].secondary_ware = "NAHRUNG";
    objects[809].secondary_raw = "GRAS";
    objects[809].secondary_production_seconds = 0.01f;
    objects[809].upkeep_idle = 6;
    objects[809].upkeep_working = 12;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"WOLLE", "FLEISCH", "ALKOHOL", "NAHRUNG"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.gfx[2 * 8 + 4] = 11u << 8;  // a meadow initially occupied by a tree
    island.heights.assign(64, 48);
    island.buildings = {{1302, 0, 0, 48, 1, 1}, {809, 0, 0, 48, 3, 1}, {2520, 0, 0, 48, 2, 1},
                        {807, 0, 0, 48, 3, 3}, {820, 0, 0, 48, 5, 3}, {709, 0, 19, 48, 4, 1},
                        {104, 0, 0, 48, 6, 5}};
    island.objects = {{105, 0, 0, 48, 4, 2}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 100;
    const World world{islands, cities, players, wares};
    auto old_islands = islands;
    auto old_cities = cities;
    auto old_players = players;
    const World old_world{old_islands, old_cities, old_players, wares};

    Economy economy;
    economy.economy_rules = EconomyRules::Pastures;
    const auto first = step(economy, world, lookup);
    CHECK(first.produced == 1 && first.working == 1 && first.idle == 2 && near(static_cast<float>(first.upkeep_per_minute), 12));
    CHECK(island.buildings[1].local_stock == 1 && island.buildings[1].secondary_stock == 0);
    CHECK(demolish(world, lookup, {}, 0, 4, 2).ok);
    const auto open = step(economy, world, lookup);
    CHECK(open.produced == 4 && open.working == 3 && near(static_cast<float>(open.upkeep_per_minute), 12));
    CHECK(island.buildings[1].secondary_stock == 1 && island.buildings[3].local_stock == 1 && island.buildings[4].local_stock == 1);
    step(economy, world, lookup);
    CHECK(island.buildings[6].id == 105 && island.buildings[5].id == 708);
    for (int t = 0; t < 11; ++t) step(economy, world, lookup);
    CHECK(cities[0].stock[2] > 0 && cities[0].stock[3] > 0);
    CHECK(build(world, lookup, {}, 2520, 0, 4, 2, 0).ok());
    step(economy, world, lookup);
    CHECK(island.buildings[1].pasture_yield_percent == 0 && island.buildings[3].pasture_yield_percent == 0 &&
          island.buildings[4].pasture_yield_percent == 0);

    Economy old;
    old.economy_rules = EconomyRules::HarvestCycles;
    CHECK(step(old, old_world, lookup).produced == 3 && old_islands[0].buildings[1].secondary_stock == 0);
}

void test_production_controls() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float>{810, "FISCHER", "NAHRUNG", "", 3},
             {1302, "KONTOR", "", "", 0}, {2520, "STRASSE", "", "", 0},
             {809, "UNIVERSAL", "ALKOHOL", "KARTOFFEL", 0.16f}, {709, "ROHSTOFF", "KARTOFFEL", "", 0}}) {
        auto& obj = objects[id];
        obj.id = id;
        obj.kind = kind;
        obj.ware = ware;
        obj.raw = raw;
        obj.production_seconds = seconds;
        obj.reach = 3;
    }
    objects[810].upkeep_working = 20;
    objects[810].upkeep_idle = 5;
    objects[809].secondary_ware = "NAHRUNG";
    objects[809].secondary_raw = "GRAS";
    objects[809].secondary_production_seconds = 0.2f;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto found = objects.find(id);
        return found == objects.end() ? nullptr : &found->second;
    };
    const std::vector<std::string> wares{"NAHRUNG", "ALKOHOL"};
    {
        IslandObject site;
        const auto activity = [&] { return production_activity(objects.at(809), site, wares, EconomyRules::ProductionControls); };
        CHECK(activity() == ProductionActivity::Enabled);
        site.production_state = {ProductionState::Waiting, ProductionState::Working};
        CHECK(activity() == ProductionActivity::Working);
        site.production.secondary = false;
        CHECK(activity() == ProductionActivity::Waiting); // disabled output cannot make a workplace active
        site.production.primary = false;
        CHECK(activity() == ProductionActivity::Disabled);
        site.production.paused = true;
        CHECK(activity() == ProductionActivity::Paused);
        site.production = {};
        site.production_state = {ProductionState::Unknown, ProductionState::Waiting};
        CHECK(activity() == ProductionActivity::Waiting);
        site.production_state = {ProductionState::Working, ProductionState::Waiting};
        CHECK(activity() == ProductionActivity::Working);
        site.production_state = {ProductionState::Unknown, ProductionState::Working};
        CHECK(production_activity(objects.at(810), site, wares, EconomyRules::ProductionControls) == ProductionActivity::Enabled);
    }
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.gfx[6 * 8 + 6] = 11u << 8;
    island.heights.assign(64, 48);
    island.buildings = {{1302, 0, 0, 48, 1, 1}, {2520, 0, 0, 48, 2, 1}, {810, 0, 0, 48, 3, 1, 2},
                        {809, 0, 0, 48, 5, 5}, {709, 0, 19, 48, 5, 6}, {810, 0, 0, 48, 7, 7}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~(1ull << 63)}};
    cities[0].stock = {0, 0};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 100;
    Economy economy;
    economy.economy_rules = EconomyRules::ProductionControls;
    const World world{islands, cities, players, wares, nullptr, nullptr, nullptr, nullptr, &economy};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};
    auto reference_islands = islands;
    auto reference_cities = cities;
    auto reference_players = players;
    const World reference{reference_islands, reference_cities, reference_players, wares};

    CHECK(!set_production(world, lookup, 0, 7, 7, 810, {true, true, true}));
    CHECK(!production_site(world, lookup, 0, 2, 1, 2520));
    step(economy, world, lookup);
    CHECK(island.buildings[2].production_progress[0] == 1);
    const ProductionPolicy paused{true, true, true};
    const ProductionPolicy alcohol_only{false, true, false};
    CHECK(set_production(world, lookup, 0, 3, 1, 810, paused));
    CHECK(set_production(world, lookup, 0, 5, 5, 809, alcohol_only));
    CHECK(near(static_cast<float>(step(economy, world, lookup).upkeep_per_minute), 5));
    step(economy, world, lookup);
    CHECK(island.buildings[3].local_stock == 1 && island.buildings[3].secondary_stock == 0);
    Economy prior;
    prior.economy_rules = EconomyRules::Pastures;
    for (int t = 0; t < 3; ++t) step(prior, reference, lookup);
    CHECK(reference_islands[0].buildings[3].local_stock == 0);
    step(economy, world, lookup);
    step(economy, world, lookup);
    CHECK(island.buildings[2].production_progress[0] == 1 && island.buildings[2].local_stock == 0 && cities[0].stock[0] == 2);
    CHECK(set_production(world, lookup, 0, 3, 1, 810, {}));
    step(economy, world, lookup);
    CHECK(island.buildings[2].local_stock == 0);
    step(economy, world, lookup);
    CHECK(island.buildings[2].local_stock == 1);

    const auto wait = [](int duration) {
        Action action{Action::Kind::Wait};
        action.seconds = duration;
        return action;
    };
    const auto change = [](std::uint16_t id, int x, int y, ProductionPolicy policy) {
        Action action{Action::Kind::SetProduction, id, 0, x, y};
        action.production = policy;
        return action;
    };
    const std::vector<Action> history{wait(1), change(810, 3, 1, paused), change(809, 5, 5, alcohol_only),
        wait(4), change(810, 3, 1, {}), wait(2)};
    Economy loaded;
    std::string scenario;
    const auto save = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(save, scenario, &loaded.economy_rules);
    CHECK(save.starts_with("a1503-save 11\n") && actions == history &&
          loaded.economy_rules == EconomyRules::ProductionControls);
    CHECK(replay(restored, lookup, {}, actions, &loaded) == actions.size());
    CHECK(saved_islands[0].buildings[2].local_stock == 1 && saved_islands[0].buildings[3].production == alcohol_only &&
          saved_cities[0].stock == cities[0].stock && saved_players[0].money == players[0].money);
    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
        CHECK(saved_islands[0].buildings[i].production_issue == island.buildings[i].production_issue);
        CHECK(saved_islands[0].buildings[i].collection_state == island.buildings[i].collection_state);
    }
}

void test_production_diagnostics() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds, reach] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float, int>{1302,"KONTOR","","",0,8},
             {815,"FARM","WOLLE","",1,0}, {1001,"HANDWERK","STOFFE","WOLLE",2,2},
             {2520,"STRASSE","","",0,0}, {809,"UNIVERSAL","ALKOHOL","KARTOFFEL",1,3}}) {
        auto& object = objects[id];
        object.id=id; object.kind=kind; object.ware=ware; object.raw=raw;
        object.production_seconds=seconds; object.reach=reach; object.infra_min="INFRA_EVER";
    }
    objects[809].secondary_ware="NAHRUNG";
    objects[809].secondary_raw="GRAS";
    objects[809].secondary_production_seconds=1;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto found=objects.find(id);return found==objects.end()?nullptr:&found->second;
    };
    const std::vector<std::string> wares{"WOLLE","STOFFE","ALKOHOL","NAHRUNG"};
    std::vector<Island> islands(1);
    auto& land=islands[0];land.width=land.height=8;
    land.gfx.assign(64,0);land.heights.assign(64,48);
    std::vector<City> cities(1);cities[0].island=0;cities[0].territory={{0,0,~0ull}};cities[0].stock={0,0,0,0};
    std::vector<Player> players(1);players[0].kind=8;
    Economy economy;economy.economy_rules=EconomyRules::ProductionControls;
    const World world{islands,cities,players,wares,nullptr,nullptr,nullptr,nullptr,&economy};
    land.buildings={{1001,0,0,48,3,1}};
    step(economy,world,lookup);
    CHECK(land.buildings[0].production_issue[0]==ProductionIssue::MissingInput);
    CHECK(production_has_problem(objects[1001],land.buildings[0],wares,economy.economy_rules));
    CHECK(production_description(objects[1001],land.buildings[0],wares,economy.economy_rules)=="Missing input");
    cities[0].stock[0]=3;step(economy,world,lookup);
    CHECK(land.buildings[0].production_issue[0]==ProductionIssue::StockOutOfReach);
    land.buildings.push_back({1302,0,0,48,2,1});step(economy,world,lookup);
    CHECK(land.buildings[0].production_issue[0]==ProductionIssue::None);
    CHECK(land.buildings[0].production_state[0]==ProductionState::Working);
    CHECK(production_description(objects[1001],land.buildings[0],wares,economy.economy_rules)=="Producing");
    CHECK(land.buildings[0].collection_state[0]==CollectionState::NoRoad);
    CHECK(production_has_problem(objects[1001],land.buildings[0],wares,economy.economy_rules));
    cities[0].stock[0]=0;land.buildings.resize(1);
    land.buildings.push_back({815,0,0,48,3,2,3});step(economy,world,lookup);
    CHECK(land.buildings[0].production_issue[0]==ProductionIssue::None); // nearby producer bypasses city stock
    land.buildings={{815,0,0,48,3,1}};step(economy,world,lookup);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::NoMarket);
    CHECK(land.buildings[0].production_state[0]==ProductionState::Working); // collection is not production
    CHECK(production_has_problem(objects[815],land.buildings[0],wares,economy.economy_rules));
    land.buildings.push_back({1302,0,0,48,1,1});step(economy,world,lookup);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::NoRoad);
    land.buildings.push_back({2520,0,0,48,2,1});step(economy,world,lookup);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::CartEnRoute);
    CHECK(!production_has_problem(objects[815],land.buildings[0],wares,economy.economy_rules));
    CHECK(set_production(world,lookup,0,3,1,815,{true,true,true}));
    CHECK(land.buildings[0].collection_state[0]==CollectionState::CartEnRoute);
    step(economy,world,lookup);
    CHECK(land.buildings[0].production_issue[0]==ProductionIssue::None);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::CartEnRoute); // paused stock still collected
    CHECK(demolish(world,lookup,{},0,2,1).ok);step(economy,world,lookup);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::NoRoad);
    CHECK(production_has_problem(objects[815],land.buildings[0],wares,economy.economy_rules));
    land.buildings={{815,0,0,48,3,1},{1302,0,0,48,1,1},{2520,0,0,48,2,1}};
    economy.collection_carts.clear();step(economy,world,lookup);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::AwaitingCollection);
    land.buildings[0].local_stock=0;land.buildings[0].production.paused=true;step(economy,world,lookup);
    CHECK(land.buildings[0].collection_state[0]==CollectionState::NoStock);
    land.buildings={{809,0,0,48,3,3}};
    // Grass removed, so neither the potato nor pasture line can work.
    std::fill(land.heights.begin(),land.heights.end(),0);
    step(economy,world,lookup);
    CHECK(land.buildings[0].production_issue[0]==ProductionIssue::NoResources);
    CHECK(land.buildings[0].production_issue[1]==ProductionIssue::NoPasture);
    CHECK(production_has_problem(objects[809],land.buildings[0],wares,economy.economy_rules));
    CHECK(set_production(world,lookup,0,3,3,809,{false,false,false}));step(economy,world,lookup);
    CHECK(!production_has_problem(objects[809],land.buildings[0],wares,economy.economy_rules));
    CHECK((land.buildings[0].production_issue==std::array<ProductionIssue,2>{}));
    IslandObject mixed; mixed.production_state={ProductionState::Working,ProductionState::Waiting};
    mixed.production_issue[1]=ProductionIssue::NoPasture;
    CHECK(production_description(objects[809],mixed,wares,economy.economy_rules)=="Partial: No usable pasture");
    CHECK(production_has_problem(objects[809],mixed,wares,economy.economy_rules));
    mixed.production.secondary=false;
    CHECK(!production_has_problem(objects[809],mixed,wares,economy.economy_rules));
    CHECK(production_description(objects[809],mixed,wares,economy.economy_rules)=="Producing");
    mixed.production.paused=true;
    CHECK(production_description(objects[809],mixed,wares,economy.economy_rules)=="Production paused");
    CHECK(production_activity(objects[809],mixed,wares,EconomyRules::Pastures)==ProductionActivity::Working);
    mixed.production = {};
    mixed.production_state = {ProductionState::Waiting, ProductionState::Waiting};
    mixed.production_issue = {ProductionIssue::ResourcesGrowing, ProductionIssue::NoPasture};
    CHECK(production_issue_line(objects[809],mixed,wares,economy.economy_rules)==1);
    CHECK(production_description(objects[809],mixed,wares,economy.economy_rules)=="No usable pasture");
    mixed.production.secondary=false;
    CHECK(production_issue_line(objects[809],mixed,wares,economy.economy_rules)==0);
    CHECK(production_description(objects[809],mixed,wares,economy.economy_rules)=="Waiting for growth");
    CHECK(!production_has_problem(objects[809],mixed,wares,economy.economy_rules));
    mixed.production.paused=true;
    CHECK(production_issue_line(objects[809],mixed,wares,economy.economy_rules)==-1);
    mixed.id=809;mixed.x=4;mixed.y=5;mixed.production_progress={0.4,0.6};
    CHECK((production_cycle_percent(economy,0,objects[809],mixed,wares)==std::array<int,2>{40,60}));
    mixed.production_progress={-2,2};
    CHECK((production_cycle_percent(economy,0,objects[809],mixed,wares)==std::array<int,2>{0,100}));
    economy.economy_rules=EconomyRules::Pastures;
    economy.progress[{0,4,5,809}]={0.2,0.7};
    CHECK((production_cycle_percent(economy,0,objects[809],mixed,wares)==std::array<int,2>{20,70}));
    CHECK((production_cycle_percent(economy,1,objects[809],mixed,wares)==std::array<int,2>{0,0}));
    CHECK((production_cycle_percent(economy,0,objects[2520],mixed,wares)==std::array<int,2>{0,0}));
}

void test_road_collection() {
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, ware, raw, seconds, reach] : {
             std::tuple<std::uint16_t, const char*, const char*, const char*, float, int>{1302, "KONTOR", "", "", 0, 8},
             {815, "FARM", "WOLLE", "", 1, 0}, {1001, "HANDWERK", "STOFFE", "WOLLE", 2, 2},
             {2520, "STRASSE", "", "", 0, 0}, {2500, "STRASSE", "", "", 0, 0}, {2536, "BRUECKE", "", "", 0, 0}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.infra_min = "INFRA_EVER";
        object.ware = ware;
        object.raw = raw;
        object.production_seconds = seconds;
        object.reach = reach;
    }
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"WOLLE", "STOFFE"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.heights.assign(64, 48);
    island.buildings = {{1302, 0, 0, 48, 1, 1}, {815, 0, 0, 48, 7, 1}, {1001, 0, 0, 48, 7, 2},
                        {2520, 0, 0, 48, 2, 1}, {2536, 2, 0, 48, 4, 1}, {2536, 0, 0, 48, 5, 1},
                        {2500, 0, 0, 48, 6, 1}, {2520, 0, 0, 48, 3, 2}, {815, 0, 0, 48, 5, 0}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {0, 0};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};

    Economy economy;
    economy.economy_rules = EconomyRules::RoadCollection;
    CHECK(step(economy, world, lookup).produced == 2);
    CHECK(step(economy, world, lookup).produced == 3);
    CHECK(cities[0].stock == (std::vector<int>{0, 0}) && island.buildings[2].local_stock == 1);
    CHECK(build(world, lookup, {}, 2520, 0, 3, 1, 0).ok());
    step(economy, world, lookup);
    CHECK(cities[0].stock == (std::vector<int>{1, 0}) && island.buildings[8].local_stock == 3);
    CHECK(demolish(world, lookup, {}, 0, 3, 1).ok);
    step(economy, world, lookup);
    step(economy, world, lookup);
    CHECK(cities[0].stock == (std::vector<int>{1, 0}) && island.buildings[2].local_stock == 2);

    Action wait{Action::Kind::Wait};
    wait.seconds = 2;
    Action one_second = wait;
    one_second.seconds = 1;
    const std::vector<Action> history{wait, {Action::Kind::Build, 2520, 0, 3, 1}, one_second,
        {Action::Kind::Demolish, 0, 0, 3, 1}, wait};
    Economy loaded;
    std::string scenario;
    const auto saved = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(saved, scenario, &loaded.economy_rules);
    CHECK(saved.starts_with("a1503-save 5\n") && actions == history && loaded.economy_rules == EconomyRules::RoadCollection);
    CHECK(replay(restored, lookup, {}, actions, &loaded) == actions.size());
    CHECK(saved_cities[0].stock == cities[0].stock && saved_islands[0].buildings[2].local_stock == 2);

    Economy old;
    const auto previous = parse_savegame("a1503-save 4\nscenario test.sze\nwait 1\n", scenario, &old.economy_rules);
    CHECK(old.economy_rules == EconomyRules::NaturalResources && replay(restored, lookup, {}, previous, &old) == 1);
    CHECK(saved_cities[0].stock[0] > cities[0].stock[0] && saved_cities[0].stock[1] == 2);
}

void test_collection_carts() {
    std::map<std::uint16_t, AnlageInfo> objects;
    auto& warehouse = objects[1302];
    warehouse.id = 1302;
    warehouse.kind = "KONTOR";
    warehouse.reach = 8;
    auto& producer = objects[815];
    producer.id = 815;
    producer.kind = "FARM";
    producer.ware = "WOLLE";
    producer.production_seconds = 1;
    auto& road = objects[2520];
    road.id = 2520;
    road.kind = "STRASSE";
    road.infra_min = "INFRA_EVER";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"WOLLE"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.heights.assign(64, 48);
    island.buildings = {{1302, 0, 0, 48, 1, 1}, {815, 0, 0, 48, 2, 2}, {815, 0, 0, 48, 5, 1},
                        {2520, 0, 0, 48, 2, 1}, {2520, 0, 0, 48, 3, 1}, {2520, 0, 0, 48, 4, 1}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {0};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares};

    Economy economy;
    economy.economy_rules = EconomyRules::TimedCollection;
    const auto advance = [&](int seconds) {
        for (int s = 0; s < seconds; ++s) step(economy, world, lookup);
    };
    const auto cart = [&]() -> const CollectionCart& {
        return economy.collection_carts.at({0, 1, 1});
    };
    advance(5);
    CHECK(cities[0].stock[0] == 0 && cart().delivery_second == 6);
    CHECK((cart().departure_second == 2 &&
           cart().route == std::vector<CartStop>{{1, 1, 48}, {2, 1, 48}, {2, 2, 48}}));
    advance(1);
    CHECK(cities[0].stock[0] == 4 && island.buildings[1].local_stock == 2 && cart().delivery_second == 14);
    auto detour_islands = islands;
    auto detour_cities = cities;
    auto detour_players = players;
    auto detour_economy = economy;
    const World detour_world{detour_islands, detour_cities, detour_players, wares};
    CHECK(demolish(detour_world, lookup, {}, 0, 3, 1).ok);
    for (int x = 2; x <= 4; ++x) CHECK(build(detour_world, lookup, {}, 2520, 0, x, 0, 0).ok());
    step(detour_economy, detour_world, lookup);
    const auto& detour = detour_economy.collection_carts.at({0, 1, 1});
    CHECK((detour.delivery_second == 14 && detour.route.size() == 7 && detour.route[3] == CartStop{3, 0, 48}));
    CHECK(demolish(world, lookup, {}, 0, 3, 1).ok);
    advance(1);
    CHECK(cities[0].stock[0] == 4 && island.buildings[2].local_stock == 7 && cart().delivery_second == 11);
    CHECK(build(world, lookup, {}, 2520, 0, 3, 1, 0).ok());
    advance(11);
    CHECK(cities[0].stock[0] == 8 && cart().delivery_second == 19);
    advance(1);
    CHECK(cities[0].stock[0] == 12 && island.buildings[2].local_stock == 15);

    const auto wait = [](int seconds) {
        Action action{Action::Kind::Wait};
        action.seconds = seconds;
        return action;
    };
    const std::vector<Action> history{wait(6), {Action::Kind::Demolish, 0, 0, 3, 1}, wait(1),
        {Action::Kind::Build, 2520, 0, 3, 1}, wait(12)};
    Economy loaded;
    std::string scenario;
    const auto save = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(save, scenario, &loaded.economy_rules);
    CHECK(save.starts_with("a1503-save 6\n") && actions == history && loaded.economy_rules == EconomyRules::TimedCollection);
    CHECK(replay(restored, lookup, {}, actions, &loaded) == actions.size());
    const auto& restored_cart = loaded.collection_carts.at({0, 1, 1});
    CHECK(saved_cities[0].stock == cities[0].stock && saved_islands[0].buildings[2].local_stock == 15 &&
          restored_cart.delivery_second == cart().delivery_second && restored_cart.route == cart().route);
}

void test_building_entrance_routing() {
    std::map<std::uint16_t, AnlageInfo> objects;
    objects[1302].kind = "KONTOR";
    objects[1302].reach = 12;
    objects[815].kind = "FARM";
    objects[815].ware = "WOLLE";
    objects[815].production_seconds = 1;
    objects[815].exits = {{0, 0, 0, -1}};
    objects[2520].kind = "STRASSE";
    objects[2536].kind = "BRUECKE";
    objects[1335].kind = "WIRT";
    objects[1335].reach = 12;
    objects[1335].exits = {{0, 0, 0, -1}};
    objects[1014].kind = "HANDWERK";
    objects[1014].ware = "ALKOHOL";
    objects[1014].production_seconds = 500;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    AnlageInfo rectangular;
    rectangular.size_x = 3;
    rectangular.size_y = 2;
    const BuildingExit original{2, 1, 1, 0};
    CHECK((turn_exit(rectangular, original, 1) == BuildingExit{1, 0, 0, -1}));
    CHECK((turn_exit(rectangular, original, 2) == BuildingExit{0, 0, -1, 0}));
    CHECK((turn_exit(rectangular, original, 3) == BuildingExit{0, 2, 0, 1}));
    const auto point = turn_entrance(rectangular, {2.5f, 1.5f}, 1);
    CHECK(point.x == 1.5f && point.y == 0.5f);

    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.heights.assign(64, 0);
    std::fill_n(island.heights.begin() + 8, 8, 48);
    island.buildings = {{1302, 0, 0, 48, 1, 1}, {815, 0, 0, 48, 5, 1},
                        {2520, 0, 0, 48, 2, 1}, {2520, 0, 0, 48, 3, 1}, {2520, 0, 0, 48, 4, 1}};
    const auto original_buildings = island.buildings;
    std::vector<City> cities(1);
    cities.front().island = 0;
    cities.front().territory = {{0, 0, ~0ull}};
    cities.front().stock = {0, 0};
    std::vector<Player> players(1);
    players.front().kind = 8;
    const std::vector<std::string> wares{"WOLLE", "ALKOHOL"};
    const World world{islands, cities, players, wares};
    Economy economy;
    economy.economy_rules = EconomyRules::CityFires;
    step(economy, world, lookup);
    step(economy, world, lookup);
    CHECK(economy.collection_carts.at({0, 1, 1}).delivery_second > 0);

    economy = {};
    economy.economy_rules = EconomyRules::BuildingEntrances;
    island.buildings = original_buildings;
    step(economy, world, lookup);
    step(economy, world, lookup);
    CHECK(economy.collection_carts.at({0, 1, 1}).delivery_second == 0);
    const auto west = turn_exit(objects.at(815), objects.at(815).exits.front(), 1);
    CHECK(entrance_has_road(island, lookup, 5, 1, west));
    island.buildings.back().id = 2536;
    island.buildings.back().rotation = 1;
    CHECK(!entrance_has_road(island, lookup, 5, 1, west));
    island.buildings.back().rotation = 0;
    CHECK(entrance_has_road(island, lookup, 5, 1, west));
    island.buildings[1].rotation = 1;
    step(economy, world, lookup);
    const auto& cart = economy.collection_carts.at({0, 1, 1});
    CHECK(cart.route.size() == 5 && cart.delivery_second > 0);

    island.buildings = {{1335, 0, 0, 48, 1, 1}, {1014, 0, 0, 48, 5, 1, 2}};
    step(economy, world, lookup);
    CHECK(economy.tavern_deliveries.empty());
    island.buildings.front().rotation = 3;
    step(economy, world, lookup);
    const auto porter = economy.tavern_deliveries.find({0, 1, 1, 1335});
    CHECK((porter != economy.tavern_deliveries.end() && porter->second.route ==
           std::vector<std::pair<int, int>>{{2, 1}, {3, 1}, {4, 1}}));

    Action wait{Action::Kind::Wait};
    wait.seconds = 2;
    const auto file = format_savegame("entrances.sze", {wait}, economy.economy_rules);
    std::string scenario;
    EconomyRules rules;
    CHECK(file.starts_with("a1503-save 17\n") &&
          parse_savegame(file, scenario, &rules) == std::vector<Action>{wait} &&
          rules == EconomyRules::BuildingEntrances);
}

void test_tavern_supply() {
    const auto classes = parse_bgruppen(
        "[WAREN]\nId: ALKOHOL\nPreis: 50\n"
        "[BGRUPPE]\nBGruppeNr: PIONIER\nWohnmax: 100\nWare: WIRTSHAUS\nMenge: 60\nForce: TRUE\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    objects[501].kind = "PIONIER";
    objects[501].reach = 3;
    objects[1335].kind = "WIRT";
    objects[1335].reach = 3;
    objects[1301].kind = "MARKT";
    objects[1014].kind = "HANDWERK";
    objects[1014].ware = "ALKOHOL";
    objects[1014].production_seconds = 500;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"ALKOHOL"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = 16;
    island.height = 8;
    island.gfx.assign(128, 0);
    island.heights.assign(128, 48);
    island.buildings = {{501, 0, 0, 48, 0, 0}, {1335, 0, 0, 48, 1, 0}, {1014, 0, 0, 48, 3, 0, 2},
                        {501, 0, 0, 48, 12, 0}, {1335, 0, 0, 48, 13, 0}, {1301, 0, 0, 48, 15, 0}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}, {8, 0, ~0ull}};
    cities[0].stock = {3};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes};
    auto old_islands = islands;
    auto old_cities = cities;
    auto old_players = players;
    const World previous{old_islands, old_cities, old_players, wares, nullptr, nullptr, &classes};

    Economy economy;
    economy.economy_rules = EconomyRules::CropGrowthAndTaverns;
    settle(economy, world, lookup);
    CHECK(step(economy, world, lookup).resident_gold == 100);
    CHECK(cities[0].stock[0] == 2 && island.buildings[2].local_stock == 1);
    CHECK(step(economy, world, lookup).resident_gold == 100);
    CHECK(cities[0].stock[0] == 1 && island.buildings[2].local_stock == 0);
    CHECK(step(economy, world, lookup).resident_gold == 50);
    CHECK(cities[0].stock[0] == 0 && players[0].money == 250);

    Economy old;
    old.economy_rules = EconomyRules::TimedCollection;
    settle(old, previous, lookup);
    CHECK(step(old, previous, lookup).resident_gold == 50);
    CHECK(old_cities[0].stock[0] == 2 && old_islands[0].buildings[2].local_stock == 2);
}

void test_tavern_deliveries() {
    const auto classes = parse_bgruppen(
        "[WAREN]\nId: ALKOHOL\nPreis: 50\n"
        "[BGRUPPE]\nBGruppeNr: PIONIER\nWohnmax: 100\nWare: WIRTSHAUS\nMenge: 60\nForce: TRUE\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, reach] : {
             std::tuple<std::uint16_t, const char*, int>{501, "PIONIER", 3}, {1335, "WIRT", 6},
             {1014, "HANDWERK", 0}, {1301, "MARKT", 4}, {2240, "MAUER", 0}}) {
        auto& info = objects[id];
        info.id = id;
        info.kind = kind;
        info.infra_min = "INFRA_EVER";
        info.reach = reach;
    }
    objects[1014].ware = "ALKOHOL";
    objects[1014].production_seconds = 500;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"ALKOHOL"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = 16;
    island.height = 8;
    island.gfx.assign(128, 0);
    island.heights.assign(128, 0);
    // Only one row of land: the porter cannot bypass the wall or take a shortcut across water.
    std::fill_n(island.heights.begin() + island.width, island.width, 48);
    island.buildings = {{501, 0, 0, 48, 0, 1}, {1335, 0, 0, 48, 1, 1}, {1014, 0, 0, 48, 6, 1, 2},
                        {501, 0, 0, 48, 9, 1}, {1335, 0, 0, 48, 10, 1}, {1301, 0, 0, 48, 12, 1}};
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}, {8, 0, ~0ull}};
    cities[0].stock = {3};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes};
    auto initial_islands = islands;
    auto initial_cities = cities;
    auto initial_players = players;
    const World restored{initial_islands, initial_cities, initial_players, wares, nullptr, nullptr, &classes};
    Economy economy;
    economy.economy_rules = EconomyRules::TavernDeliveries;
    settle(economy, world, lookup);
    const auto porter = [&]() -> const TavernDelivery& { return economy.tavern_deliveries.at({0, 1, 1, 1335}); };
    CHECK(step(economy, world, lookup).resident_gold == 0 && island.buildings[2].local_stock == 2);
    CHECK((porter().route == std::vector<std::pair<int, int>>{{2, 1}, {3, 1}, {4, 1}, {5, 1}}));
    CHECK(step(economy, world, lookup).resident_gold == 0 && cities[0].stock[0] == 1);
    CHECK(step(economy, world, lookup).resident_gold == 50 && island.buildings[4].local_stock == 1);
    CHECK(step(economy, world, lookup).resident_gold == 50 && porter().returning && porter().cargo == 2);
    CHECK(island.buildings[2].local_stock == 0 && island.buildings[1].local_stock == 0);
    CHECK(build(world, lookup, {}, 2240, 0, 4, 1, 0).ok());
    CHECK(step(economy, world, lookup).resident_gold == 0 && porter().waiting && porter().cargo == 2);

    Action wait{Action::Kind::Wait};
    wait.seconds = 4;
    Action one_second{Action::Kind::Wait};
    one_second.seconds = 1;
    const std::vector<Action> history{wait, {Action::Kind::Build, 2240, 0, 4, 1}, one_second};
    Economy loaded;
    std::string scenario_name;
    const auto save = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(save, scenario_name, &loaded.economy_rules);
    CHECK(save.starts_with("a1503-save 8\n") && loaded.economy_rules == EconomyRules::TavernDeliveries);
    CHECK(replay(restored, lookup, {}, actions, &loaded) == history.size());
    const auto& restored_porter = loaded.tavern_deliveries.at({0, 1, 1, 1335});
    CHECK(restored_porter.waiting && restored_porter.route == porter().route && restored_porter.cargo == 2);

    CHECK(demolish(world, lookup, {}, 0, 4, 1).ok);
    CHECK(demolish(restored, lookup, {}, 0, 4, 1).ok);
    for (int i = 0; i < 4; ++i) {
        CHECK(step(economy, world, lookup).resident_gold == step(loaded, restored, lookup).resident_gold);
    }
    CHECK(island.buildings[1].local_stock == 0 && cities[0].stock[0] == 0 && players[0].money == 250);
    CHECK(players[0].money == initial_players[0].money && economy.tavern_deliveries.empty());
}

void test_city_health() {
    const auto classes = parse_bgruppen("[BGRUPPE]\nBGruppeNr: BUERGER\nWohnmax: 50\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind] : {
             std::pair<std::uint16_t, const char*>{540, "BUERGER"}, {1337, "ARZT"}, {823, "PLANTAGE"},
             {1301, "MARKT"}, {1318, "SCHULE"}, {1379, "HOCHSCHULE"}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.infra_min = "INFRA_EVER";
        object.reach = 8;
    }
    objects[823].ware = "HEILKRAEUTER";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"HEILKRAEUTER"};
    std::vector<Island> islands(1);
    auto& land = islands[0];
    land.width = land.height = 8;
    land.heights.assign(64, 48);
    land.gfx.assign(64, 0);
    for (std::size_t y = 0; y < 8; ++y) land.heights[y * 8 + 3] = 0;
    land.buildings = {{540, 0, 0, 48, 1, 1}, {540, 0, 0, 48, 1, 2}, {1337, 0, 0, 48, 4, 2},
                      {823, 0, 0, 48, 6, 2}, {1301, 0, 0, 48, 6, 5}, {1318, 0, 0, 48, 1, 5}};
    land.buildings[3].local_stock = 1;
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {2};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 10000;
    Economy economy;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes, nullptr, &economy};
    economy.economy_rules = EconomyRules::ResidentServices;
    CHECK(!missing_research(world, 1337));
    settle(economy, world, lookup);
    economy.seconds = 899;
    CHECK(step(economy, world, lookup).sick_houses == 0);

    economy.economy_rules = EconomyRules::CityHealth;
    CHECK(missing_research(world, 1337) == ResearchTopic::Doctor);
    CHECK(missing_research(world, 744) == ResearchTopic::Doctor);
    CHECK(research_status(economy, world, lookup, 0, ResearchTopic::FasterHealing).missing_prerequisite == ResearchTopic::Doctor);
    economy.seconds = 899;
    CHECK(step(economy, world, lookup).sick_houses == 2);
    CHECK(land.buildings[0].illness_seconds == 119 && land.buildings[3].local_stock == 1 && cities[0].stock[0] == 2);
    CHECK(economy.inhabitants.at({0, 1, 1, 540}) < 50);
    const auto status = household_status(economy, world, lookup, 0, 1, 1, 540);
    CHECK(status && status->illness_seconds == 119);
    land.heights[3 * 8 + 3] = 48;
    economy.seconds = 909;
    CHECK(step(economy, world, lookup).sick_houses == 1);
    CHECK(land.buildings[3].local_stock == 0 && cities[0].stock[0] == 2);

    economy.research(ResearchTopic::Doctor).complete = true;
    economy.research(ResearchTopic::FasterHealing).complete = true;
    CHECK(!missing_research(world, 823));
    land.buildings[0].illness_seconds = land.buildings[1].illness_seconds = 100;
    economy.seconds = 919;
    CHECK(step(economy, world, lookup).sick_houses == 0);
    CHECK(cities[0].stock[0] == 1);
    land.buildings[0].illness_seconds = 1;
    CHECK(step(economy, world, lookup).sick_houses == 0);
    CHECK(land.buildings[0].illness_seconds == 0 && cities[0].stock[0] == 1);

    const std::vector<Action> actions{{Action::Kind::ResearchDoctor}, {Action::Kind::ResearchFasterHealing}};
    std::string scenario;
    EconomyRules rules{};
    CHECK(parse_savegame(format_savegame("health.sze", actions, EconomyRules::CityHealth), scenario, &rules) == actions);
    CHECK(scenario == "health.sze" && rules == EconomyRules::CityHealth);
}

void test_resident_services() {
    const auto classes = parse_bgruppen(
        "[WAREN]\nId: NAHRUNG\nPreis: 45\nId: ALKOHOL\nPreis: 50\n"
        "[BGRUPPE]\nBGruppeNr: PIONIER\nWohnmax: 1\n"
        "Ware: NAHRUNG\nMenge: 6000\nForce: TRUE\n"
        "Ware: WIRTSHAUS\nMenge: 6000\nForce: TRUE\n"
        "Ware: KAPELLE\nForce: TRUE\nWare: SCHULE\nForce: TRUE\nWare: PARK\nForce: TRUE\n");

    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind] : {
             std::pair<std::uint16_t, const char*>{501, "PIONIER"}, {1310, "MARKTSTAND"},
             {1335, "WIRT"}, {1340, "KAPELLE"}, {1341, "SCHULE"}, {1700, "MAUER"}, {2500, "BRUECKE"}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.size_x = object.size_y = 1;
    }
    objects[501].reach = 5;
    objects[501].exits = {{0, 0, 1, 0}};
    objects[1310].secondary_ware = "NAHRUNG";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };

    const std::vector<std::string> wares{"NAHRUNG", "ALKOHOL"};
    std::vector<Island> islands(1);
    auto& island = islands.front();
    island.width = island.height = 8;
    island.gfx.assign(64, 0);
    island.heights.assign(64, 48);
    for (std::size_t y = 0; y < 8; ++y) island.heights[y * 8 + 3] = 0;
    island.heights[3 * 8 + 3] = 48;
    island.buildings = {{501, 0, 0, 48, 1, 3}, {1310, 0, 0, 48, 4, 2}, {1335, 0, 0, 48, 5, 3},
                        {1340, 0, 0, 48, 4, 4}, {1341, 0, 0, 48, 7, 7}, {1700, 0, 0, 48, 3, 3}};
    island.buildings[2].local_stock = 4;
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {{0, 0, ~0ull}};
    cities[0].stock = {4, 0};
    std::vector<Player> players(1);
    players[0].kind = 8;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes};
    Economy economy;
    economy.economy_rules = EconomyRules::ResidentServices;
    settle(economy, world, lookup);
    const auto read_access = [&] {
        const auto status = household_status(economy, world, lookup, 0, 1, 3, 501);
        CHECK(status && status->needs.size() == 5);
        return status->needs;
    };
    auto needs = read_access();
    CHECK(needs[0].walking_access == ServiceAccess::Blocked && needs[1].walking_access == ServiceAccess::Blocked &&
          needs[2].walking_access == ServiceAccess::Blocked);
    CHECK(needs[3].walking_access == ServiceAccess::OutOfRange && needs[4].walking_access == ServiceAccess::Missing);
    CHECK(step(economy, world, lookup).resident_gold == 0);
    CHECK(cities[0].stock[0] == 4 && island.buildings[2].local_stock == 4);
    const auto blocked_coverage = economy.supply.at({0, "KAPELLE"});
    CHECK(blocked_coverage < 1);

    Economy older;
    older.economy_rules = EconomyRules::BuildingEntrances;
    settle(older, world, lookup);
    CHECK(step(older, world, lookup).resident_gold == 95);
    CHECK(older.supply.at({0, "KAPELLE"}) == 1);

    island.buildings.pop_back();
    needs = read_access();  // Building changes are visible even before the next step.
    CHECK(needs[0].walking_access == ServiceAccess::Reachable && needs[1].walking_access == ServiceAccess::Reachable &&
          needs[2].walking_access == ServiceAccess::Reachable);
    CHECK(step(economy, world, lookup).resident_gold == 95);
    CHECK(cities[0].stock[0] == 2 && island.buildings[2].local_stock == 2);
    CHECK(economy.supply.at({0, "KAPELLE"}) > blocked_coverage);

    island.heights[3 * 8 + 3] = 0;
    island.buildings.push_back({2500, 1, 0, 48, 3, 3});
    CHECK(read_access()[2].walking_access == ServiceAccess::Blocked);
    island.buildings.back().rotation = 0;
    CHECK(read_access()[2].walking_access == ServiceAccess::Reachable);
    island.buildings.front().rotation = 2;
    island.heights[3 * 8] = 0;
    CHECK(read_access()[2].walking_access == ServiceAccess::Blocked);

    std::string scenario;
    EconomyRules rules{};
    const auto actions = parse_savegame(format_savegame("scenario.sze", {}, economy.economy_rules), scenario, &rules);
    CHECK(actions.empty() && scenario == "scenario.sze" && rules == EconomyRules::ResidentServices);
}

void test_resident_sales() {
    const auto classes = parse_bgruppen(
        "[WAREN]\nId: NAHRUNG\nPreis: 45\nBonus: 5, STEPPE|PRAERIE\n"
        "Id: SALZ\nPreis: 30\nBonus: 5, STEPPE|NORD\nBonus: 2, STEPPE\nId: ALKOHOL\nPreis: 50\n"
        "[BGRUPPE]\nBGruppeNr: PIONIER\nWohnmax: 100\nWare: NAHRUNG\nMenge: 1\nForce: TRUE\n"
        "Ware: SALZ\nMenge: 1\nForce: TRUE\nWare: WIRTSHAUS\nMenge: 1\nForce: TRUE\n");
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind, reach] : {
             std::tuple<std::uint16_t, const char*, int>{501, "PIONIER", 3},
             {1310, "MARKTSTAND", 20}, {1335, "WIRT", 2}, {1301, "MARKT", 3}}) {
        auto& object = objects[id];
        object.id = id;
        object.kind = kind;
        object.reach = reach;
        object.infra_min = "INFRA_EVER";
    }
    objects[1310].ware = "NAHRUNG";
    objects[1310].secondary_ware = "SALZ";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares{"UNUSED", "NAHRUNG", "SALZ", "ALKOHOL"};
    std::vector<Island> islands(1);
    islands[0].width = 16;
    islands[0].height = 8;
    islands[0].climate = 5;  // Steppe
    islands[0].heights.assign(128, 48);
    islands[0].buildings = {{501, 0, 0, 48, 1, 1}, {501, 0, 0, 48, 11, 1}, {1310, 0, 0, 48, 2, 1},
                           {1335, 0, 0, 48, 2, 2}, {1310, 0, 0, 48, 12, 1}, {1301, 0, 0, 48, 15, 7}};
    std::vector<City> cities(2);
    const auto foreign = 1ull << 12;  // (12, 1) in the second block
    cities[0].island = cities[1].island = 0;
    cities[0].territory = {{0, 0, ~0ull}, {8, 0, ~foreign}};
    cities[0].stock = {0, 2, 1, 2};
    cities[1].player = 1;
    cities[1].territory = {{8, 0, foreign}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 300;
    const World world{islands, cities, players, wares, nullptr, nullptr, &classes};
    auto saved_islands = islands;
    auto saved_cities = cities;
    auto saved_players = players;
    const World restored{saved_islands, saved_cities, saved_players, wares, nullptr, nullptr, &classes};
    auto old_islands = islands;
    auto old_cities = cities;
    auto old_players = players;
    const World old_world{old_islands, old_cities, old_players, wares, nullptr, nullptr, &classes};
    Economy economy;
    economy.economy_rules = EconomyRules::ResidentSales;
    settle(economy, world, lookup);
    const auto minute = [&] {
        std::int64_t gold = 0;
        for (int s = 0; s < 60; ++s) {
            const auto report = step(economy, world, lookup);
            gold += report.resident_gold;
            CHECK(report.taxes == 0);
        }
        return gold;
    };
    CHECK(minute() == 87 && players[0].money == 387 && economy.resident_sales.at(0).last_minute == 87);
    CHECK(cities[0].stock == (std::vector<int>{0, 1, 0, 2}) && cities[1].stock.empty());
    CHECK(economy.supply.at({0, "NAHRUNG"}) < 0.7 && economy.supply.at({0, "WIRTSHAUS"}) < 0.4);
    CHECK(build(world, lookup, {}, 1301, 0, 3, 2, 0).ok());
    CHECK(minute() == 100 && players[0].money == 487 && economy.resident_sales.at(0).last_minute == 100);
    CHECK(cities[0].stock == (std::vector<int>{0, 0, 0, 1}));
    CHECK(demolish(world, lookup, {}, 0, 3, 2).ok);
    CHECK(minute() == 0 && economy.resident_sales.at(0).last_minute == 0 && cities[0].stock[3] == 1);

    Action wait{Action::Kind::Wait};
    wait.seconds = 60;
    const std::vector<Action> history{wait, {Action::Kind::Market, 1301, 0, 3, 2}, wait,
        {Action::Kind::Demolish, 0, 0, 3, 2}, wait};
    Economy replay_economy;
    std::string scenario;
    const auto saved = format_savegame("test.sze", history, economy.economy_rules);
    const auto actions = parse_savegame(saved, scenario, &replay_economy.economy_rules);
    CHECK(saved.starts_with("a1503-save 3\n") && actions == history &&
          replay_economy.economy_rules == EconomyRules::ResidentSales);
    StepReport replay_report;
    CHECK(replay(restored, lookup, {}, actions, &replay_economy, &replay_report) == actions.size());
    CHECK(replay_report.inhabitants == 200 && replay_report.resident_gold == 0);
    CHECK(saved_cities[0].stock == cities[0].stock && saved_players[0].money == players[0].money &&
          replay_economy.resident_sales.at(0).last_minute == 0);
    Economy old_economy;
    const auto old = parse_savegame("a1503-save 2\nscenario test.sze\nwait 61\n", scenario, &old_economy.economy_rules);
    CHECK(old_economy.economy_rules == EconomyRules::MarketRange && replay(old_world, lookup, {}, old, &old_economy) == 1);
    CHECK(old_economy.resident_sales.empty() && old_players[0].money > 300 &&
          old_cities[0].stock == (std::vector<int>{0, 0, 0, 2}));
}

void test_inhabitants() {
    // One class: 300 per house; food (1 t per 100 a minute) and leather (Force), a tavern only to rise.
    BGruppen classes = parse_bgruppen(
        "[BGRUPPE]\n  BGruppeNr: PIONIER\n  Wohnmax: 300\n"
        "  NahrungTab: -2,-2,-2,-2,-1,-1,-1,-1,0,0,0,0,0,0,1,1,2,2,2,2,2\n"
        "  BedarfTab: 1,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,2,2,2,2\n"
        "  InfraTab: -2,-2,-2,-1,-1,-1,0,0,0,0,0,1,1,2,2,2,2,2,2,2,2\n"
        "  VermehrTab: -0.25,-0.15,0,0.2,0.5\n"
        "  Ware: NAHRUNG\n  Menge: 1.0\n  Priority: HIGH\n  Force: TRUE\n"
        "  Ware: LEDER\n  Menge: 0.4\n  Force: TRUE\n"
        "  Ware: WIRTSHAUS ; Aufstieg !!\n  Menge: 0.4\n  Force: FALSE\n");
    CHECK(classes.classes.size() == 1 && classes.classes[0].needs.size() == 3 && classes.classes[0].food_moods.size() == 21);
    CHECK(classes.classes[0].growth.size() == 5 && classes.classes[0].needs[2].ware == "WIRTSHAUS" && !classes.classes[0].needs[2].force);
    std::map<std::uint16_t, AnlageInfo> objects;
    AnlageInfo house;
    house.id = 501;
    house.kind = "PIONIER";
    house.size_x = house.size_y = 2;
    objects[501] = house;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::string> wares = {"UNUSED", "NAHRUNG", "LEDER"};
    std::vector<Island> islands(1);
    islands[0].width = islands[0].height = 16;
    islands[0].gfx.assign(256, 0);
    islands[0].heights.assign(256, 48);
    islands[0].buildings = {IslandObject{501, 0, 0, 48, 2, 2}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    players[0].money = 1000;
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {TerritoryBlock{0, 0, ~0ull}};
    cities[0].stock = {0, 10, 0};
    World world{islands, cities, players, wares, nullptr, nullptr, &classes};
    CHECK(city_housing_capacity(world, lookup, 0) == 300 && city_housing_capacity(world, lookup, -1) == 0);
    {
        auto foreign = cities[0];
        foreign.player = 1;
        cities.push_back(foreign);
        islands[0].buildings.push_back(islands[0].buildings.front());
        CHECK(city_housing_capacity(world, lookup, 1) == 300);  // duplicate building entries count once
        islands[0].buildings.pop_back();
        cities.pop_back();
    }
    Economy economy;
    settle(economy, world, lookup);
    islands[0].buildings.push_back(IslandObject{501, 0, 0, 48, 6, 6});  // built later: one inhabitant
    for (int s = 0; s < 60; ++s) step(economy, world, lookup);
    // 301 inhabitants eat 3.01 t of food a minute; they pay 0.4 gold each a minute.
    CHECK(cities[0].stock[1] == 7 && players[0].money == 1120);
    CHECK(recent_cash_flow(economy).taxes == 120 && recent_cash_flow(economy).net() == 120);
    auto people = city_people(economy, world, lookup, 0);
    CHECK(people.size() == 1 && people[0].houses == 2 && people[0].inhabitants > 301 && people[0].inhabitants < 303);
    // The needs count as they were over the last minute: still very happy.
    CHECK(people[0].mood == 2);
    // Fed, but five minutes without leather: food gives 2, leather (BedarfTab at 0 %) 1: happy.
    cities[0].stock = {0, 100, 0};
    for (int s = 0; s < 300; ++s) step(economy, world, lookup);
    people = city_people(economy, world, lookup, 0);
    CHECK(people[0].mood == 1);
    // Without food for five minutes: very unhappy, they leave.
    const double fed = people[0].inhabitants;
    cities[0].stock = {0, 0, 0};
    for (int s = 0; s < 300; ++s) step(economy, world, lookup);
    people = city_people(economy, world, lookup, 0);
    CHECK(people[0].mood == -2 && people[0].inhabitants < fed - 0.5);

    // The trader: every 5 minutes, at cities with a warehouse, what is above the tons to keep.
    AnlageInfo kontor;
    kontor.id = 1302;
    kontor.kind = "KONTOR";
    objects[1302] = kontor;
    classes.prices["LEDER"] = 40;
    cities[0].stock = {0, 0, 80};
    CHECK(set_selling(world, 0, 2, 20) && !set_selling(world, 5, 2, 20));
    Economy trader;
    trader.seconds = kTraderEvery - 1;
    trader.settled = true;
    step(trader, world, lookup);  // no warehouse: no trader
    CHECK(cities[0].stock[2] >= 79);
    islands[0].buildings.push_back(IslandObject{1302, 0, 0, 48, 0, 5});
    cities[0].stock = {0, 0, 80};
    const auto money = players[0].money;
    trader.seconds = kTraderEvery - 1;
    const auto r = step(trader, world, lookup);
    CHECK(r.sold == kTraderBuysAtMost && r.sales == 40 * kTraderBuysAtMost && cities[0].stock[2] >= 49 && cities[0].stock[2] <= 50);
    CHECK(recent_cash_flow(trader).trader_sales == r.sales);
    CHECK(players[0].money >= money + 40 * kTraderBuysAtMost - 10);  // less any upkeep and leather eaten
    CHECK(set_selling(world, 0, 2, -1) && cities[0].selling.empty());

    // Buying: up to so many tons, for 5/4 of the price, as far as the gold goes; it stops selling.
    CHECK(set_selling(world, 0, 1, 10) && set_buying(world, 0, 1, 40) && cities[0].selling.empty() && cities[0].buying.at(1) == 40);
    classes.prices["NAHRUNG"] = 8;  // 10 gold a ton bought
    cities[0].stock = {0, 25, 0};
    players[0].money = 2000;
    trader.seconds = kTraderEvery - 1;
    const auto b = step(trader, world, lookup);
    CHECK(b.bought == 15 && b.purchases == 150 && cities[0].stock[1] >= 39);
    CHECK(recent_cash_flow(trader).trader_purchases == b.purchases);
    cities[0].stock = {0, 0, 0};
    players[0].money = 55;  // enough for 5 tons
    trader.seconds = kTraderEvery - 1;
    const auto poor = step(trader, world, lookup);
    CHECK(poor.bought == 5 && players[0].money >= 0);
}

void test_rising() {
    const std::string tables = "  NahrungTab: -2,-2,-2,-2,-1,-1,-1,-1,0,0,0,0,0,0,1,1,2,2,2,2,2\n"
                               "  BedarfTab: -2,-2,-2,-1,-1,-1,0,0,0,1,1,2,2,2,2,2,2,2,2,2,2\n"
                               "  InfraTab: -2,-2,-2,-1,-1,-1,0,0,0,0,0,1,1,2,2,2,2,2,2,2,2\n"
                               "  VermehrTab: -0.25,-0.15,0,0.2,0.5\n";
    BGruppen classes = parse_bgruppen("[BGRUPPE]\n  BGruppeNr: PIONIER\n  Wohnmax: 8\n" + tables +
                                      "  Ware: NAHRUNG\n  Menge: 1.0\n  Force: TRUE\n"
                                      "  Ware: SALZ\n  Menge: 0.2\n  Force: FALSE\n"
                                      "  BGruppeNr: SIEDLER\n  Wohnmax: 15\n" + tables + "  Ware: NAHRUNG\n  Menge: 0.9\n  Force: TRUE\n"
                                      "[BAUSTUFEN]\n  Stufe:   INFRA_STUFE_2A, 1, 8\n");
    CHECK(classes.levels.size() == 1 && classes.levels.at("INFRA_STUFE_2A").people == 1 && classes.levels.at("INFRA_STUFE_2A").inhabitants == 8);
    std::map<std::uint16_t, AnlageInfo> objects;
    for (const auto& [id, kind] : {std::pair<std::uint16_t, const char*>{501, "PIONIER"}, {520, "SIEDLER"}}) {
        AnlageInfo o;
        o.id = id;
        o.kind = kind;
        o.size_x = o.size_y = 4;
        objects[id] = o;
    }
    AnlageInfo farm;  // needs 8 settlers or more
    farm.id = 809;
    farm.kind = "PLANTAGE";
    farm.size_x = farm.size_y = 2;
    farm.infra_min = "INFRA_STUFE_2A";
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        const auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
    };
    const std::vector<std::uint16_t> ids = {501, 520};
    const std::vector<std::string> wares = {"UNUSED", "NAHRUNG", "SALZ", "WERKZEUG", "HOLZ", "ZIEGEL"};
    std::vector<Island> islands(1);
    islands[0].width = islands[0].height = 16;
    islands[0].gfx.assign(256, 0);
    islands[0].heights.assign(256, 48);
    islands[0].buildings = {IslandObject{501, 0, 0, 48, 2, 2}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    std::vector<City> cities(1);
    cities[0].island = 0;
    cities[0].territory = {TerritoryBlock{0, 0, ~0ull}};
    cities[0].stock = {0, 50, 50, 1, 3, 0};  // one wood short
    Economy economy;
    World world{islands, cities, players, wares, nullptr, nullptr, &classes, &ids, &economy};
    settle(economy, world, lookup);
    for (int s = 0; s < 5; ++s) step(economy, world, lookup);
    CHECK(islands[0].buildings[0].id == 501);  // not enough wood
    const auto pioneer = household_status(economy, world, lookup, 0, 2, 2, 501);
    CHECK(pioneer && pioneer->city == 0 && pioneer->residents == 8.0 && pioneer->full && pioneer->supplied &&
          pioneer->next_class == "SIEDLER" && pioneer->missing_materials == (std::array<int, 4>{0, 1, 0, 0}));
    const auto locked = check_build(world, lookup, farm, 0, 6, 6, 0);
    CHECK(locked.placement.refusal == Refusal::Locked && locked.missing == "8 SIEDLER (0 now)");
    cities[0].stock[4] = 4;
    const auto r = step(economy, world, lookup);
    // A settler house now, with its eight pioneers, built of a tool and four wood.
    CHECK(r.risen == 1 && islands[0].buildings[0].id == 520 && cities[0].stock[3] == 0 && cities[0].stock[4] == 0);
    CHECK(!household_status(economy, world, lookup, 0, 2, 2, 501));
    const auto settler = household_status(economy, world, lookup, 0, 2, 2, 520);
    CHECK(settler && settler->capacity == 15 && !settler->full && settler->next_class == "BUERGER");
    const auto people = city_people(economy, world, lookup, 0);
    CHECK(people.size() == 2 && people[1].houses == 1 && people[1].inhabitants >= 8 && people[0].houses == 0);
    CHECK(check_build(world, lookup, farm, 0, 6, 6, 0).ok());  // eight settlers now

    // The first city unlocks the farm for a second island, but that island pays the materials.
    islands.push_back(islands.front());
    islands.back().buildings.clear();
    City second;
    second.island = 1;
    second.territory = {TerritoryBlock{0, 0, ~0ull}};
    second.stock.resize(wares.size());
    cities.push_back(std::move(second));
    farm.build_materials[1] = 2;  // wood
    objects.emplace(static_cast<std::uint16_t>(farm.id), farm);
    cities[0].stock[4] = 8;
    CHECK(!has_level(world, lookup, farm, 1) && has_level_anywhere(world, lookup, farm));
    CHECK(check_build(world, lookup, farm, 1, 6, 6, 0).placement.refusal == Refusal::TooExpensive);
    cities[1].stock[4] = 2;
    cities[0].player = 1;
    CHECK(check_build(world, lookup, farm, 1, 6, 6, 0).placement.refusal == Refusal::Locked);
    cities[0].player = 0;
    const auto built = build(world, lookup, ids, static_cast<std::uint16_t>(farm.id), 1, 6, 6, 0);
    CHECK(built.ok() && built.city == 1 && cities[1].stock[4] == 0 && cities[0].stock[4] == 8);

    // Without food the settlers turn furious, move out, and the house falls back to pioneers.
    cities[0].stock[1] = 0;
    int fell_at = -1;
    for (int s = 0; s < 3600 && fell_at < 0; ++s) {
        if (step(economy, world, lookup).fallen == 1) fell_at = s;
    }
    CHECK(fell_at > 60 && islands[0].buildings[0].id == 501);
    CHECK(economy.inhabitants.at({0, 2, 2, 501}) <= 8);
    // Pioneers do not fall further (NoDowngrade or no class below).
    for (int s = 0; s < 300; ++s) CHECK(step(economy, world, lookup).fallen == 0);
}

void test_service_area() {
    // A 4x4 house at (0, 0) reaches fields nearer than 3 to its edge (straight line).
    const Footprint house{0, 0, 4, 4};
    CHECK(in_reach(house, 3, 5, 2) && !in_reach(house, 3, 6, 2) && in_reach(house, 3, 5, 5) && !in_reach(house, 3, 6, 5));
    CHECK(in_reach(house, 3, Footprint{6, 0, 2, 2}) == false && in_reach(house, 3, Footprint{5, 4, 2, 2}));

    // Two pioneer houses, one with a tavern in its service area (5 fields) and one far from it: the
    // tavern need is met for half of the houses.
    BGruppen classes = parse_bgruppen("[BGRUPPE]\n  BGruppeNr: PIONIER\n  Wohnmax: 8\n"
                                      "  InfraTab: -2,-2,-2,-2,-2,-2,-2,-2,-2,-2,0,0,0,0,0,0,0,0,0,0,2\n"
                                      "  VermehrTab: 0,0,0,0,0\n  Ware: WIRTSHAUS\n  Menge: 0\n  Force: TRUE\n");
    AnlageInfo home;
    home.id = 501;
    home.kind = "PIONIER";
    home.size_x = home.size_y = 4;
    home.reach = 5;
    AnlageInfo tavern = home;
    tavern.id = 1335;
    tavern.kind = "WIRT";
    tavern.reach = 20;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* { return id == 501 ? &home : id == 1335 ? &tavern : nullptr; };
    std::vector<Island> islands(1);
    islands[0].width = 64;
    islands[0].height = 8;
    islands[0].gfx.assign(512, 0);
    islands[0].heights.assign(512, 48);
    islands[0].buildings = {IslandObject{501, 0, 0, 48, 0, 0}, IslandObject{1335, 0, 0, 48, 6, 0}, IslandObject{501, 0, 0, 48, 50, 0}};
    std::vector<Player> players(1);
    players[0].kind = 8;
    std::vector<City> cities(1);
    cities[0].island = 0;
    for (int x = 0; x < 64; x += 8) cities[0].territory.push_back(TerritoryBlock{x, 0, ~0ull});
    const std::vector<std::string> wares = {"UNUSED"};
    const std::vector<std::uint16_t> ids = {501, 1335};
    Economy economy;
    World world{islands, cities, players, wares, nullptr, nullptr, &classes, &ids, &economy};
    settle(economy, world, lookup);
    for (int s = 0; s < 600; ++s) step(economy, world, lookup);
    const double share = economy.supply.at({0, "WIRTSHAUS"});
    CHECK(share > 0.45 && share < 0.55);
    CHECK(economy.moods.at({0, "PIONIER"}) == 0);  // half: the InfraTab's middle
    const auto near = household_status(economy, world, lookup, 0, 0, 0, 501);
    const auto far = household_status(economy, world, lookup, 0, 50, 0, 501);
    CHECK(near && far && near->needs.size() == 1 && far->needs.size() == 1 &&
          near->needs[0].city_supply == std::optional{share} && far->needs[0].city_supply == std::optional{share} &&
          near->needs[0].local_service == std::optional{true} && far->needs[0].local_service == std::optional{false});
    // Two full houses of 8 pioneers pay 0.4 gold each a minute; nothing here costs upkeep.
    const auto rates = step(economy, world, lookup);
    CHECK(std::abs(rates.taxes_per_minute - 6.4) < 0.01 && rates.upkeep_per_minute == 0);
}

void test_ships() {
    // A 20x20 island at (10, 10): land (48) but a bay of water in its middle column x 19..20 from
    // y 10 to 24; around it the sea.
    std::vector<Island> islands(1);
    islands[0].x = islands[0].y = 10;
    islands[0].width = islands[0].height = 20;
    islands[0].gfx.assign(400, 0);
    islands[0].heights.assign(400, 48);
    for (int y = 0; y < 15; ++y) {
        for (int x = 9; x < 11; ++x) islands[0].heights[static_cast<std::size_t>(y * 20 + x)] = 20;
    }
    std::vector<City> cities;
    std::vector<Player> players(1);
    const std::vector<std::string> wares;
    std::vector<Unit> units(1);
    units[0].x = 5.5f;
    units[0].y = 5.5f;
    World world{islands, cities, players, wares, nullptr, &units};
    world.width = world.height = 64;
    CHECK(is_water(world, 5, 5) && !is_water(world, 10, 10) && is_water(world, 19, 12) && !is_water(world, 19, 25) && !is_water(world, 64, 5));
    // Around the island: from the left side to the right side, never over land.
    const auto route = find_route(world, 5.5f, 20.5f, 35.5f, 20.5f);
    CHECK(!route.empty() && route.back() == (Waypoint{35.5f, 20.5f}));
    Waypoint at{5.5f, 20.5f};
    float length = 0;
    for (const auto& p : route) {
        for (int k = 0; k <= 20; ++k) {
            const float t = static_cast<float>(k) / 20;
            CHECK(is_water(world, static_cast<int>(at.x + (p.x - at.x) * t), static_cast<int>(at.y + (p.y - at.y) * t)));
        }
        length += std::hypot(p.x - at.x, p.y - at.y);
        at = p;
    }
    CHECK(length > 30 && length < 50);  // round the island's corner, not straight through
    // Into the bay: the nearest water to a target on land; nowhere: no route.
    const auto bay = find_route(world, 19.5f, 5.5f, 19.5f, 27.5f);
    CHECK(!bay.empty() && bay.back().y < 25 && is_water(world, static_cast<int>(bay.back().x), static_cast<int>(bay.back().y)));
    CHECK(find_route(world, 15.5f, 15.5f, 5.5f, 5.5f).empty());  // from land
    {
        // Below HEIGHT 48 the texture decides: sand (25) is a beach, coastal water (33) is water.
        // A strip of beach at x 4..5 splits the 10x10 island's water; HEIGHT 8 is always water.
        std::vector<Island> coast(1);
        coast[0].width = coast[0].height = 10;
        coast[0].gfx.assign(100, 33 << 8);
        coast[0].heights.assign(100, 24);
        for (int y = 0; y < 10; ++y) {
            for (int x = 4; x < 6; ++x) coast[0].gfx[static_cast<std::size_t>(y * 10 + x)] = 25 << 8;
        }
        coast[0].heights[0] = 8;
        coast[0].gfx[0] = 25 << 8;
        std::vector<City> no_cities;
        World shore{coast, no_cities, players, wares, nullptr, nullptr};
        shore.width = shore.height = 10;  // the island fills the world: no way round the beach
        CHECK(is_water(shore, 2, 2) && !is_water(shore, 4, 2) && !is_water(shore, 5, 7) && is_water(shore, 0, 0));
        CHECK(find_route(shore, 2.5f, 2.5f, 8.5f, 2.5f).empty());  // not across the beach
        // A ship lying on the beach sets out to the water next to it, then sails on.
        const auto launch = find_route(shore, 4.5f, 2.5f, 1.5f, 8.5f);
        CHECK(!launch.empty() && launch.back() == (Waypoint{1.5f, 8.5f}));
    }
    // Directions: right on the screen 2, down 6, left 10, up 14 (unturned view).
    CHECK(ship_direction(-1, 1) == 2 && ship_direction(1, 1) == 6 && ship_direction(1, -1) == 10 && ship_direction(-1, -1) == 14);
    // Sailing: 2 fields a second along the route.
    CHECK(order_sail(world, 0, 5.5f, 25.5f) && units[0].route.size() == 1);
    CHECK(sail(world, 4) == 0 && std::abs(units[0].y - 13.5f) < 1e-4f && units[0].direction == ship_direction(0, 1));
    CHECK(sail(world, 10) == 1 && units[0].route.empty() && units[0].y == 25.5f);
    CHECK(!order_sail(world, 1, 0, 0));  // no such ship

    // Trade at a warehouse: the human player's city on the island owns a KONTOR (4x4 at 0, 16,
    // world 10..13, 26..29); the ship lies 4 fields off it.
    AnlageInfo kontor;
    kontor.id = 1302;
    kontor.kind = "KONTOR";
    kontor.size_x = kontor.size_y = 4;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* { return id == 1302 ? &kontor : nullptr; };
    islands[0].buildings = {IslandObject{1302, 0, 0, 48, 0, 16}};
    players[0].kind = 8;
    cities.resize(1);
    cities[0].island = 0;
    cities[0].territory = {TerritoryBlock{0, 16, ~0ull}};
    cities[0].stock = {0, 120, 7};
    units[0].holds = 3;
    units[0].cargo = {{2, 45}};
    units[0].x = 5.5f;
    units[0].y = 28.5f;
    CHECK(docked_city(world, lookup, 0) == 0);
    CHECK(load(world, lookup, 0, 2, 20) == 7 && units[0].cargo.size() == 2 && units[0].cargo[0].tons == 50 && units[0].cargo[1].tons == 2);
    CHECK(load(world, lookup, 0, 1, 200) == 50 && cities[0].stock[1] == 70 && units[0].cargo.size() == 3);  // one hold left
    CHECK(load(world, lookup, 0, 1, 10) == 0);  // full
    CHECK(unload(world, lookup, 0, 2, 100) == 52 && cities[0].stock[2] == 52 && units[0].cargo.size() == 1);
    units[0].x = 5.5f;
    units[0].y = 45.5f;  // far from the warehouse
    CHECK(docked_city(world, lookup, 0) == -1 && unload(world, lookup, 0, 1, 10) == 0);
    // The savegame keeps the order.
    Action a;
    a.kind = Action::Kind::Sail;
    a.unit = 0;
    a.x = 40;
    a.y = 12;
    std::string scenario;
    const auto text = format_savegame("x.sze", {a});
    CHECK(text.find("sail 0 40 12\n") != std::string::npos && parse_savegame(text, scenario).at(0) == a);
    Action l;
    l.kind = Action::Kind::Unload;
    l.unit = 2;
    l.ware = 33;
    l.keep = 15;
    const auto text2 = format_savegame("x.sze", {l});
    CHECK(text2.find("unload 2 33 15\n") != std::string::npos && parse_savegame(text2, scenario).at(0) == l);
}

void test_island_survey() {
    // The scenario flags belong to player numbers, irrespective of the players' vector order.
    std::vector<Island> islands(3);
    for (auto& island : islands) {
        island.width = island.height = 8;
        island.heights.assign(64, 48);
    }
    islands[0].x = islands[0].y = 24;
    islands[0].discover_raw = 0xff000002u;
    islands[1].x = 24;
    islands[1].y = 48;
    islands[1].discover_raw = 1u << 3;
    islands[2].x = 20;
    islands[2].y = 24;
    islands[2].width = 4;
    islands[2].heights.assign(32, 24);
    islands[2].gfx.assign(32, 33 << 8);  // the coastal water in front of island 0 is not land
    std::vector<City> cities;
    std::vector<Player> players(2);
    players[0].kind = 8;
    players[0].number = 3;
    players[1].number = 1;
    const std::vector<std::string> wares;
    std::vector<Unit> units(2);
    units[0].player = 3;
    units[0].x = 10.5f;
    units[0].y = 25.5f;
    units[1].player = 1;
    units[1].x = 18.5f;
    units[1].y = 25.5f;
    World world{islands, cities, players, wares, nullptr, &units};
    world.width = world.height = 64;
    const ObjectLookup lookup = [](std::uint16_t) -> const AnlageInfo* { return nullptr; };
    const auto original_units = units;
    Economy economy;
    settle(economy, world, lookup);
    CHECK(!islands[0].surveyed_by(3) && islands[0].surveyed_by(1) && islands[1].surveyed_by(3));
    CHECK(!islands[2].surveyed_by(3) && nearest_survey_island(world, units[0]) == -1);

    Action sail_to;
    sail_to.kind = Action::Kind::Sail;
    sail_to.unit = 0;
    sail_to.x = 18;
    sail_to.y = 25;
    Action wait;
    wait.kind = Action::Kind::Wait;
    wait.seconds = 4;
    CHECK(replay(world, lookup, {}, {sail_to, wait}, &economy) == 2);
    CHECK(nearest_survey_island(world, units[0]) == 0 && islands[0].surveyed_by(3));
    CHECK(islands[0].discover_raw == 0xff000002u && !islands[2].surveyed_by(3));
    Action sail_back = sail_to;
    sail_back.x = 10;
    CHECK(replay(world, lookup, {}, {sail_back, wait}, &economy) == 2);
    CHECK(nearest_survey_island(world, units[0]) == -1 && islands[0].surveyed_by(3));
    islands[0].surveyed_players = 0;
    units = original_units;
    Economy restored;
    CHECK(replay(world, lookup, {}, {sail_to, wait, sail_back, wait}, &restored) == 4);
    CHECK(nearest_survey_island(world, units[0]) == -1 && islands[0].surveyed_by(3));
}

void test_savegame_text() {
    std::vector<Action> actions = {{Action::Kind::Build, 809, 0, 84, 66, 1}, {Action::Kind::Demolish, 0, 2, 63, 52, 0}};
    Action wait;
    wait.kind = Action::Kind::Wait;
    wait.seconds = 125;
    actions.insert(actions.begin() + 1, wait);
    Action sell;
    sell.kind = Action::Kind::Sell;
    sell.city = 3;
    sell.ware = 33;
    sell.keep = 20;
    actions.push_back(sell);
    const std::string text = format_savegame("Languages/Eng/Scenes/x.sze", actions);
    CHECK(text.find("sell 3 33 20\n") != std::string::npos);
    Action buy = sell;
    buy.kind = Action::Kind::Buy;
    buy.keep = 50;
    const auto with_buy = format_savegame("x.sze", {buy});
    std::string where;
    CHECK(with_buy.find("buy 3 33 50\n") != std::string::npos && parse_savegame(with_buy, where).at(0) == buy);
    std::string scenario;
    const auto back = parse_savegame(text, scenario);
    CHECK(scenario == "Languages/Eng/Scenes/x.sze" && back == actions);
    CHECK(savegame_seconds(back) == 125);
    Action zero = wait;
    zero.seconds = 0;
    Action merged = wait;
    merged.seconds *= 2;
    CHECK(compact_savegame({wait, zero, wait, sell, wait}) == (std::vector<Action>{merged, sell, wait}));
    Action maximum = wait;
    maximum.seconds = std::numeric_limits<int>::max();
    const std::vector<Action> long_wait{maximum, wait};
    CHECK(compact_savegame(long_wait) == long_wait);
    CHECK(savegame_seconds(long_wait) == static_cast<std::int64_t>(maximum.seconds) + wait.seconds);
    EconomyRules rules{};
    const auto commented = parse_savegame("\xef\xbb\xbf" "a1503-save 19\r\n  # comment\r\nscenario dir/a # b.sze  \r\n"
                                         "\t \r\n wait 125 # note\r\n", scenario, &rules);
    CHECK(scenario == "dir/a # b.sze" && rules == EconomyRules::CityHealth && commented == std::vector<Action>{wait});
    for (const std::string_view invalid : {"scenario other.sze", "wait 5 surplus", "build 0 65536 1 1 0",
                                            "build 0 -1 1 1 0", "build -1 500 1 1 0"}) {
        const auto invalid_save = "a1503-save 19\nscenario test.sze\n" + std::string(invalid) + "\n";
        CHECK(throws<FormatError>([&] { parse_savegame(invalid_save, scenario, &rules); }));
        CHECK(scenario == "dir/a # b.sze" && rules == EconomyRules::CityHealth);
    }
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 19\nwait 4\nscenario test.sze\n", scenario); }));

    CHECK(throws<FormatError>([&] { parse_savegame("hello\n", scenario); }));
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 1\nscenario a\nbuild 1 2\n", scenario); }));
}

void test_ship_trade_routes() {
    std::vector<Island> islands(2);
    std::vector<City> cities(2);
    for (int i = 0; i < 2; ++i) {
        auto& island = islands[static_cast<std::size_t>(i)];
        island.x = 12 + 24 * i;
        island.y = 10;
        island.width = island.height = 12;
        island.heights.assign(144, 48);
        island.buildings = {{1302, 0, 0, 48, 0, 4}};
        auto& city = cities[static_cast<std::size_t>(i)];
        city.island = i;
        city.territory = {TerritoryBlock{0, 4, ~0ull}};
        city.stock = {0, i == 0 ? 35 : 0, 0};
    }
    std::vector<Player> players(1);
    players[0].kind = 8;
    std::vector<Unit> ships(1);
    ships[0].x = 7.5f;
    ships[0].y = 15.5f;
    ships[0].holds = 2;
    ships[0].cargo = {{1, 8}, {2, 50}};
    const std::vector<std::string> wares = {"UNUSED", "HOLZ", "WERKZEUG"};
    const World world{islands, cities, players, wares, nullptr, &ships, nullptr, nullptr, nullptr, 64, 64};
    const AnlageInfo warehouse{.id = 1302, .kind = "KONTOR", .size_x = 4, .size_y = 4};
    const ObjectLookup lookup = [&](std::uint16_t id) { return id == warehouse.id ? &warehouse : nullptr; };
    const ShipTradeOrder order{0, 1, 1, 20};
    const auto initial_islands = islands;
    const auto initial_cities = cities;
    const auto initial_ships = ships;
    CHECK(trade_ports(world, lookup) == (std::vector<int>{0, 1}));
    CHECK(start_trade_route(world, lookup, 0, {0, 0, 1, 20}) == TradeRouteResult::InvalidOrder);
    CHECK(start_trade_route(world, lookup, 0, {0, 1, 0, 20}) == TradeRouteResult::InvalidOrder);
    cities[1].player = 9;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::MissingWarehouse);
    cities[1].player = 0;
    ships[0].x = 15.5f;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::NoWaterRoute);
    ships[0].x = initial_ships[0].x;
    Island barrier;
    barrier.x = 26;
    barrier.width = 3;
    barrier.height = 64;
    barrier.heights.assign(192, 48);
    islands.push_back(std::move(barrier));
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::NoWaterRoute && ships[0].route.empty());
    islands.pop_back();
    ships[0].cargo[0].tons = 50;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    Economy full_holds;
    step(full_holds, world, lookup);
    CHECK(ships[0].route.empty() && cities[0].stock[1] == 35);
    CHECK(stop_trade_route(world, 0));
    ships[0] = initial_ships[0];

    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    Economy economy;
    step(economy, world, lookup);
    CHECK(ships[0].trade && ships[0].trade->in_transit == 20 && cities[0].stock[1] == 15);
    for (int i = 0; i < 4; ++i) step(economy, world, lookup);
    const Action start{.kind = Action::Kind::StartTradeRoute, .trade = order};
    const Action wait{.kind = Action::Kind::Wait, .seconds = 5};
    const Action stop{.kind = Action::Kind::StopTradeRoute};
    std::string scenario;
    const auto saved = format_savegame("ports.sze", {start, wait});
    CHECK(saved.find("ship_trade 0 0 1 1 20\n") != std::string::npos);
    const auto restored = parse_savegame(saved, scenario);
    CHECK(restored == (std::vector<Action>{start, wait}) && scenario == "ports.sze");
    CHECK(parse_savegame(format_savegame("ports.sze", {stop}), scenario).at(0) == stop);
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 11\nscenario ports.sze\nship_trade 0 0 1 1 51\n", scenario); }));
    auto replay_islands = initial_islands;
    auto replay_cities = initial_cities;
    auto replay_ships = initial_ships;
    Economy resumed;
    const World replay_world{replay_islands, replay_cities, players, wares, nullptr, &replay_ships,
                             nullptr, nullptr, nullptr, 64, 64};
    CHECK(replay(replay_world, lookup, {1302}, restored, &resumed) == 2);
    CHECK(ships[0].x == replay_ships[0].x && ships[0].y == replay_ships[0].y && ships[0].route == replay_ships[0].route);
    for (int i = 0; i < 100; ++i) {
        step(economy, world, lookup);
        step(resumed, replay_world, lookup);
    }
    CHECK(cities[0].stock[1] == 0 && cities[1].stock[1] == 35 && cities[1].stock == replay_cities[1].stock);
    CHECK(ships[0].trade && ships[0].trade->in_transit == 0 && ships[0].route.empty());
    CHECK(ships[0].cargo.size() == 2 && ships[0].cargo[0].tons == 8 && ships[0].cargo[1].tons == 50);

    cities[0].stock[1] = 20;
    step(economy, world, lookup);
    islands[1].buildings.clear();
    for (int i = 0; i < 40; ++i) step(economy, world, lookup);
    CHECK(ships[0].trade && ships[0].trade->blocked && ships[0].trade->in_transit == 20 && ships[0].route.empty());
    CHECK(cities[1].stock[1] == 35);
    islands[1].buildings = initial_islands[1].buildings;
    step(economy, world, lookup);
    CHECK(cities[1].stock[1] == 55 && !ships[0].route.empty());
    CHECK(stop_trade_route(world, 0) && !ships[0].trade && ships[0].route.empty());
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    CHECK(order_sail(world, 0, 60.5f, 30.5f) && !ships[0].trade);
    {
        for (int holds = 0; holds <= 8; ++holds) {
            Unit capacity;
            capacity.holds = holds;
            CHECK(ship_capacity(capacity) == holds*50);
        }
        ships = initial_ships;
        cities = initial_cities;
        ships[0].holds = 3;
        ships[0].cargo.clear();
        cities[0].stock[1] = 300;
        Economy expanded;
        expanded.economy_rules = EconomyRules::ShipCapacity;
        World capacity_world = world;
        capacity_world.economy = &expanded;
        const ShipTradeOrder bulk{0, 1, 1, 120};
        expanded.economy_rules = EconomyRules::MountainResources;
        CHECK(start_trade_route(capacity_world, lookup, 0, bulk) == TradeRouteResult::InvalidOrder);
        expanded.economy_rules = EconomyRules::ShipCapacity;
        CHECK(start_trade_route(capacity_world, lookup, 0, {0, 1, 1, 151}) == TradeRouteResult::InvalidOrder);
        CHECK(start_trade_route(capacity_world, lookup, 0, bulk) == TradeRouteResult::Started);
        step(expanded, capacity_world, lookup);
        CHECK(ships[0].trade->in_transit == 120 && ships[0].cargo.size() == 3 && cities[0].stock[1] == 180);
        for (int seconds = 1; seconds < 100; ++seconds) step(expanded, capacity_world, lookup);
        CHECK(cities[0].stock[1] == 0 && cities[1].stock[1] == 300);
        const Action bulk_start{.kind = Action::Kind::StartTradeRoute, .trade = bulk};
        const Action bulk_wait{.kind = Action::Kind::Wait, .seconds = 100};
        const auto text = format_savegame("ports.sze", {bulk_start, bulk_wait}, EconomyRules::ShipCapacity);
        EconomyRules parsed_rules;
        const auto journal = parse_savegame(text, scenario, &parsed_rules);
        CHECK(parsed_rules == EconomyRules::ShipCapacity && journal[0].trade.tons == 120);
        ships = initial_ships;
        cities = initial_cities;
        ships[0].holds = 3;
        ships[0].cargo.clear();
        cities[0].stock[1] = 300;
        Economy restored_bulk;
        restored_bulk.economy_rules = parsed_rules;
        CHECK(replay(world, lookup, {1302}, journal, &restored_bulk) == 2);
        CHECK(cities[0].stock[1] == 0 && cities[1].stock[1] == 300);
        CHECK(stop_trade_route(world, 0));
        CHECK(unload(world, lookup, 0, 1, 1000) == 0); // already delivered
    }
}

void test_ship_route_diagnostics() {
    Unit manifest;
    manifest.holds = 3;
    manifest.cargo = {{1, 20}, {2, 10}};
    CHECK(ship_cargo_room(manifest, 1) == 80);
    CHECK(ship_cargo_room(manifest, 2) == 90);
    CHECK(ship_cargo_room(manifest, 3) == 50);
    CHECK(ship_cargo_room(manifest, -1) == 0);
    manifest.cargo.push_back({2, 1});
    CHECK(ship_cargo_room(manifest, 3) == 0); // Free tons in unrelated partial holds cannot hold a new ware.
    CHECK(ship_cargo_room(manifest, 2) == 89);
    manifest.holds = 0; manifest.cargo.clear();
    CHECK(ship_cargo_room(manifest, 1) == 0);
    manifest.holds = 4;
    CHECK(ship_cargo_room(manifest, 1) == 200);
    manifest.route = {{3, 0}, {3, 4}};
    CHECK(ship_travel_seconds(manifest) == 4); // 7 fields, rounded up at 2 fields per second.
    manifest.x = 1;
    CHECK(ship_travel_seconds(manifest) == 3);
    manifest.route = {{1, 0}, {1, 0}};
    CHECK(ship_travel_seconds(manifest) == 0);
    manifest.route.clear();
    CHECK(ship_travel_seconds(manifest) == 0);
    std::vector<Island> islands(2);
    std::vector<City> cities(2);
    for (int i = 0; i < 2; ++i) {
        auto& island = islands[static_cast<std::size_t>(i)];
        island.x = 12 + 24*i; island.y = 10;
        island.width = island.height = 12; island.heights.assign(144, 48);
        island.buildings = {{1302, 0, 0, 48, 0, 4}};
        auto& city = cities[static_cast<std::size_t>(i)];
        city.island = i; city.territory = {{0, 4, ~0ull}}; city.stock = {0, 35, 0};
    }
    std::vector<Player> players(1); players[0].kind = 8; players[0].money = 5000;
    std::vector<Unit> ships(1); ships[0].x = 7.5f; ships[0].y = 15.5f; ships[0].holds = 2;
    const std::vector<std::string> wares{"UNUSED", "HOLZ", "WERKZEUG"};
    World world{islands, cities, players, wares, nullptr, &ships, nullptr, nullptr, nullptr, 64, 64};
    const AnlageInfo warehouse{.id = 1302, .kind = "KONTOR", .size_x = 4, .size_y = 4};
    const ObjectLookup lookup = [&](std::uint16_t id) { return id == warehouse.id ? &warehouse : nullptr; };
    const auto status = [&] { return ship_trade_status(world, lookup, 0); };
    CHECK(!status());
    CHECK(!ship_trade_status(world, lookup, -1));
    CHECK(!ship_trade_status(world, lookup, 1));
    CHECK(start_trade_route(world, lookup, 0, {0, 1, 1, 20}) == TradeRouteResult::Started);
    CHECK(status() && status()->phase == ShipTradePhase::ToSource && !status()->attention);
    CHECK(status()->source_stock == 35 && status()->destination_stock == 35 && status()->loadable_now == 20);
    const auto initial_route = ships[0].route;
    for (int i = 0; i < 10; ++i) CHECK(status()->cargo_room == 100);
    CHECK(ships[0].route == initial_route && ships[0].cargo.empty() && cities[0].stock[1] == 35 && players[0].money == 5000);
    sail(world, 1); CHECK(service_trade_routes(world, lookup));
    CHECK(status()->phase == ShipTradePhase::Delivering && !status()->attention);
    CHECK(status()->source_stock == 15 && ships[0].trade->in_transit == 20);
    const auto moving = ships[0]; const auto original_eta = status()->seconds_left;
    CHECK(original_eta > 0);
    sail(world, 1);
    CHECK(status()->seconds_left == original_eta - 1);
    const auto warehouse_buildings = islands[0].buildings;
    islands[0].buildings.clear();
    CHECK(status()->phase == ShipTradePhase::Delivering && status()->attention && status()->destination_available);
    ships[0].route.clear(); ships[0].x = ships[0].trade->dropoff.x; ships[0].y = ships[0].trade->dropoff.y;
    CHECK(status()->phase == ShipTradePhase::ReadyToUnload);
    CHECK(!service_trade_routes(world, lookup));
    CHECK(cities[1].stock[1] == 55 && ships[0].trade->in_transit == 0);
    CHECK(status()->phase == ShipTradePhase::MissingSource);
    islands[1].buildings.clear();
    CHECK(status()->phase == ShipTradePhase::MissingBoth);
    islands[0].buildings = warehouse_buildings;
    CHECK(status()->phase == ShipTradePhase::MissingDestination);
    islands[1].buildings = warehouse_buildings;
    CHECK(status()->phase == ShipTradePhase::Returning);
    CHECK(service_trade_routes(world, lookup));
    CHECK(status()->phase == ShipTradePhase::ToSource);
    ships[0] = moving; ships[0].route.clear(); ships[0].trade->in_transit = 0;
    ships[0].x = ships[0].trade->pickup.x; ships[0].y = ships[0].trade->pickup.y;
    cities[0].stock[1] = 0; ships[0].cargo.clear();
    CHECK(status()->phase == ShipTradePhase::WaitingForGoods && status()->attention);
    CHECK(!service_trade_routes(world, lookup));
    cities[0].stock[1] = 8;
    CHECK(status()->phase == ShipTradePhase::ReadyToLoad && !status()->attention && status()->loadable_now == 8);
    ships[0].cargo = {{2, 10}, {2, 10}};
    CHECK(status()->phase == ShipTradePhase::NoCargoRoom && status()->attention && status()->cargo_room == 0);
    CHECK(!service_trade_routes(world, lookup));
    ships[0].cargo = {{1, 45}, {2, 10}};
    CHECK(status()->loadable_now == 5 && status()->cargo_room == 5);
    CHECK(service_trade_routes(world, lookup));
    CHECK(ships[0].trade->in_transit == 5 && cities[0].stock[1] == 3);
    ships[0].trade->order.source = -1;
    CHECK(status()->phase == ShipTradePhase::InvalidOrder && status()->attention);
    ships[0].trade->order.source = 0; ships[0].trade->order.ware = 99;
    CHECK(status()->phase == ShipTradePhase::InvalidOrder);
    ships[0].trade->order.ware = 0;
    CHECK(status()->phase == ShipTradePhase::InvalidOrder);
    ships[0].player = 1;
    CHECK(!status());
    ships[0].player = 0; ships[0].kind = UnitKind::Soldier;
    CHECK(!status());
    ships[0].kind = UnitKind::Ship; players[0].kind = 0;
    CHECK(!status());
    players[0].kind = 8; world.units = nullptr;
    CHECK(!status());
    CHECK(std::string(ship_trade_phase_name(ShipTradePhase::MissingSource)) != ship_trade_phase_name(ShipTradePhase::MissingDestination));
}

void test_ship_trade_plans() {
    std::vector<Island> islands(3);
    std::vector<City> cities(3);
    for (int i = 0; i < 3; ++i) {
        auto& island = islands[static_cast<std::size_t>(i)];
        island.x = 12 + 24*i; island.y = 10;
        island.width = island.height = 12; island.heights.assign(144, 48);
        island.buildings = {{1302, 0, 0, 48, 0, 4}};
        auto& city = cities[static_cast<std::size_t>(i)];
        city.island = i; city.territory = {{0, 4, ~0ull}}; city.stock = {0, 0, 0, 0};
    }
    cities[0].stock = {0, 100, 100, 0};
    cities[2].stock = {0, 0, 0, 60};
    std::vector<Player> players(1); players[0].kind = 8; players[0].money = 5000;
    std::vector<Unit> ships(1); ships[0].x = 7.5f; ships[0].y = 15.5f; ships[0].holds = 2;
    const std::vector<std::string> wares{"UNUSED", "HOLZ", "WERKZEUG", "TUCH"};
    const AnlageInfo warehouse{.id = 1302, .kind = "KONTOR", .size_x = 4, .size_y = 4};
    const ObjectLookup lookup = [&](std::uint16_t id) { return id == warehouse.id ? &warehouse : nullptr; };
    Economy economy; economy.economy_rules = EconomyRules::TradePlans;
    World world{islands, cities, players, wares, nullptr, &ships, nullptr, nullptr, &economy, 96, 64};
    const auto initial_ships = ships;
    const auto initial_cities = cities;

    // 0: load wood and tools; 1: unload wood; 2: unload tools, load cloth into the freed hold; back
    // at 0 unload the cloth before loading again.
    TradePlan plan(3);
    plan[0].city = 0; plan[0].actions[0] = {{1, 30}, {2, 20}}; plan[0].actions[2] = {{3, 50}};
    plan[1].city = 1; plan[1].actions[2] = {{1, 50}};
    plan[2].city = 2; plan[2].actions[3] = {{2, 50}}; plan[2].actions[1] = {{3, 40}};
    CHECK(valid_trade_plan(world, ships[0], plan));
    const auto refused = [&](auto change) {
        auto bad = plan;
        change(bad);
        return start_trade_plan(world, lookup, 0, bad) == TradeRouteResult::InvalidOrder && !ships[0].trade;
    };
    CHECK(refused([](auto& p) { p.resize(1); }));
    CHECK(refused([](auto& p) { p[1].city = 0; }));
    CHECK(refused([](auto& p) { p[2].city = 0; }));  // The last stop leads back to the first.
    CHECK(refused([](auto& p) { p[1].city = 3; }));
    CHECK(refused([](auto& p) { p[1].actions[2][0].tons = 101; }));
    CHECK(refused([](auto& p) { p[1].actions[2][0].ware = 0; }));
    CHECK(refused([](auto& p) { p[1].actions[0] = {{1, 5}}; }));  // a ware once per stop
    CHECK(refused([](auto& p) { p[1].actions[2].assign(5, {1, 1}); }));
    CHECK(refused([](auto& p) { for (auto& stop : p) stop.actions = {}; }));
    economy.economy_rules = EconomyRules::TradeContinuity;
    CHECK(refused([](auto&) {}));
    economy.economy_rules = EconomyRules::TradePlans;
    cities[1].player = 9;
    CHECK(start_trade_plan(world, lookup, 0, plan) == TradeRouteResult::MissingWarehouse);
    cities[1].player = 0;

    CHECK(start_trade_plan(world, lookup, 0, plan) == TradeRouteResult::Started);
    CHECK(start_trade_plan(world, lookup, 0, plan) == TradeRouteResult::InvalidOrder);
    const auto run = [&]() -> const TradePlanRun& { return *ships[0].trade->plan; };
    CHECK(run().legs.size() == 3 && run().berths.size() == 3 && run().legs[2].back() == run().berths[0]);
    const auto arrive = [&](int stop) {  // steps until the ship has served `stop`
        for (int i = 0; i < 200; ++i) {
            const int before = run().next;
            step(economy, world, lookup);
            if (before == stop && run().next != stop) return true;
        }
        return false;
    };
    CHECK(arrive(0));
    CHECK((cities[0].stock == std::vector<int>{0, 70, 80, 0}) && ships[0].trade->last_loaded == 50);
    CHECK(run().failures[0] == (std::array{0, 0, 1, 0}) && ships[0].trade->failed_pickups == 1);
    CHECK(ship_trade_status(world, lookup, 0)->phase == ShipTradePhase::ToStop && !ship_trade_status(world, lookup, 0)->attention);
    CHECK(arrive(1));
    CHECK(cities[1].stock[1] == 30 && ships[0].cargo.size() == 1 && ships[0].cargo[0].ware == 2);
    CHECK(arrive(2));
    CHECK(cities[2].stock[2] == 20 && cities[2].stock[3] == 20);
    CHECK(ships[0].cargo.size() == 1 && ships[0].cargo[0].ware == 3 && ships[0].cargo[0].tons == 40);
    CHECK(arrive(0));
    CHECK(cities[0].stock[3] == 40 && cities[0].stock[1] == 40 && cities[0].stock[2] == 60);
    CHECK(run().failures[0] == (std::array{0, 0, 0, 0}) && ships[0].trade->failed_pickups == 0);

    // Pause and resume keep the leg and the cargo.
    const auto leg = ships[0].route;
    CHECK(pause_trade_route(world, 0));
    for (int i = 0; i < 100 && !ships[0].trade->paused; ++i) step(economy, world, lookup);
    CHECK(ships[0].trade->paused && run().next == 1 && ship_trade_status(world, lookup, 0)->phase == ShipTradePhase::Paused);
    CHECK(resume_trade_route(world, 0) && ships[0].route == leg);
    CHECK(arrive(1) && cities[1].stock[1] == 60);

    // Paused at a berth, the cargo is free for manual transfers: a plan reserves none.
    for (int i = 0; i < 200 && ships[0].route.size() != 1; ++i) step(economy, world, lookup);
    CHECK(pause_trade_route(world, 0));
    for (int i = 0; i < 100 && !ships[0].trade->paused; ++i) step(economy, world, lookup);
    const int berth = docked_city(world, lookup, 0);
    CHECK(berth >= 0 && !ships[0].cargo.empty());
    const int carried = ships[0].cargo[0].ware;
    CHECK(unload(world, lookup, 0, carried, 5) == 5 && load(world, lookup, 0, carried, 5) == 5);
    CHECK(resume_trade_route(world, 0) && arrive(run().next));

    // A lost warehouse: its actions are skipped, the others go on; one warning per action.
    const auto dock = islands[1].buildings;
    islands[1].buildings.clear();
    CHECK(ship_trade_status(world, lookup, 0)->missing_berths == 1 && ship_trade_status(world, lookup, 0)->attention);
    int warnings = 0;
    cities[0].stock[1] = 1000; cities[0].stock[2] = 1000; cities[2].stock[3] = 1000;
    for (int i = 0; i < 2000 && run().failures[1][2] < 4; ++i) warnings += step(economy, world, lookup).trade_route_warnings;
    CHECK(run().failures[1][2] == 4 && cities[1].stock[1] == 60);
    CHECK(ships[0].trade->warnings == warnings && warnings >= 1);
    islands[1].buildings = dock;
    CHECK(arrive(1) && run().failures[1][2] == 0 && cities[1].stock[1] > 60);
    CHECK(players[0].money == 5000);
    CHECK(order_sail(world, 0, 90.5f, 40.5f) && !ships[0].trade);

    // The journal, and the same course when replayed.
    const Action begin{.kind = Action::Kind::StartTradePlan, .plan = plan};
    const std::vector<Action> history{begin, Action{.kind = Action::Kind::Wait, .seconds = 70},
        Action{.kind = Action::Kind::PauseTradeRoute}, Action{.kind = Action::Kind::Wait, .seconds = 40},
        Action{.kind = Action::Kind::ResumeTradeRoute}, Action{.kind = Action::Kind::Wait, .seconds = 90}};
    const auto text = format_savegame("plans.sze", history, EconomyRules::TradePlans);
    CHECK(text.find("\nship_plan 0 3  0 3 0 1 30 0 2 20 2 3 50  1 1 2 1 50  2 2 1 3 40 3 2 50\n") != std::string::npos);
    std::string scenario; EconomyRules parsed;
    const auto restored = parse_savegame(text, scenario, &parsed);
    CHECK(restored == history && parsed == EconomyRules::TradePlans);
    std::vector<Unit> first_ships;
    std::vector<City> first_cities;
    for (int round = 0; round < 2; ++round) {
        ships = initial_ships; cities = initial_cities; economy = {}; economy.economy_rules = parsed;
        CHECK(replay(world, lookup, {1302}, round ? restored : history, &economy) == history.size());
        if (round == 0) { first_ships = ships; first_cities = cities; continue; }
        CHECK(ships[0].x == first_ships[0].x && ships[0].y == first_ships[0].y && ships[0].route == first_ships[0].route);
        CHECK(run().next == first_ships[0].trade->plan->next && run().failures == first_ships[0].trade->plan->failures);
        for (std::size_t c = 0; c < 3; ++c) CHECK(cities[c].stock == first_cities[c].stock);
    }
    const auto rejects = [&](const std::string& body) {
        return throws<FormatError>([&] { parse_savegame("a1503-save " + body + "\n", scenario); });
    };
    CHECK(rejects("24\nscenario a\nship_plan 0 2 0 1 0 1 5 1 0"));
    CHECK(!rejects("25\nscenario a\nship_plan 0 2 0 1 0 1 5 1 0"));
    CHECK(rejects("25\nscenario a\nship_plan 0 1 0 0"));
    CHECK(rejects("25\nscenario a\nship_plan 0 2 0 1 0 1 5 1"));
    CHECK(rejects("25\nscenario a\nship_plan 0 2 0 1 4 1 5 1 0"));
    CHECK(rejects("25\nscenario a\nship_plan 0 2 0 1 0 1 0 1 0"));
    CHECK(rejects("25\nscenario a\nship_plan 0 2 0 1 0 1 5 1 0 7"));
    CHECK(rejects("28\nscenario a"));
}

void test_ship_speeds() {
    std::vector<Island> islands;
    std::vector<City> cities;
    std::vector<Player> players(1); players[0].kind = 8;
    std::vector<Unit> ships(1);
    ships[0].x = 2.5f; ships[0].y = 5.5f; ships[0].holds = 2; ships[0].speed = 4.0f / 3;
    const std::vector<std::string> wares{"UNUSED", "HOLZ"};
    const ObjectLookup lookup = [](std::uint16_t) -> const AnlageInfo* { return nullptr; };
    Economy economy; economy.economy_rules = EconomyRules::TradePlans;
    World world{islands, cities, players, wares, nullptr, &ships, nullptr, nullptr, &economy, 256, 64};
    const auto near = [](float a, float b) { return std::abs(a - b) < 1e-4f; };
    auto& ship = ships[0];
    const auto initial = ship;
    // Until rules 25 neither type nor cargo counts, with or without an economy.
    ship.cargo = {{1, 50}, {1, 50}};
    CHECK(ship_speed(world, ship) == kShipSpeed);
    world.economy = nullptr;
    CHECK(ship_speed(world, ship) == kShipSpeed);
    world.economy = &economy;
    economy.economy_rules = EconomyRules::ShipSpeeds;
    CHECK(near(ship_speed(world, ship), 2 * 4.0f / 3 * 2 / 3));
    ship.cargo = {{1, 50}};
    CHECK(near(cargo_speed_factor(ship), 5.0f / 6));
    ship.cargo = {{1, 500}};
    CHECK(near(cargo_speed_factor(ship), 2.0f / 3));
    ship.cargo.clear();
    CHECK(cargo_speed_factor(ship) == 1 && near(ship_speed(world, ship), 8.0f / 3));
    ship.speed = 0;
    CHECK(ship_speed(world, ship) == kShipSpeed);
    ship.holds = 0;
    CHECK(cargo_speed_factor(ship) == 1);

    // The ETA is the time the ship takes, for any cargo.
    for (const int tons : {0, 20, 50, 100}) {
        ship = initial;
        for (int left = tons; left > 0; left -= 50) ship.cargo.push_back({1, std::min(left, 50)});
        CHECK(order_sail(world, 0, 150.5f, 40.5f));
        const int eta = ship_travel_seconds(ship, ship_speed(world, ship));
        int seconds = 0;
        while (!ship.route.empty() && seconds < 1000) { step(economy, world, lookup); ++seconds; }
        CHECK(std::abs(seconds - eta) <= 1);
    }

    // Journals of rules 25 run as before: the type and the cargo change nothing. Rules 26 differ.
    const std::vector<Action> history{Action{.kind = Action::Kind::Sail, .x = 150, .y = 40, .unit = 0},
                                      Action{.kind = Action::Kind::Wait, .seconds = 30}};
    const auto run = [&](EconomyRules rules, float speed, int tons) {
        std::string scenario;
        Economy fresh;
        const auto actions = parse_savegame(format_savegame("sea.sze", history, rules), scenario, &fresh.economy_rules);
        ship = initial;
        ship.speed = speed;
        if (tons) ship.cargo = {{1, tons}};
        CHECK(replay(world, lookup, {}, actions, &fresh) == history.size());
        return std::hypot(ship.x - initial.x, ship.y - initial.y);
    };
    const float old = run(EconomyRules::TradePlans, 0, 0);
    CHECK(std::abs(old - 60) < 0.01f);
    CHECK(run(EconomyRules::TradePlans, 4.0f / 3, 50) == old && run(EconomyRules::TradeContinuity, 0.8f, 50) == old);
    CHECK(run(EconomyRules::ShipSpeeds, 4.0f / 3, 0) > old + 15);
    CHECK(run(EconomyRules::ShipSpeeds, 1, 50) < old - 9);
}

void test_shipyards() {
    // An island of 20x20 fields: land, with the sea from x = 14 and a pond around (3, 3).
    std::vector<Island> islands(1);
    auto& island = islands[0];
    island.x = 10; island.y = 10; island.width = island.height = 20;
    island.heights.assign(400, 48);
    for (std::size_t y = 0; y < 20; ++y) for (std::size_t x = 14; x < 20; ++x) island.heights[y*20 + x] = 0;
    island.heights[3*20 + 7] = 0;
    island.buildings = {{kSmallShipyard, 0, 0, 48, 8, 4}, {kLargeShipyard, 0, 0, 48, 8, 10}};
    AnlageInfo small; small.id = kSmallShipyard; small.kind = "WERFT"; small.size_x = small.size_y = 5;
    AnlageInfo large = small; large.id = kLargeShipyard; large.size_x = large.size_y = 4;
    const ObjectLookup lookup = [&](std::uint16_t id) -> const AnlageInfo* {
        return id == small.id ? &small : id == large.id ? &large : nullptr;
    };
    std::vector<City> cities(1);
    cities[0].island = 0; cities[0].territory = {{0, 0, ~0ull}, {8, 0, ~0ull}, {0, 8, ~0ull}, {8, 8, ~0ull}};
    cities[0].stock = {0, 100, 100, 100};
    std::vector<Player> players(1); players[0].kind = 8; players[0].money = 5000;
    const std::vector<std::string> wares{"UNUSED", "HOLZ", "STOFFE", "SEILE"};
    const std::vector<ShipType> types{
        {101, 1, 4, 1000, 60, 1, true, {{"HOLZ", 10}, {"SEILE", 5}}, ""},
        {102, 1.5f, 6, 2000, 120, 2, true, {{"STOFFE", 10}}, "MITTLERES_HANDEL"},
        {103, 1, 8, 3000, 0, 3, true, {{"NONE", 0}}, "GROSSES_HANDEL"},
        {104, 1, 2, 1000, 0, 1, false, {}, ""}};
    const std::vector<std::string> names{"Alma", "Bo # ra", "Cyma"};
    std::vector<Unit> ships(1);
    ships[0].x = 2.5f; ships[0].y = 2.5f; ships[0].holds = 2; ships[0].name = "Alma"; ships[0].figure = 999;
    ships[0].cargo = {{1, 50}, {2, 10}};
    Economy economy; economy.economy_rules = EconomyRules::Shipyards;
    World world{islands, cities, players, wares, nullptr, &ships, nullptr, nullptr, &economy, 64, 64, &types, &names};
    const auto start_cities = cities; const auto start_players = players; const auto start_ships = ships; const auto start_islands = islands;
    const auto state = [&](int x, int y, std::uint32_t figure) { return check_ship_order(economy, world, lookup, 0, x, y, figure).state; };

    // Which yard builds what, and what is missing.
    CHECK(shipyard_types(world, kSmallShipyard).size() == 1 && shipyard_types(world, kLargeShipyard).size() == 3);
    CHECK(shipyard_types(world, 7).empty());
    CHECK(state(8, 4, 101) == ShipOrderState::Ready && state(8, 4, 102) == ShipOrderState::WrongShipyard);
    CHECK(state(8, 10, 102) == ShipOrderState::NeedsResearch && state(8, 10, 104) == ShipOrderState::WrongShipyard);
    CHECK(state(8, 10, 5) == ShipOrderState::NotAvailable && state(0, 0, 101) == ShipOrderState::NoShipyard);
    economy.economy_rules = EconomyRules::ShipSpeeds;
    CHECK(state(8, 4, 101) == ShipOrderState::NotAvailable && !research_available(EconomyRules::ShipSpeeds, ResearchTopic::MediumTrader));
    economy.economy_rules = EconomyRules::Shipyards;
    economy.research(ResearchTopic::MediumTrader).complete = true;
    CHECK(state(8, 10, 102) == ShipOrderState::Ready && state(8, 10, 103) == ShipOrderState::NeedsResearch);
    players[0].money = 900; cities[0].stock[3] = 1;
    CHECK(check_ship_order(economy, world, lookup, 0, 8, 4, 101).missing == "100 gold, 4 SEILE");
    CHECK(!order_ship(economy, world, lookup, 0, 8, 4, 101) && players[0].money == 900);
    players = start_players; cities = start_cities;

    // Paid at once, given back when cancelled, one order a yard.
    CHECK(order_ship(economy, world, lookup, 0, 8, 4, 101));
    CHECK(players[0].money == 4000 && cities[0].stock == std::vector<int>({0, 90, 100, 95}));
    CHECK(state(8, 4, 101) == ShipOrderState::Busy && state(8, 10, 101) == ShipOrderState::Ready);
    CHECK(cancel_ship(economy, world, lookup, 0, 8, 4) && !cancel_ship(economy, world, lookup, 0, 8, 4));
    CHECK(players[0].money == 5000 && cities[0].stock == start_cities[0].stock);

    // Launched after the build time on the sea, not on the pond next to the yard.
    CHECK(order_ship(economy, world, lookup, 0, 8, 4, 101));
    const int seconds = ship_build_seconds(types[0]);
    CHECK(seconds == 80);
    for (int s = 1; s < seconds; ++s) CHECK(step(economy, world, lookup).launched == 0);
    CHECK(step(economy, world, lookup).launched == 1 && ships.size() == 2 && economy.ship_orders.empty());
    CHECK(is_water(world, static_cast<int>(ships[1].x), static_cast<int>(ships[1].y)) && (ships[1].x != 17.5f || ships[1].y != 13.5f));
    CHECK(std::abs(distance_to(world, ships[1], 0, {8, 4, 5, 5}) - kLaunchClearance) < 1);
    CHECK(ships[1].name == "Bo  ra" && ships[1].holds == 4 && ships[1].speed == 1 && ships[1].figure == 101);
    CHECK(order_sail(world, 1, 60.5f, 60.5f));
    ships[1].route.clear();

    // Its upkeep per minute; none before rules 27.
    CHECK(ship_upkeep(world) == 60);
    CHECK(step(economy, world, lookup).upkeep_per_minute == 60);
    economy.economy_rules = EconomyRules::ShipSpeeds;
    CHECK(step(economy, world, lookup).upkeep_per_minute == 0);
    economy.economy_rules = EconomyRules::Shipyards;

    // A second ship takes another field. Without water at hand the finished ship waits.
    CHECK(order_ship(economy, world, lookup, 0, 8, 4, 101));
    world.width = world.height = 1;  // no water anywhere
    for (int s = 0; s < seconds + 5; ++s) CHECK(step(economy, world, lookup).launched == 0);
    CHECK(economy.ship_orders.size() == 1 && economy.ship_orders.begin()->second.seconds_left == 0);
    world.width = world.height = 64;
    CHECK(step(economy, world, lookup).launched == 1 && ships[2].name == "Cyma");
    CHECK(std::pair(ships[2].x, ships[2].y) != std::pair(ships[1].x, ships[1].y));

    // Nor does it lie under the part of the shipyard that stands in the water.
    std::ranges::find(islands[0].buildings, kLargeShipyard, &IslandObject::id)->x = 12;
    CHECK(order_ship(economy, world, lookup, 0, 12, 10, 101));
    for (int s = 0; s < seconds; ++s) step(economy, world, lookup);
    CHECK(ships.size() == 4 && (ships[3].x > 26 || ships[3].y < 20 || ships[3].y > 24));
    ships.pop_back();
    std::ranges::find(islands[0].buildings, kLargeShipyard, &IslandObject::id)->x = 8;

    // A material of no tons needs no ware.
    players[0].money = 5000; economy.research(ResearchTopic::LargeTrader).complete = true;
    CHECK(order_ship(economy, world, lookup, 0, 8, 10, 103) && cancel_ship(economy, world, lookup, 0, 8, 10) && players[0].money == 5000);

    // A shipyard that is gone loses its order; the other one works on.
    players[0].money = 5000;
    CHECK(order_ship(economy, world, lookup, 0, 8, 4, 101) && order_ship(economy, world, lookup, 0, 8, 10, 101));
    std::erase_if(islands[0].buildings, [](const IslandObject& b) { return b.id == kSmallShipyard; });
    step(economy, world, lookup);
    CHECK(economy.ship_orders.size() == 1 && economy.ship_orders.contains({0, 8, 10}));
    CHECK(!cancel_ship(economy, world, lookup, 0, 8, 4));

    // Cargo overboard and names, only for the player's own ships.
    CHECK(jettison(world, 0) == 60 && ships[0].cargo.empty() && jettison(world, 0) == 0 && jettison(world, 99) == 0);
    ships[0].cargo = {{1, 5}}; ships[0].trade.emplace();
    CHECK(jettison(world, 0) == 0 && ships[0].cargo.size() == 1);
    ships[0].trade.reset(); ships[0].player = 1;
    CHECK(jettison(world, 0) == 0 && !rename_ship(world, 0, "Nie"));
    ships[0].player = 0;
    CHECK(clean_ship_name("  a\tb#c\n ") == "abc" && clean_ship_name(" # ").empty());
    CHECK(clean_ship_name("a" + std::string(46, 'b') + "\xc5\xbb").size() == 47);
    CHECK(rename_ship(world, 0, " \xc5\xbb\xc3\xb3\xc5\x82w II ") && ships[0].name == "\xc5\xbb\xc3\xb3\xc5\x82w II");
    CHECK(!rename_ship(world, 0, "  ") && !rename_ship(world, 0, ships[0].name));

    // The journal: a built ship keeps its place, so that later actions find it.
    const std::vector<Action> history{
        Action{.kind = Action::Kind::BuildShip, .island = 0, .x = 8, .y = 4, .figure = 101},
        Action{.kind = Action::Kind::CancelShip, .island = 0, .x = 8, .y = 4},
        Action{.kind = Action::Kind::BuildShip, .island = 0, .x = 8, .y = 4, .figure = 101},
        Action{.kind = Action::Kind::Wait, .seconds = 80},
        Action{.kind = Action::Kind::RenameShip, .unit = 1, .name = "\xc5\xbb\xc3\xb3\xc5\x82w II"},
        Action{.kind = Action::Kind::Jettison, .unit = 0},
        Action{.kind = Action::Kind::Sail, .x = 50, .y = 50, .unit = 1},
        Action{.kind = Action::Kind::Wait, .seconds = 7}};
    std::string scenario; EconomyRules parsed;
    const auto text = format_savegame("yard.sze", history, EconomyRules::Shipyards);
    const auto restored = parse_savegame(text, scenario, &parsed);
    CHECK(restored == history && parsed == EconomyRules::Shipyards);
    std::vector<Unit> first;
    for (int round = 0; round < 2; ++round) {
        islands = start_islands; cities = start_cities; players = start_players; ships = start_ships;
        economy = {}; economy.economy_rules = parsed;
        CHECK(replay(world, lookup, {}, round ? restored : history, &economy) == history.size());
        CHECK(ships.size() == 2 && ships[1].name == "\xc5\xbb\xc3\xb3\xc5\x82w II" && ships[0].cargo.empty() && !ships[1].route.empty());
        if (round == 0) first = ships;
        else CHECK(ships[1].x == first[1].x && ships[1].y == first[1].y && ships[1].route == first[1].route);
    }
    auto unknown = history;
    unknown[2].figure = 77;
    CHECK(throws<FormatError>([&] { replay(world, lookup, {}, unknown, &economy); }));
    world.ship_types = nullptr;
    CHECK(throws<FormatError>([&] { replay(world, lookup, {}, history, &economy); }));
    const auto rejects = [&](const std::string& body) {
        return throws<FormatError>([&] { parse_savegame("a1503-save " + body + "\n", scenario); });
    };
    for (const std::string line : {"build_ship 0 8 4 101", "cancel_ship 0 8 4", "jettison 0", "rename_ship 0 Alma",
                                   "research_medium_trader 0", "research_large_trader 0"}) {
        CHECK(rejects("26\nscenario a\n" + line));
        CHECK(!rejects("27\nscenario a\n" + line));
    }
    CHECK(!rejects("27\nscenario a\nrename_ship 0 Alma # note"));
    CHECK(rejects("27\nscenario a\nrename_ship 0 # note") && rejects("27\nscenario a\nrename_ship 0"));
    CHECK(rejects("27\nscenario a\nbuild_ship 0 8 4 0") && rejects("27\nscenario a\nbuild_ship 0 8 4 101 5") && rejects("27\nscenario a\njettison -1"));
}

void test_ship_route_continuity() {
    std::vector<Island> islands(2);
    std::vector<City> cities(2);
    for (int i = 0; i < 2; ++i) {
        auto& island = islands[static_cast<std::size_t>(i)];
        island.x = 12 + 24*i; island.y = 10;
        island.width = island.height = 12; island.heights.assign(144, 48);
        island.buildings = {{1302, 0, 0, 48, 0, 4}};
        auto& city = cities[static_cast<std::size_t>(i)];
        city.island = i; city.territory = {{0, 4, ~0ull}}; city.stock = {0, 0, 0};
    }
    std::vector<Player> players(1); players[0].kind = 8; players[0].money = 5000;
    std::vector<Unit> ships(1); ships[0].x = 7.5f; ships[0].y = 15.5f; ships[0].holds = 2;
    ships[0].cargo = {{2, 50}};
    const std::vector<std::string> wares{"UNUSED", "HOLZ", "WERKZEUG"};
    const AnlageInfo warehouse{.id = 1302, .kind = "KONTOR", .size_x = 4, .size_y = 4};
    const ObjectLookup lookup = [&](std::uint16_t id) { return id == warehouse.id ? &warehouse : nullptr; };
    Economy economy; economy.economy_rules = EconomyRules::CropSuitability;
    World world{islands, cities, players, wares, nullptr, &ships, nullptr, nullptr, &economy, 64, 64};
    const ShipTradeOrder order{0, 1, 1, 20};
    const auto initial_ships = ships;
    const auto initial_cities = cities;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    step(economy, world, lookup);
    CHECK(ships[0].route.empty() && ships[0].trade->failed_pickups == 0);
    CHECK(!pause_trade_route(world, 0) && !resume_trade_route(world, 0));
    const auto legacy_position = Waypoint{ships[0].x, ships[0].y};
    for (int i = 0; i < 100; ++i) step(economy, world, lookup);
    CHECK((Waypoint{ships[0].x, ships[0].y} == legacy_position && ships[0].route.empty()));
    ships = initial_ships; economy = {}; economy.economy_rules = EconomyRules::TradeContinuity;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    auto report = step(economy, world, lookup);
    CHECK(report.trade_departed && !ships[0].route.empty() && ships[0].trade->failed_pickups == 1);
    CHECK(ship_trade_status(world, lookup, 0)->phase == ShipTradePhase::EmptyToDestination);
    CHECK(!ship_trade_status(world, lookup, 0)->attention);
    CHECK(ships[0].trade->in_transit == 0 && ships[0].cargo.size() == 1 && ships[0].cargo[0].tons == 50);
    int warnings = 0, seconds = 0;
    while (ships[0].trade->failed_pickups < 3 && seconds++ < 500) warnings += step(economy, world, lookup).trade_route_warnings;
    CHECK(ships[0].trade->failed_pickups == 3 && warnings == 1);
    CHECK(ship_trade_status(world, lookup, 0)->attention);
    while (ships[0].trade->failed_pickups < 4 && seconds++ < 500) warnings += step(economy, world, lookup).trade_route_warnings;
    CHECK(ships[0].trade->failed_pickups == 4 && warnings == 1);
    CHECK(cities[0].stock[1] == 0 && cities[1].stock[1] == 0 && ships[0].cargo[0].tons == 50);
    const auto source_dock = islands[0].buildings;
    islands[0].buildings.clear();
    for (int i = 0; i < 100 && !ships[0].route.empty(); ++i) step(economy, world, lookup);
    CHECK(ships[0].route.empty() && ships[0].trade->blocked && ships[0].trade->failed_pickups == 4);
    for (int i = 0; i < 5; ++i) CHECK(step(economy, world, lookup).trade_route_warnings == 0);
    CHECK(ships[0].trade->failed_pickups == 4); // A missing berth is not a new attempted pickup every second.
    islands[0].buildings = source_dock;
    cities[0].stock[1] = 17;
    while (ships[0].trade->in_transit == 0 && seconds++ < 700) step(economy, world, lookup);
    CHECK(ships[0].trade->in_transit == 17 && ships[0].trade->last_loaded == 17);
    CHECK(ships[0].trade->failed_pickups == 0 && !ship_trade_status(world, lookup, 0)->attention);
    CHECK(cities[0].stock[1] == 0 && ships[0].cargo.size() == 2 && ships[0].cargo[0].ware == 2);
    CHECK(unload(world, lookup, 0, 1, 50) == 0); // Assigned cargo remains protected.
    const auto saved_route = ships[0].route;
    const auto first = saved_route.front();
    CHECK(pause_trade_route(world, 0));
    CHECK(ships[0].trade->pause_requested && !ships[0].trade->paused && ships[0].route.size() == 1);
    CHECK(ships[0].trade->resume_route == saved_route);
    CHECK(ship_trade_status(world, lookup, 0)->phase == ShipTradePhase::Pausing);
    CHECK(ship_trade_status(world, lookup, 0)->seconds_left >= ship_travel_seconds(ships[0]));
    CHECK(!pause_trade_route(world, 0));
    CHECK(resume_trade_route(world, 0)); // Cancel an uncompleted pause request.
    CHECK(ships[0].route == saved_route && ships[0].trade->resume_route.empty());
    CHECK(!resume_trade_route(world, 0));
    CHECK(pause_trade_route(world, 0));
    for (int i = 0; i < 100 && !ships[0].trade->paused; ++i) step(economy, world, lookup);
    CHECK(ships[0].trade->paused && ships[0].route.empty());
    CHECK((Waypoint{ships[0].x, ships[0].y} == first));
    CHECK(ships[0].trade->in_transit == 17 && cities[1].stock[1] == 0);
    CHECK(ship_trade_status(world, lookup, 0)->phase == ShipTradePhase::Paused);
    CHECK(unload(world, lookup, 0, 1, 50) == 0 && load(world, lookup, 0, 1, 50) == 0);
    for (int i = 0; i < 20; ++i) step(economy, world, lookup);
    CHECK((ships[0].trade->in_transit == 17 && Waypoint{ships[0].x, ships[0].y} == first && cities[1].stock[1] == 0));
    CHECK(resume_trade_route(world, 0));
    CHECK(!ships[0].trade->paused && ships[0].route == saved_route);
    for (int i = 0; i < 100 && ships[0].trade->in_transit > 0; ++i) step(economy, world, lookup);
    CHECK(cities[1].stock[1] == 17 && ships[0].trade->last_unloaded == 17);
    CHECK(ships[0].cargo.size() == 1 && ships[0].cargo[0].ware == 2 && ships[0].cargo[0].tons == 50);
    CHECK(players[0].money == 5000);
    CHECK(pause_trade_route(world, 0));
    const auto kept = ships[0].cargo;
    CHECK(stop_trade_route(world, 0));
    CHECK(!ships[0].trade && ships[0].route.empty() && ships[0].cargo.size() == kept.size());
    CHECK(!pause_trade_route(world, 0) && !resume_trade_route(world, 0));
    CHECK(!pause_trade_route(world, -1) && !resume_trade_route(world, 1));
    ships = initial_ships;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    ships[0].player = 1;
    CHECK(!pause_trade_route(world, 0) && !resume_trade_route(world, 0));
    ships[0].player = 0;
    // A ship with every hold occupied by unrelated wares skips loading too.
    ships[0].cargo = {{2, 25}, {2, 25}}; cities[0].stock[1] = 20;
    step(economy, world, lookup);
    CHECK(ships[0].trade->failed_pickups == 1 && cities[0].stock[1] == 20 && !ships[0].route.empty());
    CHECK(pause_trade_route(world, 0));
    CHECK(order_sail(world, 0, 60.5f, 30.5f));
    CHECK(!ships[0].trade); // Manual orders cancel paused or pausing routes.
    ships = initial_ships; cities = initial_cities;
    CHECK(start_trade_route(world, lookup, 0, order) == TradeRouteResult::Started);
    ships[0].route.clear();
    CHECK(pause_trade_route(world, 0) && ships[0].trade->paused && !ships[0].trade->pause_requested);
    CHECK(resume_trade_route(world, 0));
    CHECK(service_trade_routes(world, lookup) && ships[0].trade->failed_pickups == 1);

    const Action begin{.kind = Action::Kind::StartTradeRoute, .trade = order};
    const Action wait{.kind = Action::Kind::Wait, .seconds = 2};
    const Action pause{.kind = Action::Kind::PauseTradeRoute};
    const Action resume{.kind = Action::Kind::ResumeTradeRoute};
    const Action stop{.kind = Action::Kind::StopTradeRoute};
    const std::vector<Action> history{begin, wait, pause, wait, resume, wait, stop};
    std::string scenario; EconomyRules parsed;
    const auto text = format_savegame("routes.sze", history, EconomyRules::TradeContinuity);
    CHECK(text.starts_with("a1503-save 24\n"));
    CHECK(text.find("pause_ship_trade 0\n") != std::string::npos && text.find("resume_ship_trade 0\n") != std::string::npos);
    CHECK(parse_savegame(text, scenario, &parsed) == history && parsed == EconomyRules::TradeContinuity);
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 23\nscenario routes.sze\npause_ship_trade 0\n", scenario); }));
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 23\nscenario routes.sze\nresume_ship_trade 0\n", scenario); }));
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 24\nscenario routes.sze\npause_ship_trade -1\n", scenario); }));
    CHECK(throws<FormatError>([&] { parse_savegame("a1503-save 24\nscenario routes.sze\nresume_ship_trade 0 extra\n", scenario); }));
    ships = initial_ships; cities = initial_cities;
    economy = {}; economy.economy_rules = parsed;
    CHECK(replay(world, lookup, {1302}, history, &economy) == history.size());
    const auto replay_ship = ships[0]; const auto replay_stock = cities[0].stock;
    ships = initial_ships; cities = initial_cities;
    economy = {}; economy.economy_rules = parsed;
    CHECK(replay(world, lookup, {1302}, history, &economy) == history.size());
    CHECK(ships[0].x == replay_ship.x && ships[0].y == replay_ship.y && ships[0].route == replay_ship.route && cities[0].stock == replay_stock);
    // Partial journals retain the paused route and reserved cargo, rather than deleting the order.
    ships = initial_ships; cities = initial_cities; cities[0].stock[1] = 20;
    economy = {}; economy.economy_rules = parsed;
    const std::vector<Action> partial{begin, wait, pause, Action{.kind=Action::Kind::Wait, .seconds=100}};
    CHECK(replay(world, lookup, {1302}, partial, &economy) == partial.size());
    CHECK(ships[0].trade && ships[0].trade->paused && ships[0].trade->in_transit == 20 && cities[1].stock[1] == 0);
    const auto paused_position = Waypoint{ships[0].x, ships[0].y};
    auto copy_ships = initial_ships; auto copy_cities = initial_cities; copy_cities[0].stock[1] = 20;
    World copy_world{islands, copy_cities, players, wares, nullptr, &copy_ships, nullptr, nullptr, nullptr, 64, 64};
    Economy copy; copy.economy_rules = parsed;
    const auto partial_text = format_savegame("routes.sze", partial, parsed);
    CHECK(replay(copy_world, lookup, {1302}, parse_savegame(partial_text, scenario), &copy) == partial.size());
    CHECK((Waypoint{copy_ships[0].x, copy_ships[0].y} == paused_position && copy_ships[0].trade->resume_route == ships[0].trade->resume_route));
    CHECK(copy_ships[0].trade->in_transit == 20 && copy_ships[0].cargo.size() == ships[0].cargo.size());
    CHECK(resume_trade_route(world, 0));
    for (int i = 0; i < 100 && ships[0].trade->in_transit > 0; ++i) step(economy, world, lookup);
    CHECK(cities[1].stock[1] == 20);
    ships = initial_ships; cities = initial_cities;
    economy = {}; economy.economy_rules = EconomyRules::TradeContinuity;
    const std::vector<Action> failures{begin, Action{.kind=Action::Kind::Wait, .seconds=500}, pause,
        Action{.kind=Action::Kind::Wait, .seconds=100}};
    CHECK(replay(world, lookup, {1302}, failures, &economy) == failures.size());
    CHECK(ships[0].trade->failed_pickups >= 3 && ships[0].trade->paused);
    const int missed = ships[0].trade->failed_pickups;
    const auto stopped = Waypoint{ships[0].x, ships[0].y};
    ships = initial_ships; cities = initial_cities;
    economy = {};
    const auto persisted = parse_savegame(format_savegame("routes.sze", failures, EconomyRules::TradeContinuity), scenario, &economy.economy_rules);
    CHECK(replay(world, lookup, {1302}, persisted, &economy) == failures.size());
    CHECK((ships[0].trade->paused && ships[0].trade->failed_pickups == missed && Waypoint{ships[0].x, ships[0].y} == stopped));
    CHECK(ship_trade_status(world, lookup, 0)->attention);
}

void test_original_delta(const fs::path& game) {
    // This island has one mountain feeder and two mouths. The lower mouth
    // meets the sea on a height-12 shelf, above the open-sea bed threshold.
    const auto island = load_island(game / "Scenes/Islands/Nord/N_256x256_0006_2B.scp");
    const int stride = island.width + 1;
    const auto at = [&](int x, int y) { return static_cast<std::size_t>(y * stride + x); };
    std::vector<float> bed(at(island.width, island.height) + 1);
    for (int y = 0; y <= island.height; ++y) {
        for (int x = 0; x <= island.width; ++x) bed[at(x, y)] = corner_height(island, x, y);
    }
    const auto water = river_surface(island, bed, coastal_corners(island.width, island.height, bed));
    CHECK(water.size() == bed.size());
    CHECK(water.at(at(145, 111)).flow_x > 0.5f); // mountain feeder, towards the fork
    CHECK(water.at(at(136, 35)).flow_y < -0.5f);  // upper branch, seaward
    CHECK(water.at(at(178, 90)).flow_x > 0.5f);  // lower branch, inland start
    CHECK(water.at(at(202, 88)).flow_x > 0.5f);  // lower branch, closer to the sea
    CHECK(bed.at(at(213, 86)) == 12 && water.at(at(213, 86)).distance == 0);
}

void test_original_data() {
    const char* env = std::getenv("A1503_DATA");
    if (!env || !*env) {
        std::cout << "original data: skipped (A1503_DATA not set)\n";
        return;
    }
    const fs::path game = env;
    CHECK(a1503::app::is_game_folder(game));
    test_original_delta(game);

    const auto startup = GfxFile::load(game / "ToolGfx" / "Startup.tex");
    CHECK(startup.find_by_size(800, 600).has_value());

    // Every texture of every .tex file decodes.
    std::size_t files = 0;
    std::size_t textures = 0;
    for (const char* sub : {"ToolGfx", "Textures"}) {
        for (const auto& entry : fs::directory_iterator(game / sub)) {
            if (entry.path().extension() != ".tex") continue;
            ++files;
            try {
                const auto gfx = GfxFile::load(entry.path());
                for (std::size_t i = 0; i < gfx.textures().size(); ++i, ++textures) gfx.decode_rgba(i);
            } catch (const std::exception& error) {
                ++g_failures;
                std::cerr << entry.path() << ": " << error.what() << "\n";
            }
        }
    }
    std::cout << "original data: " << files << " .tex files, " << textures << " textures decoded\n";
    CHECK(files > 0);

    const auto texts = TextFile::load(a1503::app::texts_file(game));
    CHECK(texts.section("STARTUP:SPLASH") != nullptr);

    // Every island loads, and the 6x6 cell grid with its rotations holds: neighbouring fields of the
    // same texture and rotation step through the texture as terrain.hpp describes.
    std::size_t islands = 0;
    std::size_t cells = 0;
    std::size_t invalid = 0;
    std::map<int, std::map<int, std::size_t>> right;  // rotation -> cell step -> count
    std::map<int, std::map<int, std::size_t>> down;
    for (const auto& entry : fs::recursive_directory_iterator(game / "Scenes")) {
        if (entry.path().extension() != ".scp") continue;
        try {
            const auto island = load_island(entry.path());
            ++islands;
            // The climate byte names the folder the island lies in.
            if (entry.path().parent_path().parent_path().filename() == "Islands") {
                CHECK(entry.path().parent_path().filename() == climate_name(island.climate));
            }
            for (int y = 0; y < island.height; ++y) {
                for (int x = 0; x < island.width; ++x) {
                    const auto g = island.gfx_at(x, y);
                    if ((g >> 8) == 0) continue;
                    ++cells;
                    if (!decode_gfx(g).valid) ++invalid;
                    const int rot = g & 3;
                    const int index = (g & 0xFF) >> 2;
                    auto step = [&](int nx, int ny, std::map<int, std::map<int, std::size_t>>& out) {
                        if (nx >= island.width || ny >= island.height) return;
                        const auto n = island.gfx_at(nx, ny);
                        if ((n >> 8) == (g >> 8) && (n & 3) == rot) ++out[rot][((n & 0xFF) >> 2) - index];
                    };
                    step(x + 1, y, right);
                    step(x, y + 1, down);
                }
            }
        } catch (const std::exception& error) {
            ++g_failures;
            std::cerr << entry.path() << ": " << error.what() << "\n";
        }
    }
    auto most_common = [](const std::map<int, std::size_t>& counts) {
        int best = 0;
        std::size_t best_count = 0;
        for (const auto& [value, count] : counts) {
            if (count > best_count) {
                best = value;
                best_count = count;
            }
        }
        return best;
    };
    std::cout << "original data: " << islands << " islands, " << cells << " terrain fields, " << invalid
              << " outside the 6x6 grid\n";
    CHECK(islands > 400);
    CHECK(invalid * 10000 < cells);
    CHECK(most_common(right[0]) == 8 && most_common(down[0]) == 1);
    CHECK(most_common(right[1]) == 1 && most_common(down[1]) == -8);
    CHECK(most_common(right[2]) == -8 && most_common(down[2]) == -1);
    CHECK(most_common(right[3]) == -1 && most_common(down[3]) == 8);

    // Anlagen.dat: the index loads, every sprite of zoom 2 decodes, every island object exists.
    const auto anlagen = AnlagenFile::open(game / "Anlagen.dat");
    const auto* house_access = anlagen.find(501);
    const auto* weaving_access = anlagen.find(1005);
    CHECK(house_access && house_access->entrances.size() == 2 && house_access->fire_positions.size() == 2);
    CHECK(weaving_access && weaving_access->entrances.size() == 2 && weaving_access->exits.size() == 3 &&
          std::ranges::find(weaving_access->exits, BuildingExit{2, 1, 1, 0}) != weaving_access->exits.end());

    std::size_t sprites = 0;
    std::size_t no_palette = 0;
    for (const auto& [id, object] : anlagen.objects()) {
        if (!anlagen.palettes().count(object.palette) && !object.sprites[0].empty()) ++no_palette;
        for (std::size_t i = 0; i < object.sprites[2].size(); ++i, ++sprites) {
            const auto image = anlagen.decode(object, 2, i);
            CHECK(image.width > 0 && image.height > 0);
        }
        // The three zoom levels have the same sprites.
        CHECK(object.sprites[0].size() == object.sprites[1].size() && object.sprites[1].size() == object.sprites[2].size());
    }
    std::size_t objects = 0;
    std::size_t unknown = 0;
    for (const auto& entry : fs::directory_iterator(game / "Scenes" / "Islands" / "Nord")) {
        if (entry.path().extension() != ".scp") continue;
        for (const auto& o : load_island(entry.path()).objects) {
            ++objects;
            if (!anlagen.find(o.id)) ++unknown;
        }
    }
    std::cout << "original data: " << anlagen.objects().size() << " objects in Anlagen.dat, " << sprites
              << " zoom-2 sprites decoded, " << no_palette << " objects without their palette; " << objects
              << " objects on the Nord islands, " << unknown << " unknown\n";
    CHECK(anlagen.objects().size() > 900 && unknown == 0);
    std::size_t without_kind = 0;
    for (const auto& [id, object] : anlagen.objects()) without_kind += object.kind.empty();
    CHECK(without_kind == 0 && anlagen.find(501)->kind == "PIONIER");

    // Building costs in HEAD: a pioneer house wood only, a paved road a brick, the cathedral marble.
    if (const auto* pioneer = anlagen.find(501); pioneer && anlagen.find(2500) && anlagen.find(1330)) {
        CHECK(pioneer->build_materials == (std::array<int, 4>{0, 3, 0, 0}) && pioneer->build_gold == 0);
        CHECK(anlagen.find(2500)->build_materials == (std::array<int, 4>{0, 0, 1, 0}) && anlagen.find(2500)->build_gold == 10);
        CHECK(anlagen.find(1330)->build_materials[3] == 30 && anlagen.find(1330)->build_gold == 12000);
    }
    // Data/BGruppen.dat: the five classes are the houses' kinds; every price names a ware.
    {
        const auto b = load_bgruppen(game / "Data" / "BGruppen.dat");
        // [BAUSTUFEN]: INFRA_EVER for everyone, INFRA_STUFE_2A at 25 settlers.
        CHECK(b.levels.count("INFRA_EVER") && b.levels.at("INFRA_EVER").inhabitants == 0);
        CHECK(b.levels.count("INFRA_STUFE_2A") && b.levels.at("INFRA_STUFE_2A").people == 1 && b.levels.at("INFRA_STUFE_2A").inhabitants == 25);
        CHECK(b.classes.size() == 5 && b.find_class("PIONIER") && b.find_class("PIONIER")->max_inhabitants == 8);
        std::size_t houses = 0;
        for (const auto& c : b.classes) {
            for (const auto& [id, object] : anlagen.objects()) houses += object.kind == c.name;
        }
        CHECK(houses >= 70 && b.prices.size() > 40);
        // Their tables are whole; every need is a priced ware or a building kind of Anlagen.dat.
        std::set<std::string> kinds;
        for (const auto& [id, object] : anlagen.objects()) kinds.insert(object.kind);
        std::size_t needs = 0;
        std::size_t unknown_needs = 0;
        for (const auto& c : b.classes) {
            CHECK(c.food_moods.size() == 21 && c.goods_moods.size() == 21 && c.building_moods.size() == 21 && c.growth.size() == 5);
            for (const auto& n : c.needs) {
                ++needs;
                const bool ware = b.prices.count(n.ware) > 0;
                const bool building = n.ware == "WIRTSHAUS" ? kinds.count("WIRT") : n.ware == "THEATER" ? kinds.count("BADEHAUS")
                                      : n.ware == "PARK"    ? kinds.count("PAVILLION")
                                                            : kinds.count(n.ware);
                if (!ware && !building) ++unknown_needs;
            }
        }
        CHECK(needs > 40 && unknown_needs == 0);
        // Menge is tons per 100 inhabitants a minute: a salt works (6 t/min) is said to supply 3000
        // pioneers needing 0.2, a tobacco factory (2 t/min) 500 settlers needing 0.4.
        const auto per_minute = [&](std::uint16_t id) { return 60.0 / anlagen.find(id)->production_seconds; };
        CHECK(std::abs(per_minute(1022) - 3000 * 0.2 / 100) < 0.01 && std::abs(per_minute(1008) - 500 * 0.4 / 100) < 0.01);
        CHECK(b.knowledge_caps.size() == 5 && b.knowledge_caps.at("INFRA_STUFE_3B") == 50);
        CHECK(b.retail_bonuses.at("GEWUERZE")[2] == 10 && b.retail_bonuses.at("NAHRUNG")[5] == 5);
        CHECK(b.retail_price_levels.size() == 11);
        CHECK(b.retail_price_levels.at("SCHMUCK") == (std::array<int, 3>{0, 10, 15}));
        CHECK(anlagen.find(1310)->secondary_ware == "SALZ" && anlagen.find(1314)->secondary_ware == "LEDER" &&
              anlagen.find(1315)->secondary_ware == "GEWUERZE" && anlagen.find(1318)->secondary_ware == "KLEIDUNG");
        std::cout << "original data: BGruppen.dat: " << b.classes.size() << " classes (" << houses << " house objects), "
                  << b.prices.size() << " ware prices\n";
    }

    // Graphic sets: every palette exists, animations have whole rotations, shadows come one per sprite
    // (but for two sets) and no row of a shadow is longer than its width.
    std::size_t sets = 0;
    std::size_t animated = 0;
    std::size_t overlays = 0;
    std::size_t shadow_sets = 0;
    std::size_t shadow_rows = 0;
    std::size_t bad_rows = 0;
    std::size_t odd_counts = 0;
    std::size_t odd_shadows = 0;
    for (const auto& [id, object] : anlagen.objects()) {
        for (const auto& set : object.sets) {
            ++sets;
            if (set.sprites[0].empty()) continue;
            CHECK(anlagen.palettes().count(set.palette) == 1);
            for (const auto& sprite : set.sprites[0]) CHECK(sprite.palette_slot == set.sprites[0].front().palette_slot);
            if (set.frames > 1 && set.sprites[0].size() % static_cast<std::size_t>(set.frames) != 0) ++odd_counts;
            if (set.animated()) ++animated;
            if (set.type == kSetOverlay) ++overlays;
            if (set.shadows[0].empty()) continue;
            ++shadow_sets;
            if (set.shadows[0].size() != set.sprites[0].size()) ++odd_shadows;
            CHECK(set.shadows[0].size() == set.shadows[1].size() && set.shadows[1].size() == set.shadows[2].size());
            for (const auto& sprite : set.shadows[2]) {
                CHECK(sprite.shadow);
                const auto data = anlagen.read_sprite(2, sprite);
                int x = 0;
                for (std::size_t at = 0; at < data.size() && data[at] != 0xFF;) {
                    if (data[at] == 0xFE) {
                        ++shadow_rows;
                        if (x > sprite.width) ++bad_rows;
                        x = 0;
                        ++at;
                        continue;
                    }
                    x += data[at] + (at + 1 < data.size() ? data[at + 1] : 0);
                    at += 2;
                }
            }
        }
    }
    std::cout << "original data: " << sets << " graphic sets, " << animated << " animated, " << overlays
              << " on top of their object, " << shadow_sets << " with shadows (" << shadow_rows << " zoom-2 rows, "
              << bad_rows << " longer than the width; " << odd_shadows << " sets with fewer shadows than sprites), " << odd_counts
              << " with a sprite count not a multiple of the frames\n";
    CHECK(sets == 1006 && animated > 100 && shadow_sets == 110 && bad_rows == 0 && odd_counts == 0 && odd_shadows == 2);
    // The windmill: its sails turn on top of its body; the smoke of a pioneer's house rises from its chimney.
    if (const auto* mill = anlagen.find(1002)) {
        CHECK(mill->sets.size() == 2 && mill->sets[0].type == kSetOverlay && mill->sets[0].animated());
        CHECK(mill->sets[0].frames == 16 && mill->sets[0].sprites[0].size() == 64 && mill->sets[1].type == kSetStill);
    }
    if (const auto* house = anlagen.find(505)) {
        CHECK(house->sets.size() == 2 && house->sets[1].frames == 30 && house->sets[1].frame_ms == 50);
        CHECK(std::abs(house->sets[1].offset_x - 0.35f) < 0.01f && std::abs(house->sets[1].offset_y + 1.3f) < 0.01f);
        CHECK(std::abs(house->sets[1].lift - 1.4f) < 0.01f && house->sets[0].palette != house->sets[1].palette);
    }

    // Every scenario loads; its islands lie inside the world and do not overlap.
    std::size_t scenarios = 0;
    std::size_t embedded = 0;
    std::size_t links = 0;
    std::size_t overlaps = 0;
    std::size_t scenario_objects_unknown = 0;
    std::size_t buildings = 0;
    std::size_t buildings_unknown = 0;
    std::size_t wooden_piers = 0;
    std::size_t stone_piers = 0;
    std::size_t players = 0;
    std::size_t coloured_players = 0;
    std::size_t cities = 0;
    std::size_t bad_cities = 0;
    std::size_t territory_overlaps = 0;
    std::size_t city_buildings = 0;
    std::size_t owned_buildings = 0;
    std::size_t flags = 0;
    std::size_t ownerless_flags = 0;
    std::size_t bad_ware_types = 0;
    std::size_t stocked_tons = 0;
    std::size_t wall_corners = 0;
    std::size_t odd_corners = 0;
    std::size_t city_list_buildings = 0;
    std::size_t listed_on_island = 0;
    std::size_t repeated_warehouses = 0;
    std::size_t buildings_with_crew = 0;
    std::size_t buildings_with_slice = 0;
    std::size_t crew_members = 0;
    std::size_t carried_members = 0;
    std::size_t trade_entries = 0;
    std::size_t sales = 0;
    std::size_t trade_parameters = 0;
    std::size_t trade_words_equal_to_stock = 0;
    std::set<std::uint16_t> crew_figures;
    std::map<std::pair<std::uint16_t, int>, std::array<float, 2>> slices_by_rotation;
    std::map<std::uint16_t, std::array<float, 2>> unturned_slices;
    std::vector<std::string> ware_types;
    const auto addon = AnlagenFile::open(game / "Anlagen.addon");
    std::vector<fs::path> roots = {game / "Scenes"};
    for (const auto& entry : fs::directory_iterator(game / "Languages")) {
        if (entry.is_directory() && fs::exists(entry.path() / "Scenes")) roots.push_back(entry.path() / "Scenes");
    }
    for (const auto& root : roots) {
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            if (entry.path().extension() != ".sze") continue;
            try {
                const auto scenario = load_scenario(entry.path());
                ++scenarios;
                embedded += scenario.islands.size();
                links += scenario.links.size();
                struct Rect { int x, y, w, h; };
                std::vector<Rect> rects;
                for (const auto& i : scenario.islands) {
                    rects.push_back({i.x, i.y, i.width, i.height});
                    for (const auto& o : i.objects) {
                        if (!anlagen.find(o.id)) ++scenario_objects_unknown;
                    }
                    // Buildings: the add-on's ones are only in Anlagen.addon.
                    for (const auto& b : i.buildings) {
                        ++buildings;
                        if (!anlagen.find(b.id) && !addon.find(b.id)) ++buildings_unknown;
                        if (b.id == 2529 || b.id == 2509) {
                            if (b.id == 2529) ++wooden_piers;
                            else ++stone_piers;
                            CHECK(b.height == 48);
                        }
                    }
                }
                for (const auto& l : scenario.links) rects.push_back({l.x, l.y, l.width, l.height});
                // Wall corners (2243) with walls on exactly two sides: rotation 0 has its arms at +x
                // and +y, and each step turns an arm (x, y) into (y, -x) - the world's orientation.
                for (const auto& island : scenario.islands) {
                    std::map<std::pair<int, int>, std::pair<std::uint16_t, int>> at;
                    for (const auto& b : island.buildings) at[{b.x, b.y}] = {b.id, b.rotation};
                    const auto is_wall = [&](int x, int y) {
                        const auto it = at.find({x, y});
                        if (it == at.end()) return false;
                        const auto* info = anlagen.find(it->second.first);
                        return info && (info->kind == "MAUER" || info->kind == "MAUERUP" || info->kind == "TOR" || info->kind == "WACHTURM");
                    };
                    for (const auto& [pos, what] : at) {
                        if (what.first != 2243) continue;
                        const auto [x, y] = pos;
                        const bool px = is_wall(x + 1, y), mx = is_wall(x - 1, y), py = is_wall(x, y + 1), my = is_wall(x, y - 1);
                        if (px + mx + py + my != 2 || px == mx || py == my) continue;
                        // Arms (ax, ay) for rotation 0 are (+1, +1); turn them back by the rotation.
                        int ax = px ? 1 : -1;
                        int ay = py ? 1 : -1;
                        for (int r = 0; r < what.second; ++r) {
                            const int t = ax;  // undo (x, y) -> (y, -x)
                            ax = -ay;
                            ay = t;
                        }
                        ++wall_corners;
                        if (ax != 1 || ay != 1) ++odd_corners;
                    }
                }
                // Players and cities: every city lies on an embedded island, has a name, a player
                // and a territory containing its centre; territories do not overlap; buildings and
                // flags lie inside them.
                players += scenario.players.size();
                if (scenario.ware_types.size() != 56) ++bad_ware_types;
                if (ware_types.empty()) ware_types = scenario.ware_types;
                if (scenario.ware_types != ware_types) ++bad_ware_types;
                for (const auto& p : scenario.players) {
                    if (p.colour >= 0) ++coloured_players;
                }
                std::map<int, std::map<std::pair<int, int>, std::size_t>> owned;  // island -> field -> city
                for (std::size_t ci = 0; ci < scenario.cities.size(); ++ci) {
                    const auto& city = scenario.cities[ci];
                    ++cities;
                    if (city.island < 0 || city.name.empty() || city.territory.empty() || !scenario.player(city.player)) {
                        ++bad_cities;
                        continue;
                    }
                    for (const auto& block : city.territory) {
                        for (int bit = 0; bit < 64; ++bit) {
                            if (!((block.mask >> bit) & 1)) continue;
                            const auto [it, added] = owned[city.island].try_emplace({block.x + bit % 8, block.y + bit / 8}, ci);
                            if (!added && it->second != ci) ++territory_overlaps;
                        }
                    }
                    const auto& island = scenario.islands[static_cast<std::size_t>(city.island)];
                    if (!city.owns(city.x - island.x, city.y - island.y)) ++bad_cities;
                    // Goods: a stock for every ware; trade only in wares that exist.
                    if (city.stock.size() != scenario.ware_types.size()) ++bad_cities;
                    for (const auto* list : {&city.sells, &city.buys}) {
                        for (const auto& trade : *list) {
                            ++trade_entries;
                            if (list == &city.sells) ++sales;
                            if (trade.ware >= scenario.ware_types.size() || scenario.ware_types[trade.ware] == "UNUSED" ||
                                trade.fourth_word != 0) {
                                ++bad_cities;
                            }
                            if ((trade.first_word || trade.third_word) && trade.ware < city.stock.size()) {
                                ++trade_parameters;
                                const int stock = city.stock[trade.ware];
                                if (trade.first_word == stock || trade.third_word == stock) ++trade_words_equal_to_stock;
                            }
                        }
                    }
                    for (const int t : city.stock) stocked_tons += static_cast<std::size_t>(t);
                    // Its buildings stand on the island; warehouse numbers are not repeated.
                    std::map<std::pair<int, int>, const IslandObject*> positions;
                    for (const auto& b : island.buildings) positions[{b.x, b.y}] = &b;
                    std::set<int> numbers;
                    for (const auto& b : city.buildings) {
                        ++city_list_buildings;
                        const auto placed = positions.find({b.x, b.y});
                        if (placed != positions.end()) ++listed_on_island;
                        if (b.warehouse && !numbers.insert(b.warehouse).second) ++repeated_warehouses;
                        if (!b.crew.empty()) ++buildings_with_crew;
                        if (b.crew.size() == 2) {
                            CHECK(b.crew[0].third_word == 0 && b.crew[1].third_word == 1);
                        }
                        crew_members += b.crew.size();
                        for (const auto& member : b.crew) {
                            crew_figures.insert(member.figure);
                            carried_members += member.crew.size();
                            for (const auto& carried : member.crew) {
                                crew_figures.insert(carried.figure);
                                CHECK(carried.third_word == 0);
                            }
                        }
                        if (b.slice) {
                            ++buildings_with_slice;
                            CHECK(std::isfinite((*b.slice)[0]) && std::isfinite((*b.slice)[1]));
                            CHECK(placed != positions.end());
                            if (placed == positions.end()) continue;
                            const auto& object = *placed->second;
                            const auto variant = slices_by_rotation.try_emplace({object.id, object.rotation}, *b.slice).first;
                            constexpr float tolerance = 0.0001f;
                            CHECK(std::abs(variant->second[0] - (*b.slice)[0]) < tolerance &&
                                  std::abs(variant->second[1] - (*b.slice)[1]) < tolerance);
                            const auto* info = anlagen.find(object.id);
                            // The Dogen palace follows the same transform about its unrotated
                            // footprint centre as the square buildings do.
                            if (info && (info->size_x == info->size_y || object.id == 3957)) {
                                float x = (*b.slice)[0] - static_cast<float>(info->size_x) / 2.0f;
                                float y = (*b.slice)[1] - static_cast<float>(info->size_y) / 2.0f;
                                for (int turn = 0; turn < object.rotation; ++turn) {
                                    const float previous_x = x;
                                    x = -y;
                                    y = previous_x;
                                }
                                const auto base = unturned_slices.try_emplace(object.id, std::array{x, y}).first;
                                CHECK(std::abs(base->second[0] - x) < tolerance && std::abs(base->second[1] - y) < tolerance);
                            }
                        }
                    }
                }
                for (const auto& [index, fields] : owned) {
                    const auto& island = scenario.islands[static_cast<std::size_t>(index)];
                    for (const auto& b : island.buildings) {
                        ++city_buildings;
                        if (fields.count({b.x, b.y})) ++owned_buildings;
                    }
                }
                for (std::size_t ii = 0; ii < scenario.islands.size(); ++ii) {
                    for (const auto& b : scenario.islands[ii].buildings) {
                        const AnlagenFile* file = anlagen.find(b.id) ? &anlagen : addon.find(b.id) ? &addon : nullptr;
                        if (!file) continue;
                        for (const auto& set : file->find(b.id)->sets) {
                            if (set.sprites[0].empty() || !is_player_palette(file->palette(set.palette))) continue;
                            ++flags;
                            if (scenario.owner(static_cast<int>(ii), b.x, b.y) < 0) ++ownerless_flags;
                        }
                    }
                }
                for (std::size_t a = 0; a < rects.size(); ++a) {
                    for (std::size_t b = a + 1; b < rects.size(); ++b) {
                        const auto& p = rects[a];
                        const auto& q = rects[b];
                        if (p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h) ++overlaps;
                    }
                }
            } catch (const std::exception& error) {
                ++g_failures;
                std::cerr << entry.path() << ": " << error.what() << "\n";
            }
        }
    }
    std::cout << "original data: " << scenarios << " scenarios, " << embedded << " embedded islands, " << links
              << " island links, " << overlaps << " overlaps, " << scenario_objects_unknown << " unknown objects, "
              << buildings << " buildings (" << buildings_unknown << " unknown)\n";
    std::cout << "original data: " << players << " players (" << coloured_players << " with a colour), " << cities
              << " cities (" << bad_cities << " bad), " << territory_overlaps << " overlapping territory fields; "
              << owned_buildings << " of " << city_buildings << " buildings on islands with cities in a territory; "
              << flags << " flags, " << ownerless_flags << " outside every territory\n";
    CHECK(players > 300 && cities > 250 && bad_cities == 0 && territory_overlaps == 0);
    std::cout << "original data: " << wall_corners << " wall corners, " << odd_corners << " against the world's orientation\n";
    CHECK(wall_corners > 400 && odd_corners == 0);
    CHECK(owned_buildings * 100 >= city_buildings * 99 && flags > 100 && ownerless_flags * 50 <= flags);
    // The wares: the same 56 in every scenario; Texte.dat names each that is not UNUSED, in order.
    std::size_t used = 0;
    for (const auto& w : ware_types) used += w != "UNUSED";
    std::size_t translated = 0;
    for (const char* section : {"WARE_ROHSTOFF", "WARE_BEDARF", "WARE_BAUMAT", "WARE_WAFFEN"}) {
        if (const auto* lines = texts.section(section)) translated += lines->size();
    }
    const auto names = ware_display_names(ware_types, texts);
    std::cout << "original data: " << ware_types.size() << " wares (" << used << " used, " << translated
              << " names in Texte.dat; ware 1 is \"" << (names.size() > 1 ? names[1] : "") << "\"), " << stocked_tons
              << " tons in the cities' stocks\n";
    CHECK(bad_ware_types == 0 && ware_types.size() == 56 && used == translated && stocked_tons > 10000);
    // Quarries extract natural material; the finishing workshops consume a distinct ware.
    {
        const auto ware_index = [&](std::string_view name) {
            const auto found = std::ranges::find(ware_types, name);
            return found == ware_types.end() ? -1 : static_cast<int>(found - ware_types.begin());
        };
        for (const int id : {1201, 1208, 1218, 1220, 1203, 1205, 1206, 1210, 1212, 1214, 1216, 1217}) {
            const auto* object = anlagen.find(static_cast<std::uint16_t>(id));
            CHECK(object != nullptr);
            if (!object) continue;
            const auto lines = production_lines(*object, ware_types, EconomyRules::CropSuitability);
            CHECK(lines[0].product >= 0 && lines[0].input == -1);
        }
        for (const auto& [id, input, output] : {
                 std::tuple<int, std::string_view, std::string_view>{803, "MAMORSTEIN", "MAMOR"},
                 {804, "STEINE", "ZIEGEL"}}) {
            const auto* object = anlagen.find(static_cast<std::uint16_t>(id));
            CHECK(object != nullptr);
            if (!object) continue;
            const auto line = production_lines(*object, ware_types, EconomyRules::CropSuitability)[0];
            CHECK(line.input == ware_index(input) && line.product == ware_index(output) && line.input != line.product);
        }
    }
    std::cout << "original data: " << city_list_buildings << " buildings in the cities' lists, " << listed_on_island
              << " of them where a building of the island starts, " << repeated_warehouses << " repeated warehouse numbers\n";
    CHECK(city_list_buildings > 8000 && listed_on_island * 1000 >= city_list_buildings * 995 && repeated_warehouses == 0);
    CHECK(buildings_with_crew == 251 && crew_members == 462 && carried_members == 292);
    CHECK(buildings_with_slice == 290 && trade_entries == 151);
    CHECK(sales == 75 && trade_parameters == 42 && trade_words_equal_to_stock == 0);
    CHECK(unturned_slices.size() == 14 && unturned_slices.count(3957) == 1);
    // The Aztec military building has a different pivot. Its opposite variants
    // have the same midpoint on both axes.
    for (int turn = 0; turn < 2; ++turn) {
        const auto& a = slices_by_rotation.at({3402, turn});
        const auto& b = slices_by_rotation.at({3402, turn + 2});
        CHECK(std::abs((a[0] + b[0]) / 2.0f - 2.25f) < 0.0001f);
        CHECK(std::abs((a[1] + b[1]) / 2.0f - 2.25f) < 0.0001f);
    }
    CHECK(scenarios >= 50 && embedded > 600 && overlaps == 0 && scenario_objects_unknown == 0);
    CHECK(buildings > 60000 && buildings_unknown == 0);
    CHECK(wooden_piers == 870 && stone_piers == 276);

    // Figuren.dat: every figure loads; every ship and soldier of every scenario exists, stands in
    // its world and has a standing animation whose sprites decode.
    const auto figuren = FigurenFile::open(game / "Figuren.dat");
    for (const auto figure : crew_figures) CHECK(figuren.find(figure));
    std::size_t ships = 0;
    std::size_t soldiers = 0;
    std::size_t bad_units = 0;
    std::size_t odd_ships = 0;
    std::set<std::uint16_t> unit_figures;
    for (const auto& root : roots) {
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            if (entry.path().extension() != ".sze") continue;
            const auto scenario = load_scenario(entry.path());
            for (const auto& u : scenario.units) {
                (u.kind == UnitKind::Ship ? ships : soldiers)++;
                const bool inside = u.x >= 0 && u.y >= 0 && u.x < static_cast<float>(scenario.width) &&
                                    u.y < static_cast<float>(scenario.height);
                if (!figuren.find(u.figure) || !inside) ++bad_units;
                unit_figures.insert(u.figure);
                if (u.kind == UnitKind::Ship) {
                    const auto* type = figuren.find(u.figure);
                    if (!type || type->speed <= 0 || type->hold_tons != kHoldTons || type->holds != u.holds) ++odd_ships;
                }
            }
        }
    }
    CHECK(odd_ships == 0);
    CHECK(figuren.relative_speed(kSmallTrader, kSmallTrader) == 1 && figuren.relative_speed(0xffffffff, kSmallTrader) == 0);
    const auto types = load_ship_types(figuren);
    CHECK(types.size() == 6 && types[0].figure == kSmallTrader && std::ranges::count(types, true, &ShipType::trader) == 3);
    for (const auto& type : types) {
        CHECK(type.gold > 0 && type.upkeep > 0 && type.speed > 0 && type.materials.size() == 3);
        CHECK(type.research.empty() == (type.size == 1));
        for (const auto& [ware, tons] : type.materials) CHECK(!ware.empty() && tons > 0);
    }
    CHECK(types[1].research == "MITTLERES_HANDEL" && types[2].research == "GROSSES_HANDEL" && types[1].gold < types[2].gold);
    CHECK(figuren.find(1503)->speed > figuren.find(1505)->speed && figuren.find(1505)->speed > figuren.find(1502)->speed);
    for (const auto id : unit_figures) {
        const auto* figure = figuren.find(id);
        if (!figure) continue;
        const auto* standing = figure->animation(0);
        CHECK(standing != nullptr);
        if (!standing) continue;
        for (std::size_t i = 0; i < standing->sprites[2].size(); ++i) {
            const auto image = figuren.decode(*figure, *standing, 2, i);
            CHECK(image.width > 0);
        }
    }
    // Every sprite names one of its figure's palettes; many use another than the first.
    std::size_t bad_slots = 0;
    std::size_t other_palette = 0;
    std::size_t idle_figures = 0;
    for (const auto& [id, figure] : figuren.figures()) {
        bool other = false;
        for (const auto& animation : figure.animations) {
            for (const auto& level : animation.sprites) {
                for (const auto& sprite : level) {
                    if (static_cast<std::size_t>(sprite.palette_slot) >= figure.palettes.size()) ++bad_slots;
                    other = other || sprite.palette_slot != 0;
                }
            }
        }
        other_palette += other;
        bool idle = false;
        for (const auto& animation : figure.animations) idle = idle || (animation.action >= 1 && animation.action <= 3);
        idle_figures += idle;
    }
    std::cout << "original data: figure sprites naming a missing palette: " << bad_slots << "; " << other_palette
              << " figures use another palette than the first, " << idle_figures << " have fidgets (actions 1-3)\n";
    CHECK(bad_slots == 0 && other_palette > 50 && idle_figures > 20);
    // Every font of the game: 224 glyphs (codes 32-255), pixels at most one column wider than the advance.
    std::size_t fonts = 0;
    std::size_t bad_fonts = 0;
    for (const auto& entry : fs::recursive_directory_iterator(game)) {
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext != ".zei") continue;
        ++fonts;
        try {
            const auto f = load_font(entry.path());
            int glyphs = 0;
            for (int code = 0; code < 256; ++code) {
                const auto& g = f.glyphs[static_cast<std::size_t>(code)];
                if (g.advance <= 0) continue;
                ++glyphs;
                if (code < 32 || g.width > g.advance + 1) ++bad_fonts;
            }
            if (glyphs != 224 || f.baseline <= f.cap_top) ++bad_fonts;
        } catch (const std::exception& error) {
            ++bad_fonts;
            std::cerr << error.what() << "\n";
        }
    }
    std::cout << "original data: " << fonts << " fonts, " << bad_fonts << " bad\n";

    // The game's screen frame: Fenster.inc names what the frame draws, and each group of ware icons
    // has as many textures as Texte.dat names wares (the next texture is the next group's).
    {
        const auto fenster = GfxFile::load(game / "ToolGfx" / "Fenster.tex");
        const auto fenster_names = load_inc(game / "ToolGfx" / "Fenster.inc");
        std::map<std::string, std::size_t> index;
        std::map<std::uint32_t, std::size_t> by_id;
        for (std::size_t i = 0; i < fenster.textures().size(); ++i) by_id[fenster.textures()[i].id] = i;
        for (const auto& e : fenster_names) {
            if (by_id.count(e.texture_id)) index.try_emplace(e.name, by_id[e.texture_id]);
        }
        for (const char* name : {"WELTKARTE", "MAINUNTERGRUND", "SIDE_BAR_TOP", "SIDE_BAR_TILEABLE", "STATUSBAR",
                                 "BOTTOM_BAR_END", "BOTTOM_BAR_TILEABLE"}) {
            CHECK(index.count(name) == 1);
        }
        const std::tuple<const char*, const char*, const char*> groups[] = {
            {"WARENICONS_ROHSTOFF", "WARENICONS_ROHSTOFF_GREY", "WARE_ROHSTOFF"},
            {"WARENICONS_BEDARF", "WARENICONS_BEDARF_GREY", "WARE_BEDARF"},
            {"WARENICONS_BAUMATERIAL", "WARENICONS_BAUMATERIAL_GREY", "WARE_BAUMAT"},
            {"WARENICONS_WAFFEN", "WARENICONS_INFRA", "WARE_WAFFEN"}};
        for (const auto& [first, next, section] : groups) {
            const auto* lines = texts.section(section);
            CHECK(lines && index.count(first) && index.count(next) && index[next] - index[first] == lines->size());
        }
        CHECK(fenster.textures()[index["WELTKARTE"]].header.width == 245 && fenster.textures()[index["STATUSBAR"]].header.width == 780);
    }
    CHECK(fonts >= 31 && bad_fonts == 0);
    std::cout << "original data: " << figuren.figures().size() << " figures; " << ships << " ships and " << soldiers
              << " soldiers in the scenarios (" << unit_figures.size() << " kinds), " << bad_units << " bad\n";

    // Placement rules against the game: take each land building of the campaign and single player
    // scenarios off its island in thought and ask whether it may stand where it stands.
    {
        const auto lookup = [&](std::uint16_t id) -> const AnlageInfo* {
            const AnlageInfo* a = anlagen.find(id);
            return a ? a : addon.find(id);
        };
        std::map<Refusal, std::size_t> refusals;
        std::size_t checked = 0;
        for (const auto& root : roots) {
            if (root == game / "Scenes") continue;  // multiplayer maps have no buildings
            for (const auto& entry : fs::recursive_directory_iterator(root)) {
                if (entry.path().extension() != ".sze") continue;
                const auto scenario = load_scenario(entry.path());
                for (const auto& island : scenario.islands) {
                    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
                        const AnlageInfo* object = lookup(island.buildings[i].id);
                        if (!object || object->infra_min.empty() || is_coastal(*object) || object->kind == "STRASSE") continue;
                        if (object->size_x * object->size_y < 2) continue;
                        const auto& b = island.buildings[i];
                        ++refusals[check_placement(island, lookup, *object, b.x, b.y, b.rotation, i).refusal];
                        ++checked;
                    }
                }
            }
        }
        std::cout << "original data: " << checked << " land buildings checked where they stand:";
        for (const auto& [refusal, count] : refusals) std::cout << " " << refusal_text(refusal) << " " << count << ";";
        std::cout << "\n";
        CHECK(checked > 5000);
        CHECK(refusals[Refusal::None] * 100 >= checked * 90);  // the rules allow at least 90 % of them

        // Shore buildings likewise.
        std::map<Refusal, std::size_t> shore_refusals;
        std::size_t shore_checked = 0;
        for (const auto& root : roots) {
            if (root == game / "Scenes") continue;
            for (const auto& entry : fs::recursive_directory_iterator(root)) {
                if (entry.path().extension() != ".sze") continue;
                const auto scenario = load_scenario(entry.path());
                for (const auto& island : scenario.islands) {
                    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
                        const auto& b = island.buildings[i];
                        const AnlageInfo* object = lookup(b.id);
                        if (!object || object->infra_min.empty() || !is_shore_building(*object)) continue;
                        // Each record once (larger buildings are stored several times).
                        bool first = true;
                        for (std::size_t j = 0; j < i && first; ++j) {
                            const auto& o = island.buildings[j];
                            first = !(o.id == b.id && o.x == b.x && o.y == b.y && o.rotation == b.rotation);
                        }
                        if (!first) continue;
                        auto check = check_placement(island, lookup, *object, b.x, b.y, b.rotation, i);
                        // Its own other records are not in the way.
                        if (check.refusal == Refusal::Occupied && check.blocker == b.id) {
                            Island alone = island;
                            std::erase_if(alone.buildings, [&](const IslandObject& o) {
                                return o.id == b.id && o.x == b.x && o.y == b.y && o.rotation == b.rotation;
                            });
                            check = check_placement(alone, lookup, *object, b.x, b.y, b.rotation);
                        }
                        ++shore_refusals[check.refusal];
                        ++shore_checked;
                    }
                }
            }
        }
        std::cout << "original data: " << shore_checked << " shore buildings checked where they stand:";
        for (const auto& [refusal, count] : shore_refusals) std::cout << " " << refusal_text(refusal) << " " << count << ";";
        std::cout << "\n";
        CHECK(shore_checked > 250);
        CHECK(shore_refusals[Refusal::None] * 100 >= shore_checked * 85);

        // The build menu resolves most of its buttons to buildings.
        std::vector<std::uint16_t> ids;
        for (const auto& [id, o] : anlagen.objects()) ids.push_back(static_cast<std::uint16_t>(id));
        for (const auto& [id, o] : addon.objects()) ids.push_back(static_cast<std::uint16_t>(id));
        const auto menu = load_build_menu(texts, lookup, ids);
        std::size_t buttons = 0;
        std::size_t resolved = 0;
        std::size_t repeated = 0;
        std::string unresolved;
        std::map<std::string, std::vector<std::uint16_t>> shore_buttons;
        bool large_mine_button = false;
        bool well_variants = false;
        bool doctor_button = false;
        for (const auto& tab : menu) {
            for (const auto& button : tab.buttons) {
                if (button.name.empty()) continue;
                ++buttons;
                doctor_button = doctor_button || std::ranges::find(button.ids, 1337) != button.ids.end();
                if (!button.ids.empty()) ++resolved;
                else unresolved += (unresolved.empty() ? "" : ", ") + button.name;
                auto sorted = button.ids;
                std::sort(sorted.begin(), sorted.end());
                if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) ++repeated;
                if (tab.key == "SCHIFF") shore_buttons[button.name] = button.ids;
                if (tab.key == "BERGBAU" && button.ids == std::vector<std::uint16_t>{1216, 1217}) large_mine_button = true;
                if (tab.key == "LANDWIRTSCHAFT" && button.ids == std::vector<std::uint16_t>{1341, 1342}) well_variants = true;
            }
        }
        std::cout << "original data: build menu " << menu.size() << " tabs, " << resolved << " of " << buttons
                  << " buttons resolved to buildings; not: " << unresolved << "\n";
        CHECK(menu.size() == 8 && resolved == buttons - 2 && repeated == 0);  // the paper mill and printing shop have no objects
        const auto decorations = std::ranges::find(menu, "WIGWAMS", &BuildTab::key);
        CHECK(decorations != menu.end() && decorations->buttons.size() == 21);
        if (decorations != menu.end() && decorations->buttons.size() == 21) {
            CHECK(decorations->buttons[18].name.empty() && decorations->buttons[18].ids.empty());
            CHECK(decorations->buttons[19].ids == std::vector<std::uint16_t>{1330});
            CHECK(decorations->buttons[20].ids == std::vector<std::uint16_t>{2564});
        }
        // The house button builds pioneers' houses, the small tavern the "Tavern".
        CHECK(menu[0].buttons[0].ids.size() == 5 && lookup(menu[0].buttons[0].ids[0])->kind == "PIONIER" &&
              menu[0].buttons[4].ids == std::vector<std::uint16_t>{1335});
        CHECK(large_mine_button && well_variants && doctor_button);
        // The warehouse's levels and the fishing hut (named "Fisherman's hut" among the objects).
        CHECK(shore_buttons["Warehouse"].size() == 3 && shore_buttons["Warehouse II"] == std::vector<std::uint16_t>{1304} &&
              shore_buttons["Warehouse III"] == std::vector<std::uint16_t>{1306});
        CHECK(!shore_buttons["Fishing hut"].empty() && lookup(shore_buttons["Fishing hut"][0])->kind == "FISCHER");

        // Road pieces: the table against every road field of the scenarios (class and rotation;
        // straight pieces by class only, crossings by class only).
        {
            std::size_t fields = 0;
            std::size_t agree = 0;
            for (const auto& root : roots) {
                if (root == game / "Scenes") continue;
                for (const auto& entry : fs::recursive_directory_iterator(root)) {
                    if (entry.path().extension() != ".sze") continue;
                    const auto scenario = load_scenario(entry.path());
                    for (const auto& island : scenario.islands) {
                        for (const auto& b : island.buildings) {
                            const AnlageInfo* o = lookup(b.id);
                            if (!o || !is_road(*o)) continue;
                            const auto kind = road_kind(b.id, lookup, ids);
                            if (!kind.complete() || !kind.contains(b.id)) continue;
                            ++fields;
                            const auto want = road_piece(kind, road_neighbours(island, lookup, b.x, b.y), b.x, b.y);
                            const bool straight = std::find(kind.straight.begin(), kind.straight.end(), b.id) != kind.straight.end();
                            const bool want_straight = std::find(kind.straight.begin(), kind.straight.end(), want.id) != kind.straight.end();
                            if (straight && want_straight) {
                                if ((b.rotation & 1) == (want.rotation & 1)) ++agree;
                            } else if (b.id == want.id && (b.id == kind.cross || b.rotation == want.rotation)) {
                                ++agree;
                            }
                        }
                    }
                }
            }
            std::cout << "original data: road pieces: " << agree << " of " << fields << " road fields as the table says\n";
            CHECK(fields > 30000 && agree * 100 >= fields * 85);
        }

        // Single_01 from start: the human player's ship Jana sails to the nearest free shore,
        // founds a city there with a warehouse (paying from its holds, unloading the rest), then
        // trades with it.
        {
            const auto path = game / "Languages" / "Eng" / "Scenes" / "0200Single" / "Single_01.sze";
            if (fs::exists(path)) {
                auto sc = load_scenario(path);
                World world{sc.islands, sc.cities, sc.players, sc.ware_types, texts.section("STAEDTE"), &sc.units};
                world.width = sc.width;
                world.height = sc.height;
                const int human = human_player(sc.players);
                int jana = -1;
                for (std::size_t u = 0; u < sc.units.size(); ++u) {
                    if (sc.units[u].kind == UnitKind::Ship && sc.units[u].player == sc.players[static_cast<std::size_t>(human)].number) jana = static_cast<int>(u);
                }
                CHECK(jana >= 0);
                const AnlageInfo* kontor = lookup(1302);
                // The free shore spots, nearest to the ship first: where only the ship is too far.
                struct Spot {
                    float d;
                    int island, x, y, rotation;
                };
                std::vector<Spot> spots;
                const auto& ship = sc.units[static_cast<std::size_t>(jana)];
                for (std::size_t i = 0; i < sc.islands.size(); ++i) {
                    const auto& isl = sc.islands[i];
                    for (int y = 0; y < isl.height; y += 2) {
                        for (int x = 0; x < isl.width; x += 2) {
                            const float d = std::hypot(static_cast<float>(isl.x + x) - ship.x, static_cast<float>(isl.y + y) - ship.y);
                            if (d > 250) continue;
                            for (int r = 0; r < 4; ++r) {
                                if (check_build(world, lookup, *kontor, static_cast<int>(i), x, y, r).placement.refusal == Refusal::NoShip) {
                                    spots.push_back({d, static_cast<int>(i), x, y, r});
                                }
                            }
                        }
                    }
                }
                std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.d < b.d; });
                CHECK(!spots.empty());
                bool founded = false;
                for (std::size_t k = 0; k < spots.size() && k < 20 && !founded; ++k) {
                    const auto& sp = spots[k];
                    const auto& isl = sc.islands[static_cast<std::size_t>(sp.island)];
                    const Footprint f = footprint(*kontor, sp.x, sp.y, sp.rotation);
                    // In front of it, on its sea side.
                    const int sea[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
                    const float tx = static_cast<float>(isl.x + f.x) + static_cast<float>(f.width) / 2 + static_cast<float>(sea[sp.rotation][0]) * 5;
                    const float ty = static_cast<float>(isl.y + f.y) + static_cast<float>(f.height) / 2 + static_cast<float>(sea[sp.rotation][1]) * 5;
                    if (!order_sail(world, jana, tx, ty)) continue;
                    for (int t = 0; t < 600 && !sc.units[static_cast<std::size_t>(jana)].route.empty(); ++t) sail(world, 1);
                    const auto check = check_build(world, lookup, *kontor, sp.island, sp.x, sp.y, sp.rotation);
                    if (!check.ok()) continue;
                    CHECK(check.founds && check.ship == jana);
                    founded = build(world, lookup, ids, 1302, sp.island, sp.x, sp.y, sp.rotation).ok();
                    if (founded) {
                        std::cout << "original data: Single_01: sail " << jana << " " << static_cast<int>(tx) << " " << static_cast<int>(ty) << ", build "
                                  << sp.island << " 1302 " << sp.x << " " << sp.y << " " << sp.rotation << "\n";
                    }
                }
                CHECK(founded);
                if (founded) {
                    const int city = static_cast<int>(sc.cities.size()) - 1;
                    CHECK(docked_city(world, lookup, jana) == city && sc.units[static_cast<std::size_t>(jana)].cargo.empty());
                    const int wood = static_cast<int>(std::find(sc.ware_types.begin(), sc.ware_types.end(), "HOLZ") - sc.ware_types.begin());
                    const int held = sc.cities[static_cast<std::size_t>(city)].stock[static_cast<std::size_t>(wood)];
                    CHECK(held > 0 && load(world, lookup, jana, wood, 10) == 10 && sc.cities[static_cast<std::size_t>(city)].stock[static_cast<std::size_t>(wood)] == held - 10);
                    CHECK(unload(world, lookup, jana, wood, 10) == 10);
                    // The house button's pioneer house fits somewhere in the new city.
                    const int island = sc.cities.back().island;
                    int hx = -1, hy = -1;
                    for (int y = 0; y < sc.islands[static_cast<std::size_t>(island)].height && hx < 0; ++y) {
                        for (int x = 0; x < sc.islands[static_cast<std::size_t>(island)].width && hx < 0; ++x) {
                            if (check_build(world, lookup, *lookup(501), island, x, y, 0).ok()) {
                                hx = x;
                                hy = y;
                            }
                        }
                    }
                    CHECK(hx >= 0 && build(world, lookup, ids, 501, island, hx, hy, 0).ok());
                    const auto& land = sc.islands[static_cast<std::size_t>(island)];
                    const auto& settlement = sc.cities.back();
                    const auto* market = lookup(1301);
                    bool expanded = false;
                    for (int y = 0; y < land.height && !expanded; ++y) {
                        for (int x = 0; x < land.width && !expanded; ++x) {
                            if (!settlement.owns(x, y)) continue;
                            const auto preview = check_build(world, lookup, *market, island, x, y, 0);
                            int new_x = -1;
                            int new_y = -1;
                            for (const auto& block : preview.market_territory) {
                                for (auto bits = block.mask; bits; bits &= bits - 1) {
                                    const int bit = std::countr_zero(bits);
                                    const int fx = block.x + bit % 8;
                                    const int fy = block.y + bit / 8;
                                    if (!settlement.owns(fx, fy) && land.height_at(fx, fy) >= 48) {
                                        new_x = fx;
                                        new_y = fy;
                                        break;
                                    }
                                }
                                if (new_x >= 0) break;
                            }
                            if (new_x < 0) continue;
                            expanded = build(world, lookup, ids, 1301, island, x, y, 0).ok();
                            CHECK(expanded && settlement.owns(new_x, new_y));
                            CHECK(demolish(world, lookup, ids, island, x, y).ok && !settlement.owns(new_x, new_y));
                        }
                    }
                    CHECK(expanded);
                    const int dock_x = settlement.x - land.x;
                    const int dock_y = settlement.y - land.y;
                    const auto stock_before_upgrade = settlement.stock;
                    const auto upgraded = upgrade_warehouse(world, lookup, island, dock_x, dock_y, 1304);
                    CHECK(upgraded.ok() && upgraded.price.gold == 150 && settlement.stock == stock_before_upgrade &&
                          docked_city(world, lookup, jana) == city);
                    std::cout << "original data: Single_01: a pioneer house at " << hx << "," << hy << " of island " << island << "\n";
                    std::cout << "original data: Single_01: Jana founded " << sc.cities.back().name << " (" << spots.size()
                              << " free shore spots within 250 fields), loaded and unloaded wood (ware " << wood << ")\n";
                }
            }
        }

        // HEAD byte 17, the service area: the main market 24, the fisher 7, the whaler 60.
        CHECK(lookup(1301) && lookup(1301)->reach == 24 && lookup(810) && lookup(810)->reach == 7);
        // Service areas: how many of the scenarios' houses have their city's market, chapel and
        // tavern (where the city has one) within their reach (HEAD byte 17), and with one field less.
        {
            std::size_t pairs = 0, served = 0, served_less = 0;
            for (const auto& root : roots) {
                if (root == game / "Scenes") continue;
                for (const auto& entry : fs::recursive_directory_iterator(root)) {
                    if (entry.path().extension() != ".sze") continue;
                    const auto scenario = load_scenario(entry.path());
                    for (const auto& city : scenario.cities) {
                        if (city.island < 0) continue;
                        const auto& island = scenario.islands[static_cast<std::size_t>(city.island)];
                        std::vector<std::pair<Footprint, int>> houses;
                        std::map<std::string, std::vector<Footprint>> publics;
                        for (const auto& b : island.buildings) {
                            const AnlageInfo* o = lookup(b.id);
                            if (!o || !city.owns(b.x, b.y)) continue;
                            const auto f = footprint(*o, b.x, b.y, b.rotation);
                            if (o->kind == "PIONIER" || o->kind == "SIEDLER" || o->kind == "BUERGER" || o->kind == "KAUFLEUTE") houses.push_back({f, o->reach});
                            if (o->kind == "MARKT" || o->kind == "KAPELLE" || o->kind == "WIRT") publics[o->kind].push_back(f);
                        }
                        for (const auto& [house, reach] : houses) {
                            for (const auto& [kind, places] : publics) {
                                ++pairs;
                                if (std::any_of(places.begin(), places.end(), [&](const Footprint& f) { return in_reach(house, reach, f); })) ++served;
                                if (std::any_of(places.begin(), places.end(), [&](const Footprint& f) { return in_reach(house, reach - 1, f); })) ++served_less;
                            }
                        }
                    }
                }
            }
            std::cout << "original data: service areas: " << served << " of " << pairs << " house/public building pairs in reach ("
                      << served_less << " with one field less)\n";
            CHECK(pairs > 1000 && served * 100 >= pairs * 90);
        }

        // Founded cities' territory against the scenarios' cities that hold a warehouse and nothing
        // else that might widen their land (markets).
        {
            std::size_t cities_checked = 0;
            std::size_t exact = 0;
            for (const auto& root : roots) {
                if (root == game / "Scenes") continue;
                for (const auto& entry : fs::recursive_directory_iterator(root)) {
                    if (entry.path().extension() != ".sze") continue;
                    auto scenario = load_scenario(entry.path());
                    for (std::size_t c = 0; c < scenario.cities.size(); ++c) {
                        const auto& city = scenario.cities[c];
                        if (city.island < 0) continue;
                        const auto& island = scenario.islands[static_cast<std::size_t>(city.island)];
                        std::vector<Footprint> warehouses;
                        bool market = false;
                        for (const auto& b : island.buildings) {
                            const AnlageInfo* o = lookup(b.id);
                            if (!o || !city.owns(b.x, b.y)) continue;
                            const auto f = footprint(*o, b.x, b.y, b.rotation);
                            if (o->kind == "MARKT") market = true;
                            if (o->kind == "KONTOR" && std::none_of(warehouses.begin(), warehouses.end(), [&](const Footprint& w) {
                                    return w.x == f.x && w.y == f.y;
                                })) {
                                warehouses.push_back(f);
                            }
                        }
                        if (warehouses.size() != 1 || market) continue;
                        auto others = scenario.cities;
                        others.erase(others.begin() + static_cast<std::ptrdiff_t>(c));
                        World w{scenario.islands, others, scenario.players, scenario.ware_types};
                        City founded;
                        founded.territory = warehouse_territory(w, city.island, warehouses[0]);
                        bool same = true;
                        for (int y = 0; y < island.height && same; ++y) {
                            for (int x = 0; x < island.width && same; ++x) same = founded.owns(x, y) == city.owns(x, y);
                        }
                        ++cities_checked;
                        if (same) ++exact;
                    }
                }
            }
            std::cout << "original data: territory of a founded city as the game's in " << exact << " of " << cities_checked
                      << " cities with one warehouse\n";
            CHECK(cities_checked > 35 && exact * 100 >= cities_checked * 80);
        }

        // A game: build farms and a road in the human player's city of single39, demolish a piece of
        // the road, save, load into a fresh scenario and compare.
        {
            const auto path = game / "Languages" / "Eng" / "Scenes" / "0201SingleAddOn" / "single39.sze";
            if (fs::exists(path)) {
                auto first = load_scenario(path);
                World world{first.islands, first.cities, first.players, first.ware_types, texts.section("STAEDTE")};
                const int human = human_player(first.players);
                CHECK(human >= 0);
                const auto gold_before = first.players[static_cast<std::size_t>(human)].money;
                std::vector<Action> actions;
                const auto act = [&](Action a) {
                    const bool ok = a.kind == Action::Kind::Build ? build(world, lookup, ids, a.id, a.island, a.x, a.y, a.rotation).ok()
                                                                  : demolish(world, lookup, ids, a.island, a.x, a.y).ok;
                    if (ok) actions.push_back(a);
                    return ok;
                };
                CHECK(act({Action::Kind::Build, 809, 0, 84, 66, 0}));   // small farm
                CHECK(act({Action::Kind::Build, 809, 0, 62, 51, 1}));
                CHECK(!act({Action::Kind::Build, 809, 0, 62, 51, 0}));  // taken
                // Four free fields in a row for a dirt road.
                const AnlageInfo* road = lookup(2520);
                int rx = -1;
                int ry = -1;
                for (int y = 30; y < 100 && rx < 0; ++y) {
                    for (int x = 30; x < 100 && rx < 0; ++x) {
                        bool free = true;
                        for (int k = 0; k < 4 && free; ++k) free = check_build(world, lookup, *road, 0, x + k, y, 0).ok();
                        if (free) {
                            rx = x;
                            ry = y;
                        }
                    }
                }
                CHECK(rx >= 0);
                for (int k = 0; k < 4 && rx >= 0; ++k) CHECK(act({Action::Kind::Build, 2520, 0, rx + k, ry, 0}));
                CHECK(act({Action::Kind::Demolish, 0, 0, rx + 1, ry, 0}));
                CHECK(!act({Action::Kind::Demolish, 0, 0, rx + 1, ry, 0}));  // nothing there any more
                // A legacy save can found a city on island 9 with an existing city's stock.
                const auto cities_before = first.cities.size();
                bool founded = false;
                for (int y = 0; y < first.islands[9].height && !founded; ++y) {
                    for (int x = 0; x < first.islands[9].width && !founded; ++x) {
                        if (!check_build(world, lookup, *lookup(1302), 9, x, y, 0).founds) continue;
                        const Action a{Action::Kind::Build, 1302, 9, x, y, 0};
                        founded = replay(world, lookup, ids, {a}) == 1;
                        if (founded) actions.push_back(a);
                    }
                }
                CHECK(founded && first.cities.size() == cities_before + 1 && first.cities.back().island == 9 &&
                      first.cities.back().name == texts.line("STAEDTE", 0, "?"));
                // Ten minutes of game time: the city's farms fill its stock, upkeep costs gold.
                Economy economy;
                const auto stock_before = first.cities[0].stock;
                const auto gold_after_building = first.players[static_cast<std::size_t>(human)].money;
                Action wait;
                wait.kind = Action::Kind::Wait;
                wait.seconds = 600;
                CHECK(replay(world, lookup, ids, {wait}, &economy) == 1);
                actions.push_back(wait);
                int tons = 0;
                for (const auto& city : first.cities) {
                    if (city.player != first.players[static_cast<std::size_t>(human)].number) continue;
                    for (const int t : city.stock) tons += t;
                }
                int tons_before = 0;
                for (const int t : stock_before) tons_before += t;
                CHECK(first.players[static_cast<std::size_t>(human)].money < gold_after_building && tons > tons_before);
                std::cout << "original data: 10 minutes of game time in single39: gold " << gold_after_building << " -> "
                          << first.players[static_cast<std::size_t>(human)].money << ", " << tons << " tons in the player's stock\n";
                CHECK(first.players[static_cast<std::size_t>(human)].money < gold_before);

                std::string scenario;
                const auto loaded = parse_savegame(format_savegame("single39.sze", actions), scenario);
                auto second = load_scenario(path);
                World again{second.islands, second.cities, second.players, second.ware_types, texts.section("STAEDTE")};
                Economy economy_again;
                CHECK(replay(again, lookup, ids, loaded, &economy_again) == actions.size() && economy_again.seconds == 600);
                CHECK(second.islands[0].buildings.size() == first.islands[0].buildings.size());
                bool same = true;
                for (std::size_t i = 0; i < first.islands[0].buildings.size() && same; ++i) {
                    const auto& a = first.islands[0].buildings[i];
                    const auto& b = second.islands[0].buildings[i];
                    same = a.id == b.id && a.x == b.x && a.y == b.y && a.rotation == b.rotation;
                }
                CHECK(same && second.islands[0].objects.size() == first.islands[0].objects.size());
                CHECK(second.players[static_cast<std::size_t>(human)].money == first.players[static_cast<std::size_t>(human)].money);
                bool stock = true;
                for (std::size_t c = 0; c < first.cities.size(); ++c) stock = stock && first.cities[c].stock == second.cities[c].stock;
                CHECK(stock && second.cities.size() == first.cities.size() && second.cities.back().name == first.cities.back().name);
                bool territory = second.cities.back().territory.size() == first.cities.back().territory.size();
                for (std::size_t k = 0; k < first.cities.back().territory.size() && territory; ++k) {
                    const auto& a = first.cities.back().territory[k];
                    const auto& b = second.cities.back().territory[k];
                    territory = a.x == b.x && a.y == b.y && a.mask == b.mask;
                }
                CHECK(territory);
                // The road piece next to the hole took the piece its neighbours now ask for.
                const auto kind = road_kind(2520, lookup, ids);
                for (const auto& b : first.islands[0].buildings) {
                    if (b.x == rx && b.y == ry && kind.contains(b.id)) {
                        const auto want = road_piece(kind, road_neighbours(first.islands[0], lookup, rx, ry), rx, ry);
                        CHECK(b.id == want.id && b.rotation == want.rotation && !(road_neighbours(first.islands[0], lookup, rx, ry) & 1));
                    }
                }
                std::cout << "original data: savegame of " << actions.size() << " actions replayed, buildings, gold, stock and the founded city equal\n";
            }
        }


    }
    CHECK(figuren.figures().size() > 300 && ships > 300 && soldiers > 2000 && bad_units == 0);




}

}  // namespace

int main() {
    test_river_surface();
    test_river_with_two_mouths();
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"chunks", test_chunks}, {"gfx", test_gfx},   {"inc", test_inc}, {"piers", test_piers}, {"bridges", test_bridges},
        {"stone bridge research", test_stone_bridge_research},
        {"civic research", test_civic_research},
        {"research access", test_research_access},
        {"city fires", test_city_fires},
        {"building entrance routing", test_building_entrance_routing},
        {"island mining and whale data", test_mining_data},
        {"ambient routes", test_ambient_routes},
        {"mountain resources", test_mountain_resources},
        {"ore reserves", test_ore_reserves},
        {"ore mine construction", test_ore_mine_construction},
        {"warehouse upgrade", test_warehouse_upgrade},
        {"market supply", test_market_supply},
        {"natural resources", test_natural_resources},
        {"map navigation", test_map_navigation},
        {"road line", test_road_line},
        {"clear area", test_clear_area},
        {"planting area", test_planting_area},
        {"crop growth", test_crop_growth},
        {"harvest cycles", test_harvest_cycles},
        {"resource growth status", test_resource_growth_status},
        {"irrigation", test_irrigation},
        {"crop suitability production", test_crop_suitability_production},
        {"crop site survey", test_crop_site_survey},
        {"pastures and small farm", test_pastures_and_small_farm},
        {"production controls", test_production_controls},
        {"production diagnostics", test_production_diagnostics},
        {"road collection", test_road_collection},
        {"collection carts", test_collection_carts},
        {"tavern supply", test_tavern_supply},
        {"tavern deliveries", test_tavern_deliveries},
        {"city health", test_city_health},
        {"resident services", test_resident_services},
        {"resident sales", test_resident_sales},
        {"ship trade routes", test_ship_trade_routes},
        {"ship route diagnostics", test_ship_route_diagnostics},
        {"ship route continuity", test_ship_route_continuity},
        {"ship trade plans", test_ship_trade_plans},
        {"ship speeds", test_ship_speeds},
        {"shipyards", test_shipyards},
        {"island survey", test_island_survey},
        {"sprite overlap", test_sprite_overlap},
        {"text", test_text},     {"island", test_island}, {"camera", test_camera}, {"anlagen", test_anlagen}, {"scenario", test_scenario}, {"units", test_units}, {"construction", test_construction}, {"roads_and_costs", test_roads_and_costs}, {"savegame_text", test_savegame_text}, {"founding", test_founding}, {"market territory", test_market_territory}, {"economy", test_economy}, {"cities", test_cities}, {"fonts", test_fonts}, {"bgruppen", test_bgruppen}, {"inhabitants", test_inhabitants}, {"rising", test_rising}, {"service area", test_service_area}, {"ships", test_ships}, {"island_objects", test_island_objects}, {"relief", test_relief}, {"game_folder", test_game_folder}, {"original_data", test_original_data},
    };
    for (const auto& [name, test] : tests) {
        try {
            test();
        } catch (const std::exception& error) {
            ++g_failures;
            std::cerr << name << ": unexpected exception: " << error.what() << "\n";
        }
    }
    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
