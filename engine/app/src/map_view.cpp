// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include "game_folder.hpp"

#include "a1503/assets/game.hpp"
#include "a1503/assets/scenario_file.hpp"
#include "a1503/assets/ships.hpp"
#include "a1503/assets/terrain.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <map>
#include <numbers>
#include <set>

namespace a1503::app {

namespace fs = std::filesystem;

namespace {

constexpr int kTextureSize = 256;  // every Felder.tex texture
// Two repeats plus a gutter on each side so we can sample across the wrap.
constexpr int kWaterTile = 126;
constexpr int kWaterGutter = 2;
constexpr std::uint64_t kSeaScrollU = 7900;
constexpr std::uint64_t kSeaScrollV = 11300;

float water_phase(std::uint64_t time, std::uint64_t period) {
    return static_cast<float>(time % period) / static_cast<float>(period);
}
// Half a texel of a 256/6 texel cell, so linear filtering stays inside the cell.
constexpr float kInset = 0.5f / (static_cast<float>(kTextureSize) / assets::kCellsPerTexture);
// Default height scale: height 64 raises a point by half a field's isometric width (presumed).
constexpr float kLiftPerHeight = 1.0f / 64.0f;
constexpr float kMaxHeight = 255;
// Below the detailed terrain threshold, islands use cached pictures at 8 pixels per field.
constexpr float kImpostorZoom = 4.0f;
constexpr float kImpostorMargin = 24;  // pixels around the island for trees and hills

// Limit surf to the shallow-water contour before it joins the terrain batch.
std::vector<float> coastal_foam(const assets::Island& island) {
    const int stride = island.width + 1;
    std::vector<float> foam(static_cast<std::size_t>(stride) * static_cast<std::size_t>(island.height + 1));
    for (const auto& record : island.waterways) {
        if (assets::waterway_kind(record.id) != assets::WaterwayKind::Surf) continue;
        for (int y = std::max(0, record.y); y <= std::min(island.height, record.y + 4); ++y) {
            for (int x = std::max(0, record.x); x <= std::min(island.width, record.x + 4); ++x) {
                const int dx = x - record.x - 2, dy = y - record.y - 2;
                const auto at = static_cast<std::size_t>(y * stride + x);
                const float strength = 1 - static_cast<float>(dx * dx + dy * dy) / 5;
                foam[at] = std::max(foam[at], strength * 0.7f);
            }
        }
    }
    return foam;
}

struct WaterVertex {
    float x, y, bed, depth, coast, river_foam, surf;
    SDL_Vertex ground;
    SDL_FPoint uv;
    Point downstream;
};

auto clip_water(std::span<const WaterVertex> input, float WaterVertex::* contour, bool inside,
                std::span<WaterVertex> output) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto& a = input[i];
        const auto& b = input[(i + 1) % input.size()];
        const float ha = a.*contour, hb = b.*contour;
        const bool include = (ha > 0) == inside;
        if (include) output[count++] = a;
        if (include == ((hb > 0) == inside)) continue;
        const float t = ha / (ha - hb);
        const auto mix = [t](float x, float y) { return std::lerp(x, y, t); };
        auto ground = a.ground;
        ground.color.r = ground.color.g = ground.color.b = mix(a.ground.color.r, b.ground.color.r);
        ground.tex_coord = {mix(a.ground.tex_coord.x, b.ground.tex_coord.x),
                            mix(a.ground.tex_coord.y, b.ground.tex_coord.y)};
        WaterVertex v{mix(a.x, b.x), mix(a.y, b.y), mix(a.bed, b.bed), mix(a.depth, b.depth),
                      mix(a.coast, b.coast), mix(a.river_foam, b.river_foam),
                      mix(a.surf, b.surf), ground, {mix(a.uv.x, b.uv.x), mix(a.uv.y, b.uv.y)},
                      {mix(a.downstream.x, b.downstream.x), mix(a.downstream.y, b.downstream.y)}};
        v.*contour = 0;
        output[count++] = v;
    }
    return output.first(count);
}

float surface_lift(const WaterVertex& v) {
    // At the outlet the river and coastal layer must share the same projected edge.
    const float merge = v.coast <= 0 ? 1 : std::clamp((v.bed - 12) / 12, 0.0f, 1.0f);
    return v.depth * merge;
}

void add_water_triangle(auto& chunk, const std::array<WaterVertex, 3>& triangle, bool open_water, float light) {
    const auto emit = [&](auto polygon, const auto& vertex, const auto& elevation) {
        const int base = static_cast<int>(chunk.vertices.size());
        for (const auto& v : polygon) {
            chunk.vertices.push_back(vertex(v));
            chunk.world.insert(chunk.world.end(), {v.x, v.y, elevation(v)});
        }
        for (int i = 1; i < static_cast<int>(polygon.size()) - 1; ++i) {
            chunk.indices.insert(chunk.indices.end(), {base, base + i, base + i + 1});
        }
    };
    const auto bed = [](const WaterVertex& v) { return v.bed; };
    const auto river = [](const WaterVertex& v) { return v.bed + surface_lift(v); };
    const auto ground = [&](const WaterVertex& v) {
        if (open_water) chunk.sea.push_back({chunk.vertices.size(), v.uv});
        return v.ground;
    };

    const auto draw_coast = [&](auto polygon, const auto& elevation) {
        std::array<WaterVertex, 5> coast_storage;
        const auto coast = clip_water(polygon, &WaterVertex::coast, true, coast_storage);
        if (coast.size() < 3) return;
        if (!open_water) {
            emit(coast, [&](const WaterVertex& v) {
                const float opacity = std::clamp(v.coast / 12, 0.0f, 1.0f) *
                                      std::lerp(0.82f, 0.40f, std::min(1.0f, v.bed / 16));
                chunk.sea.push_back({chunk.vertices.size(), v.uv, opacity});
                return SDL_Vertex{{}, {light, light, light, opacity}, {}};
            }, elevation);
        }
        if (std::ranges::any_of(coast, [](const auto& v) { return v.surf > 0; })) {
            emit(coast, [&](const WaterVertex& v) {
                const float opacity = v.surf * std::clamp(v.coast / 14, 0.0f, 1.0f);
                chunk.surf.push_back({chunk.vertices.size(), v.uv, opacity});
                return SDL_Vertex{{}, {0.86f, 0.94f, 0.98f, opacity}, {}};
            }, elevation);
        }
    };
    std::array<WaterVertex, 4> bank_storage, river_storage;
    const auto bank = clip_water(triangle, &WaterVertex::depth, false, bank_storage);
    if (bank.size() >= 3) {
        emit(bank, ground, bed);
        draw_coast(bank, bed);
    }

    const auto wet = clip_water(triangle, &WaterVertex::depth, true, river_storage);
    if (wet.size() < 3) return;
    emit(wet, ground, river);
    draw_coast(wet, river);
    const auto add_current = [&](bool foam) {
        for (const bool second : {false, true}) {
            emit(wet, [&](const WaterVertex& v) {
                const float merge = v.coast <= 0 ? 1 : std::clamp((v.bed - 12) / 12, 0.0f, 1.0f);
                const float opacity = foam ? v.river_foam * std::clamp(v.depth / 5, 0.0f, 1.0f) :
                    merge * std::clamp(0.62f + v.depth * 0.026f, 0.62f, 0.89f);
                chunk.river.push_back({chunk.vertices.size(), v.uv, v.downstream, opacity, second, foam});
                return SDL_Vertex{{}, {0.91f, 0.95f, 0.98f, opacity}, {}};
            }, river);
        }
    };
    add_current(false);
    if (std::ranges::any_of(wet, [](const auto& v) { return v.river_foam > 0; })) add_current(true);
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

void collect(const fs::path& dir, const fs::path& relative_to, const std::string& extension, std::vector<fs::path>& out) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file() && lower(it->path().extension().string()) == extension) {
            out.push_back(fs::relative(it->path(), relative_to, ec));
        }
    }
}

void sort_paths(std::vector<fs::path>& paths) {
    std::sort(paths.begin(), paths.end(),
              [](const fs::path& a, const fs::path& b) { return lower(a.generic_string()) < lower(b.generic_string()); });
}

bool same_camera(const Camera& a, const Camera& b) {
    return a.isometric == b.isometric && a.zoom == b.zoom && a.center.x == b.center.x && a.center.y == b.center.y &&
           a.width == b.width && a.height == b.height;
}

}  // namespace

MapView::MapView(SDL_Renderer* renderer, SDL_Window* window, const fs::path& game_folder)
    : renderer_(renderer), window_(window), game_folder_(game_folder), music_(game_folder), speech_(game_folder), hud_(renderer), objects_(renderer) {
    load_preferences();
    island_files_.root = game_folder / "Scenes" / "Islands";
    collect(island_files_.root, island_files_.root, ".scp", island_files_.paths);
    sort_paths(island_files_.paths);

    // Scenarios: Scenes/ and the translated ones in Languages/<language>/Scenes/.
    scenario_files_.root = game_folder;
    collect(game_folder / "Scenes", game_folder, ".sze", scenario_files_.paths);
    std::error_code ec;
    for (fs::directory_iterator it(game_folder / "Languages", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory()) collect(it->path() / "Scenes", game_folder, ".sze", scenario_files_.paths);
    }
    sort_paths(scenario_files_.paths);
    SDL_Log("Map viewer: %zu island files, %zu scenarios", island_files_.paths.size(), scenario_files_.paths.size());
}

void MapView::update_audio(bool active) {
    if (preferences_dirty_ && SDL_GetTicks() - preferences_changed_at_ >= 500) store_preferences();
    const bool playing = active && playing_scenario();
    music_.update(playing);
    speech_.update(playing);
}

void MapView::configure(const MapViewSettings& settings) {
    save_path_ = settings.save;
    pending_build_ = settings.build;
    pending_play_ = settings.play_seconds;
    settings_ = settings;
    camera_.zoom = zoom_range().clamp(camera_.zoom);
    preview_time_ms_.reset();
    camera_.isometric = settings.isometric;
    relief_ = settings.relief;
    objects_on_ = settings.objects;
    objects_.set_time(settings.time_ms);
    camera_.rotation = settings.rotation & 3;
}

void MapView::set_playing(bool playing) {
    settings_.play = playing;
    camera_.zoom = zoom_range().clamp(camera_.zoom);
}

void MapView::load_textures() {
    textures_loaded_ = true;
    objects_.load(game_folder_ / "Anlagen.dat", game_folder_ / "Anlagen.addon");
    objects_.load_figures(game_folder_ / "Figuren.dat");
    hud_.load(game_folder_);
    object_ids_ = objects_.object_ids();
    try {
        bgruppen_ = assets::load_bgruppen(game_folder_ / "Data" / "BGruppen.dat");
    } catch (const std::exception& error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "BGruppen.dat: %s", error.what());
    }
    try {
        texts_ = assets::TextFile::load(texts_file(game_folder_));
    } catch (const std::exception& error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "texts: %s", error.what());
    }
    try {
        const auto felder = assets::GfxFile::load(game_folder_ / "Textures" / "Felder.tex");
        const auto count = static_cast<int>(felder.textures().size());
        // A square atlas, so a texture's slot has the same size in u and v.
        const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count + 2))));
        const int size = columns * kTextureSize;
        const int max_size = static_cast<int>(
            SDL_GetNumberProperty(SDL_GetRendererProperties(renderer_), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0));
        if (max_size > 0 && size > max_size) {
            throw std::runtime_error("terrain atlas " + std::to_string(size) + " px is larger than the renderer's maximum " +
                                     std::to_string(max_size));
        }
        assets::RgbaImage atlas;
        atlas.width = size;
        atlas.height = size;
        atlas.pixels.assign(static_cast<std::size_t>(size) * static_cast<std::size_t>(size), assets::Rgba{});
        for (int i = 0; i < count; ++i) {
            const auto& ref = felder.textures()[static_cast<std::size_t>(i)];
            if (ref.header.width != kTextureSize || ref.header.height != kTextureSize) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Felder.tex texture %u is %ux%u, skipped", ref.id,
                            ref.header.width, ref.header.height);
                continue;
            }
            const auto image = felder.decode_rgba(static_cast<std::size_t>(i));
            const int ax = (i % columns) * kTextureSize;
            const int ay = (i / columns) * kTextureSize;
            for (int y = 0; y < kTextureSize; ++y) {
                std::copy_n(image.pixels.begin() + y * kTextureSize, kTextureSize, atlas.pixels.begin() + (ay + y) * size + ax);
            }
            slots_[static_cast<std::uint16_t>(ref.id)] =
                Slot{static_cast<float>(ax) / static_cast<float>(size), static_cast<float>(ay) / static_cast<float>(size)};
            double r = 0, g = 0, b = 0;
            for (const auto& p : image.pixels) {
                r += p.r;
                g += p.g;
                b += p.b;
            }
            const double n = static_cast<double>(image.pixels.size());
            mean_colours_[static_cast<std::uint16_t>(ref.id)] =
                assets::Rgba{static_cast<std::uint8_t>(r / n), static_cast<std::uint8_t>(g / n), static_cast<std::uint8_t>(b / n), 255};
            if (ref.id == assets::kSeaTexture) {
                const int water_x = count % columns * kTextureSize;
                const int water_y = count / columns * kTextureSize;
                moving_water_ = {static_cast<float>(water_x + kWaterGutter) / static_cast<float>(size),
                                 static_cast<float>(water_y + kWaterGutter) / static_cast<float>(size)};
                const int foam_x = (count + 1) % columns * kTextureSize;
                const int foam_y = (count + 1) / columns * kTextureSize;
                water_foam_ = {static_cast<float>(foam_x + kWaterGutter) / static_cast<float>(size),
                               static_cast<float>(foam_y + kWaterGutter) / static_cast<float>(size)};
                water_period_ = static_cast<float>(kWaterTile) / static_cast<float>(size);
                for (int y = 0; y < kTextureSize; ++y) {
                    const int sy = (y + kWaterTile - kWaterGutter) % kWaterTile * (kTextureSize / 2) / kWaterTile;
                    for (int x = 0; x < kTextureSize; ++x) {
                        const int sx = (x + kWaterTile - kWaterGutter) % kWaterTile * (kTextureSize / 2) / kWaterTile;
                        const auto pixel = image.pixels[static_cast<std::size_t>(sy * kTextureSize + sx)];
                        atlas.pixels[static_cast<std::size_t>((water_y + y) * size + water_x + x)] = pixel;
                        const int opacity = std::clamp((static_cast<int>(pixel.b) - 124) * 24, 0, 248);
                        atlas.pixels[static_cast<std::size_t>((foam_y + y) * size + foam_x + x)] =
                            {232, 243, 249, static_cast<std::uint8_t>(opacity)};
                    }
                }
                sea_color_ = SDL_FColor{static_cast<float>(r / n / 255), static_cast<float>(g / n / 255), static_cast<float>(b / n / 255), 1};
            }
        }
        slot_size_ = static_cast<float>(kTextureSize) / static_cast<float>(size);
        atlas_ = make_texture(renderer_, atlas, SDL_SCALEMODE_LINEAR);
        SDL_Log("Terrain atlas: %zu textures, %dx%d (renderer maximum %d)", slots_.size(), size, size, max_size);
    } catch (const std::exception& error) {
        error_ = std::string("Felder.tex: ") + error.what();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error_.c_str());
    }
}

void MapView::enter(MapSource source, const std::string& start_file) {
    SDL_SetRenderLogicalPresentation(renderer_, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    if (!textures_loaded_) load_textures();
    const bool switched = source != source_;
    source_ = source;
    Files& list = files();
    if (list.paths.empty()) {
        islands_.clear();
        meshes_.clear();
        objects_.set_islands(islands_);
        info_.clear();
        return;
    }
    std::size_t index = list.current;
    if (!start_file.empty()) {
        std::string wanted = lower(fs::path(start_file).generic_string());
        if (source == MapSource::Islands && wanted.starts_with("scenes/islands/")) wanted = wanted.substr(15);
        bool found = false;
        for (std::size_t i = 0; i < list.paths.size(); ++i) {
            const std::string candidate = lower(list.paths[i].generic_string());
            // Scenarios may also be named without their folder, e.g. "S01_01_01.sze".
            if (candidate == wanted || (source == MapSource::Scenarios && lower(list.paths[i].filename().string()) == wanted)) {
                index = i;
                found = true;
            }
        }
        if (!found) SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s not found", start_file.c_str());
    }
    if (!list.loaded || index != list.current || switched) {
        list.current = index;
        list.loaded = true;
        open_current();
    }
}

void MapView::open_current() {
    close_save_browser();
    speech_.clear();
    const Uint64 started = SDL_GetTicksNS();
    actions_.clear();
    unlocked_.clear();
    economy_ = {};
    economy_.economy_rules = assets::EconomyRules::Shipyards;
    finish_ship_name(false);
    overboard_confirm_ = -1;
    ship_types_ = objects_.ship_types();
    research_page_ = 0;
    research_filter_ = 0;
    research_cursor_.reset();
    research_drawn_stamp_.reset();
    research_drawn_topics_.clear();
    research_escape_held_ = false;
    shipyard_escape_held_ = false;
    shipyard_view_key_.reset();
    shipyard_drawn_.reset();
    shipyard_figure_ = 0;
    ship_route_escape_held_ = false;
    player_drawn_stamp_.reset();
    player_drawn_rows_.clear();
    player_cursor_ = {};
    last_step_ = {};
    last_illness_focus_.reset();
    last_mine_focus_.reset();
    ore_alert_until_ = 0;
    plant_islands_changed_.clear();
    unlogged_seconds_ = 0;
    autosave_period_ = 0;
    clock_carry_ = 0;
    dragging_ = false;
    road_drag_.reset();
    area_drag_.reset();
    minimap_drag_window_.reset();
    Files& list = files();
    const fs::path path = list.root / list.paths[list.current];
    islands_.clear();
    status_island_ = -1;
    status_city_ = -1;
    status_population_stamp_.reset();
    hover_.reset();
    hover_fertility_.reset();
    meshes_.clear();
    units_.clear();
    trade_route_editor_.reset();
    cities_.clear();
    players_.clear();
    borders_.clear();
    summaries_.clear();
    selected_building_.reset();
    house_details_ = false;
    building_picture_.reset();
    ware_names_.clear();
    select_city(-1);
    selected_unit_ = -1;
    ship_cargo_ = {};
    units_before_.clear();
    error_.clear();
    substituted_ = 0;
    whole_world_ = false;
    try {
        if (source_ == MapSource::Islands) {
            islands_.push_back(assets::load_island(path));
            islands_.back().x = 0;
            islands_.back().y = 0;
            world_width_ = islands_.back().width;
            world_height_ = islands_.back().height;
        } else {
            auto scenario = assets::load_scenario(path);
            units_ = std::move(scenario.units);
            for (auto& unit : units_) {
                if (unit.kind == assets::UnitKind::Ship) unit.speed = objects_.relative_speed(unit.figure, assets::kSmallTrader);
            }
            cities_ = std::move(scenario.cities);
            players_ = std::move(scenario.players);
            ware_names_ = texts_ ? assets::ware_display_names(scenario.ware_types, *texts_) : scenario.ware_types;
            ware_types_ = scenario.ware_types;
            ware_icon_.assign(scenario.ware_types.size(), -1);
            for (std::size_t w = 0, next = 0; w < scenario.ware_types.size(); ++w) {
                if (scenario.ware_types[w] != "UNUSED") ware_icon_[w] = static_cast<int>(next++);
            }
            world_width_ = scenario.width;
            world_height_ = scenario.height;
            whole_world_ = true;
            islands_ = std::move(scenario.islands);
            // Links to *_dummy templates: the game picks a random island of that climate and size.
            // We take one of them, the same each time (our choice, not the game's).
            for (const auto& link : scenario.links) {
                const std::string folder = assets::link_climate_folder(link);
                char tag[32];
                std::snprintf(tag, sizeof tag, "_%03dx%03d_", link.width, link.height);
                std::vector<const fs::path*> candidates;
                for (const auto& p : island_files_.paths) {
                    const std::string name = lower(p.filename().string());
                    if (lower(p.parent_path().filename().string()) == folder && name.find(tag) != std::string::npos &&
                        name.find("dummy") == std::string::npos) {
                        candidates.push_back(&p);
                    }
                }
                if (candidates.empty()) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "no island for link %s", link.path.c_str());
                    continue;
                }
                const auto hash = static_cast<std::size_t>(link.x) * 73856093u ^ static_cast<std::size_t>(link.y) * 19349663u;
                auto island = assets::load_island(island_files_.root / *candidates[hash % candidates.size()]);
                island.x = link.x;
                island.y = link.y;
                islands_.push_back(std::move(island));
                ++substituted_;
            }
        }
    } catch (const std::exception& error) {
        error_ = error.what();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error.what());
        islands_.clear();
    }
    const Uint64 loaded = SDL_GetTicksNS();
    build_meshes();
    objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
    objects_.set_ambient(islands_, cities_);
    if (objects_.flag_count()) {
        SDL_Log("%zu flags in a player's colour, %zu of them outside every city's territory", objects_.flag_count(),
                objects_.ownerless_flags());
    }
    SDL_Log("Map loaded in %.0f ms, meshes and objects in %.0f ms", static_cast<double>(loaded - started) / 1e6,
            static_cast<double>(SDL_GetTicksNS() - loaded) / 1e6);

    int max_height = 0;
    for (auto& island : islands_) {
        assets::prepare_ore_reserves(island);
        for (const auto h : island.heights) max_height = std::max(max_height, static_cast<int>(h));
    }
    if (source_ == MapSource::Islands && islands_.size() == 1) {
        info_ = std::to_string(world_width_) + "x" + std::to_string(world_height_) + "  " +
                assets::climate_name(islands_[0].climate) + "  heights 0.." + std::to_string(max_height);
    } else {
        info_ = "world " + std::to_string(world_width_) + "x" + std::to_string(world_height_) + "  " +
                std::to_string(islands_.size()) + " islands" +
                (substituted_ ? " (" + std::to_string(substituted_) + " random, our pick)" : "");
    }
    std::size_t buildings = 0;
    for (const auto& island : islands_) buildings += island.buildings.size();
    info_ += "  " + std::to_string(objects_.object_count()) + " objects (" + std::to_string(buildings) + " built)" +
             (objects_.unit_count() ? "  " + std::to_string(objects_.unit_count()) + " ships/soldiers" : "") +
             (cities_.empty() ? "" : "  " + std::to_string(cities_.size()) + " cities") +
             (objects_.unknown_count() ? "  " + std::to_string(objects_.unknown_count()) + " unknown" : "") +
             (missing_ ? "  " + std::to_string(missing_) + " fields without graphic" : "");
    SDL_Log("%s: %s", list.paths[list.current].generic_string().c_str(), info_.c_str());
    build_borders();
    // The scenario's houses are full when it opens (economy.hpp).
    if (source_ == MapSource::Scenarios) {
        assets::settle(economy_, world(), object_lookup());
        for (const auto& entry : economy_.inhabitants) last_step_.inhabitants += entry.second;
    }
    summarise_cities();
    build_world_map();
    // --city NAME: select it and, unless --center says otherwise, look at it.
    if (settings_.city) {
        for (std::size_t i = 0; i < cities_.size(); ++i) {
            if (lower(cities_[i].name) == lower(*settings_.city)) {
                select_city(static_cast<int>(i));
                if (!settings_.center) settings_.center = Point{static_cast<float>(cities_[i].x) + 0.5f, static_cast<float>(cities_[i].y) + 0.5f};
            }
        }
        if (selected_city_ < 0) SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "no city \"%s\" here", settings_.city->c_str());
        settings_.city.reset();
    }
    // Playing, without --center: look at the player's first city, or, before founding one, at the
    // player's first ship.
    if (settings_.play && !settings_.center && source_ == MapSource::Scenarios) {
        const int human = assets::human_player(players_);
        if (human >= 0) {
            const int number = players_[static_cast<std::size_t>(human)].number;
            for (const auto& city : cities_) {
                if (city.player == number && !settings_.center) settings_.center = Point{static_cast<float>(city.x) + 0.5f, static_cast<float>(city.y) + 0.5f};
            }
            for (const auto& unit : units_) {
                if (unit.kind == assets::UnitKind::Ship && unit.player == number && !settings_.center) settings_.center = Point{unit.x, unit.y};
            }
            if (settings_.center && !settings_.zoom) settings_.zoom = 12.0f;
        }
    }
    fit();
    if (pending_build_) {
        // --build TAB,BUTTON,TURN: the build menu open at that button.
        update_screen_size();
        if (!build_) toggle_build();
        if (build_ && (*pending_build_)[0] < 0) {
            build_->demolish = true;  // --build -1: demolishing
        } else if (build_ && static_cast<std::size_t>((*pending_build_)[0]) < build_menu_.size()) {
            build_->rotation = (*pending_build_)[2] & 3;
            select_build_button((*pending_build_)[0], (*pending_build_)[1]);
        }
        pending_build_.reset();
    }
}

void MapView::build_borders() {
    borders_.clear();
    borders_cities_ = cities_.size();
    for (std::size_t ci = 0; ci < cities_.size(); ++ci) {
        const auto& city = cities_[ci];
        if (city.island < 0 || static_cast<std::size_t>(city.island) >= islands_.size()) continue;
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        const auto owned = [&](int fx, int fy) { return city.owns(fx, fy); };
        // HEIGHT is the height of a field's top-left corner (see the README); corners beyond the
        // island take the nearest field's.
        const auto corner = [&](int cx, int cy) {
            return static_cast<float>(island.height_at(std::clamp(cx, 0, island.width - 1), std::clamp(cy, 0, island.height - 1)));
        };
        const auto edge = [&](int ax, int ay, int bx, int by) {
            borders_.push_back(Border{static_cast<float>(island.x + ax), static_cast<float>(island.y + ay), corner(ax, ay),
                                      static_cast<float>(island.x + bx), static_cast<float>(island.y + by), corner(bx, by),
                                      static_cast<int>(ci)});
        };
        for (const auto& block : city.territory) {
            for (int bit = 0; bit < 64; ++bit) {
                if (!((block.mask >> bit) & 1)) continue;
                const int fx = block.x + bit % 8;
                const int fy = block.y + bit / 8;
                if (!owned(fx, fy - 1)) edge(fx, fy, fx + 1, fy);
                if (!owned(fx, fy + 1)) edge(fx, fy + 1, fx + 1, fy + 1);
                if (!owned(fx - 1, fy)) edge(fx, fy, fx, fy + 1);
                if (!owned(fx + 1, fy)) edge(fx + 1, fy, fx + 1, fy + 1);
            }
        }
    }
}

int MapView::city_colour(const assets::City& city) const {
    for (const auto& player : players_) {
        if (player.number == city.player) return player.colour_or_default();
    }
    return city.player % static_cast<int>(assets::kPlayerColours.size());
}

int MapView::city_at(float sx, float sy) const {
    const Point w = camera_.to_world(sx, sy);
    const int x = static_cast<int>(std::floor(w.x));
    const int y = static_cast<int>(std::floor(w.y));
    for (std::size_t i = 0; i < cities_.size(); ++i) {
        const auto& city = cities_[i];
        if (city.island < 0) continue;
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        if (city.owns(x - island.x, y - island.y)) return static_cast<int>(i);
    }
    return -1;
}

// The territories' edges as lines in their owner's colour, the selected city's brighter and wider.
void MapView::draw_borders(float ui, float lift) {
    if (!borders_on_ || borders_.empty()) return;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    for (const auto& b : borders_) {
        const Point p = camera_.to_screen(b.x0, b.y0, b.h0 * lift);
        const Point q = camera_.to_screen(b.x1, b.y1, b.h1 * lift);
        if (std::max(p.x, q.x) < 0 || std::min(p.x, q.x) > camera_.width || std::max(p.y, q.y) < 0 ||
            std::min(p.y, q.y) > camera_.height) {
            continue;
        }
        const bool selected = b.city == selected_city_;
        const float half = (selected ? 1.5f : 1.0f) * ui;
        const float dx = q.x - p.x;
        const float dy = q.y - p.y;
        const float length = std::sqrt(dx * dx + dy * dy);
        if (length <= 0) continue;
        const float nx = -dy / length * half;
        const float ny = dx / length * half;
        const auto& c = assets::kPlayerColours[static_cast<std::size_t>(city_colour(cities_[static_cast<std::size_t>(b.city)]))];
        const SDL_FColor colour{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, selected ? 1.0f : 0.7f};
        const auto base = static_cast<int>(vertices.size());
        vertices.push_back(SDL_Vertex{{p.x + nx, p.y + ny}, colour, {0, 0}});
        vertices.push_back(SDL_Vertex{{q.x + nx, q.y + ny}, colour, {0, 0}});
        vertices.push_back(SDL_Vertex{{q.x - nx, q.y - ny}, colour, {0, 0}});
        vertices.push_back(SDL_Vertex{{p.x - nx, p.y - ny}, colour, {0, 0}});
        for (const int k : {0, 1, 2, 0, 2, 3}) indices.push_back(base + k);
    }
    if (!vertices.empty()) {
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(renderer_, nullptr, vertices.data(), static_cast<int>(vertices.size()), indices.data(),
                           static_cast<int>(indices.size()));
    }
}

void MapView::summarise_cities() {
    summaries_.assign(cities_.size(), CitySummary{});
    // Streets, walls, squares, ornaments, market stalls, ruins and nature are left out of the list.
    static const std::set<std::string, std::less<>> kLeftOut = {
        "STRASSE", "PLATZ", "MAUER", "MAUERUP", "TOR", "ZAUN", "ZIERDE", "RUINE", "RAMPE", "RAMPEHIGH", "RAMPELOW",
        "BRUECKE", "PIER", "MARKTSTAND", "DENKMAL", "ROHSTOFF", "ROHSTWACHS", "ROHSTDUERR", "FELSEN", "KLIPPE",
        "STEIN", "FLUSS", "WASSERFALL", "MEER", "UNUSED"};
    static const std::array<const char*, 5> kClasses = {"PIONIER", "SIEDLER", "BUERGER", "KAUFLEUTE", "ARISTOKRATEN"};
    for (std::size_t ci = 0; ci < cities_.size(); ++ci) {
        const auto& city = cities_[ci];
        if (city.island < 0) continue;
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        // A building's id from its first field.
        std::map<std::pair<int, int>, std::uint16_t> at;
        for (const auto& b : island.buildings) at.try_emplace({b.x, b.y}, b.id);
        auto& summary = summaries_[ci];
        std::map<std::string, int> counts;
        for (const auto& building : city.buildings) {
            ++summary.total;
            if (building.warehouse) ++summary.warehouses;
            const auto it = at.find({building.x, building.y});
            const auto* info = it == at.end() ? nullptr : objects_.object(it->second);
            if (!info) continue;
            const auto cls = std::find(kClasses.begin(), kClasses.end(), info->kind);
            if (cls != kClasses.end()) {
                ++summary.houses[static_cast<std::size_t>(cls - kClasses.begin())];
                continue;
            }
            if (kLeftOut.count(info->kind)) continue;
            std::string name = info->title;
            if (texts_) {
                if (const auto text = texts_->entry("ANLAGEN", static_cast<int>(info->id))) name = *text;
            }
            ++counts[name];
        }
        summary.buildings.assign(counts.begin(), counts.end());
        std::stable_sort(summary.buildings.begin(), summary.buildings.end(),
                         [](const auto& a, const auto& b) { return a.second > b.second; });
    }
}

// The selected city in a box at the right: owner and territory, then its stock and trade beside its
// houses and buildings.
void MapView::draw_city_panel(float ui, float top) {
    if (selected_city_ < 0 || static_cast<std::size_t>(selected_city_) >= cities_.size()) return;
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    const auto& c = assets::kPlayerColours[static_cast<std::size_t>(city_colour(city))];
    const assets::Player* owner = nullptr;
    for (const auto& player : players_) {
        if (player.number == city.player) owner = &player;
    }
    int fields = 0;
    for (const auto& block : city.territory) fields += std::popcount(block.mask);
    const auto ware = [&](int id) {
        return static_cast<std::size_t>(id) < ware_names_.size() ? ware_names_[static_cast<std::size_t>(id)] : std::to_string(id);
    };
    struct Line {
        std::string text;
        SDL_Color colour;
    };
    std::vector<Line> head;
    head.push_back({city.name, SDL_Color{c.r, c.g, c.b, 255}});
    std::string who = owner ? (!owner->name.empty() ? owner->name : owner->alias) : "player " + std::to_string(city.player);
    if (owner) {
        const char* kind = owner->kind == 8 ? "human" : owner->kind == 11 || owner->kind == 12 ? "computer" : owner->people.c_str();
        who += std::string(" (") + kind + ", " + c.name + (owner->colour < 0 ? ", our pick" : "") + ")";
    }
    head.push_back({"Owner: " + who, kWhite});
    head.push_back({"Territory: " + std::to_string(fields) + " fields", kWhite});

    std::vector<Line> left;
    left.push_back({"In stock:", kGold});
    for (std::size_t w = 0; w < city.stock.size(); ++w) {
        if (city.stock[w] > 0) left.push_back({"  " + ware(static_cast<int>(w)) + "  " + std::to_string(city.stock[w]) + " t", kWhite});
    }
    if (left.size() == 1) left.push_back({"  nothing", kGrey});
    for (const auto* list : {&city.sells, &city.buys}) {
        if (list->empty()) continue;
        left.push_back({list == &city.sells ? "Sells:" : "Buys:", kGold});
        for (const auto& entry : *list) left.push_back({"  " + ware(entry.ware), kWhite});
    }

    std::vector<Line> right;
    if (static_cast<std::size_t>(selected_city_) < summaries_.size()) {
        const auto& summary = summaries_[static_cast<std::size_t>(selected_city_)];
        right.push_back({"Buildings: " + std::to_string(summary.total) +
                             (summary.warehouses ? " (" + std::to_string(summary.warehouses) + " with a warehouse)" : ""),
                         kGold});
        static const std::array<const char*, 5> kClassNames = {"pioneers", "settlers", "citizens", "merchants", "aristocrats"};
        for (std::size_t k = 0; k < summary.houses.size(); ++k) {
            if (summary.houses[k]) right.push_back({"  Houses of " + std::string(kClassNames[k]) + "  " + std::to_string(summary.houses[k]), kWhite});
        }
        // As many of the others as the stock column is long (at least 12).
        const std::size_t room = std::max<std::size_t>(12, left.size() > right.size() ? left.size() - right.size() : 0);
        for (std::size_t i = 0; i < summary.buildings.size() && i < room; ++i) {
            const auto& [name, count] = summary.buildings[i];
            right.push_back({"  " + name + "  " + std::to_string(count), kWhite});
        }
        if (summary.buildings.size() > room) right.push_back({"  and " + std::to_string(summary.buildings.size() - room) + " more kinds", kGrey});
    }

    const float scale = ui;
    const float line = kGlyph * scale + 4 * ui;
    const float pad = 8 * ui;
    const auto widest = [&](const std::vector<Line>& lines) {
        float w = 0;
        for (const auto& l : lines) w = std::max(w, text_width(l.text, scale));
        return w;
    };
    const float left_w = widest(left);
    const float columns_w = left_w + (right.empty() ? 0 : 3 * pad + widest(right));
    const float width = std::max(widest(head), columns_w);
    const float rows = static_cast<float>(head.size() + 1 + std::max(left.size(), right.size()));
    const SDL_FRect box{camera_.width - width - 3 * pad, top, width + 2 * pad, line * rows + 2 * pad};
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 10, 16, 28, 200);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
    SDL_RenderRect(renderer_, &box);
    float y = box.y + pad;
    for (const auto& l : head) {
        draw_text(renderer_, box.x + pad, y, scale, l.colour, l.text);
        y += line;
    }
    y += line;
    for (std::size_t i = 0; i < std::max(left.size(), right.size()); ++i) {
        if (i < left.size()) draw_text(renderer_, box.x + pad, y, scale, left[i].colour, left[i].text);
        if (i < right.size()) draw_text(renderer_, box.x + pad + left_w + 3 * pad, y, scale, right[i].colour, right[i].text);
        y += line;
    }
}

void MapView::build_meshes() {
    missing_ = 0;
    meshes_.clear();
    meshes_.resize(islands_.size());
    for (std::size_t i = 0; i < islands_.size(); ++i) {
        build_mesh(islands_[i], meshes_[i]);
        meshes_[i].island = static_cast<int>(i);
    }
    // Islands back to front (they do not overlap; their middles decide).
    std::vector<std::size_t> order(meshes_.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const auto& ma = meshes_[a];
        const auto& mb = meshes_[b];
        return 2 * (ma.x + ma.y) + ma.width + ma.height < 2 * (mb.x + mb.y) + mb.width + mb.height;
    });
    std::vector<Mesh> sorted;
    sorted.reserve(meshes_.size());
    for (const auto i : order) sorted.push_back(std::move(meshes_[i]));
    meshes_ = std::move(sorted);
    ++generation_;
}

void MapView::build_mesh(const assets::Island& island, Mesh& mesh) {
    constexpr int kChunk = 32;
    const int w = island.width;
    const int h = island.height;
    mesh.x = island.x;
    mesh.y = island.y;
    mesh.width = w;
    mesh.height = h;
    mesh.chunks.clear();
    const int cw = w + 1;
    std::vector<float> heights(static_cast<std::size_t>((w + 1) * (h + 1)));
    std::vector<float> light(heights.size());
    for (int cy = 0; cy <= h; ++cy) {
        for (int cx = 0; cx <= w; ++cx) {
            const auto at = static_cast<std::size_t>(cy * cw + cx);
            heights[at] = assets::corner_height(island, cx, cy);
            light[at] = assets::corner_light(island, cx, cy);
        }
    }
    const bool animated_water = water_period_ > 0;
    const auto coastal = assets::coastal_corners(w, h, heights);
    const bool effects = objects_.waterways() && animated_water && !island.waterways.empty();
    const auto rivers = effects ? assets::river_surface(island, heights, coastal) : std::vector<assets::RiverCorner>{};
    const auto surf = effects ? coastal_foam(island) : std::vector<float>{};
    const int chunks_x = (w + kChunk - 1) / kChunk;
    const int chunks_y = (h + kChunk - 1) / kChunk;
    // Back to front in the view's turn: chunks by the depth of their middle, fields inside a chunk
    // by theirs (relief makes nearer fields cover farther ones).
    std::vector<std::pair<int, int>> chunk_order;
    for (int ky = 0; ky < chunks_y; ++ky) {
        for (int kx = 0; kx < chunks_x; ++kx) chunk_order.emplace_back(kx, ky);
    }
    const auto field_depth = [&](float fx, float fy) { return camera_.depth(fx, fy); };
    std::stable_sort(chunk_order.begin(), chunk_order.end(), [&](const auto& a, const auto& b) {
        return field_depth(static_cast<float>(a.first) + 0.5f, static_cast<float>(a.second) + 0.5f) <
               field_depth(static_cast<float>(b.first) + 0.5f, static_cast<float>(b.second) + 0.5f);
    });
    std::vector<std::pair<int, int>> fields;
    for (const auto& [kx, ky] : chunk_order) {
        {
            const int fx0 = kx * kChunk;
            const int fy0 = ky * kChunk;
            const int fx1 = std::min(w, fx0 + kChunk);
            const int fy1 = std::min(h, fy0 + kChunk);
            Chunk chunk;
            chunk.x0 = static_cast<float>(mesh.x + fx0);
            chunk.y0 = static_cast<float>(mesh.y + fy0);
            chunk.x1 = static_cast<float>(mesh.x + fx1);
            chunk.y1 = static_cast<float>(mesh.y + fy1);
            fields.clear();
            for (int y = fy0; y < fy1; ++y) {
                for (int x = fx0; x < fx1; ++x) fields.emplace_back(x, y);
            }
            std::stable_sort(fields.begin(), fields.end(), [&](const auto& a, const auto& b) {
                return field_depth(static_cast<float>(a.first), static_cast<float>(a.second)) <
                       field_depth(static_cast<float>(b.first), static_cast<float>(b.second));
            });
            {
                for (const auto& [x, y] : fields) {
                    const auto cell = assets::terrain_cell(island, x, y);
                    const auto slot = slots_.find(cell.texture);
                    if (!cell.valid || slot == slots_.end()) {
                        ++missing_;
                        continue;
                    }
                    const auto uvs = assets::cell_uvs(cell, kInset);
                    const int corner_x[4] = {x, x + 1, x + 1, x};
                    const int corner_y[4] = {y, y, y + 1, y + 1};
                    const auto base = static_cast<int>(chunk.vertices.size());
                    std::array<WaterVertex, 4> field{};
                    bool wet = false;
                    bool shallow = false;
                    bool breaks = false;
                    const bool open_water = island.gfx_at(x, y) == 0 && animated_water;
                    const int column = (island.x + x) % 3, row = (island.y + y) % 3;
                    for (std::size_t i = 0; i < field.size(); ++i) {
                        const auto at = static_cast<std::size_t>(corner_y[i] * cw + corner_x[i]);
                        const float l = relief_ ? light[at] : 1.0f;
                        const SDL_Vertex vertex{{}, {l, l, l, 1},
                            {slot->second.u + uvs[i].u * slot_size_, slot->second.v + uvs[i].v * slot_size_}};
                        const float wx = static_cast<float>(mesh.x + corner_x[i]);
                        const float wy = static_cast<float>(mesh.y + corner_y[i]);
                        const float bed = heights[at];
                        const auto river = rivers.empty() ? assets::RiverCorner{} : rivers[at];
                        const float coast = animated_water && coastal[at] ? assets::kShallowHeight - bed :
                                            std::min(-4.0f, assets::kShallowHeight - bed);
                        // The last submerged stretch uses the coastal surface itself.
                        const float depth = coast > 0 ? std::min(river.level - bed, bed - 12) : river.level - bed;
                        wet |= depth > 0;
                        shallow |= coast > 0;
                        const float foam = surf.empty() ? 0 : surf[at];
                        breaks |= foam > 0 && coast > 0;
                        const int u = column + corner_x[i] - x;
                        const int v = row + corner_y[i] - y;
                        field[i] = {wx, wy, bed, depth, coast, river.foam,
                                    foam, vertex,
                                    {static_cast<float>(u) / 3, static_cast<float>(v) / 3},
                                    {river.flow_x, river.flow_y}};
                    }
                    if (wet || breaks || (shallow && !open_water)) {
                        const float l = relief_ ? assets::kFlatLight : 1.0f;
                        add_water_triangle(chunk, {field[0], field[1], field[2]}, open_water, l);
                        add_water_triangle(chunk, {field[0], field[2], field[3]}, open_water, l);
                    } else {
                        for (const auto& v : field) {
                            if (open_water) chunk.sea.push_back({chunk.vertices.size(), v.uv});
                            chunk.vertices.push_back(v.ground);
                            chunk.world.insert(chunk.world.end(), {v.x, v.y, v.bed});
                        }
                        for (const int k : {0, 1, 2, 0, 2, 3}) chunk.indices.push_back(base + k);
                    }
                }
            }
            if (!chunk.vertices.empty()) mesh.chunks.push_back(std::move(chunk));
        }
    }
}

SDL_FPoint MapView::water_uv(float u, float v) const {
    return {moving_water_.u + u * water_period_, moving_water_.v + v * water_period_};
}

void MapView::draw_open_sea(std::uint64_t time) {
    // The sea texture's 3x3 cells cover 3x3 fields, aligned to the world like the far sea of the
    // islands (terrain_cell), so the islands' rectangles of open water join it without a seam.
    if (sea_generation_ != generation_) {
        sea_generation_ = generation_;
        sea_vertices_.clear();
        sea_indices_.clear();
        sea_samples_.clear();
        const float light = relief_ ? assets::kFlatLight : 1.0f;
        const SDL_FColor colour{light, light, light, 1};
        const float margin = camera_.zoom * 3;
        int begin_x = 0, begin_y = 0, end_x = world_width_, end_y = world_height_;
        if (!whole_world_) {
            // An island preview has no world boundary. Fill the visible sea around it.
            const Point corners[] = {camera_.to_world(0, 0), camera_.to_world(camera_.width, 0),
                                     camera_.to_world(camera_.width, camera_.height), camera_.to_world(0, camera_.height)};
            float min_x = corners[0].x, max_x = min_x, min_y = corners[0].y, max_y = min_y;
            for (const auto& p : corners) {
                min_x = std::min(min_x, p.x);
                max_x = std::max(max_x, p.x);
                min_y = std::min(min_y, p.y);
                max_y = std::max(max_y, p.y);
            }
            begin_x = 3 * static_cast<int>(std::floor(min_x / 3));
            begin_y = 3 * static_cast<int>(std::floor(min_y / 3));
            end_x = 3 * static_cast<int>(std::ceil(max_x / 3));
            end_y = 3 * static_cast<int>(std::ceil(max_y / 3));
        }
        for (int by = begin_y; by < end_y; by += 3) {
            for (int bx = begin_x; bx < end_x; bx += 3) {
                const float x0 = static_cast<float>(bx), y0 = static_cast<float>(by);
                const float x1 = static_cast<float>(std::min(bx + 3, end_x));
                const float y1 = static_cast<float>(std::min(by + 3, end_y));
                const Point p[4] = {camera_.to_screen(x0, y0), camera_.to_screen(x1, y0), camera_.to_screen(x1, y1),
                                    camera_.to_screen(x0, y1)};
                float min_x = p[0].x, max_x = p[0].x, min_y = p[0].y, max_y = p[0].y;
                for (const auto& q : p) {
                    min_x = std::min(min_x, q.x);
                    max_x = std::max(max_x, q.x);
                    min_y = std::min(min_y, q.y);
                    max_y = std::max(max_y, q.y);
                }
                if (max_x < -margin || max_y < -margin || min_x > camera_.width + margin || min_y > camera_.height + margin) continue;
                // A block cut by the world's edge shows only its part of the cells.
                const float u1 = (x1 - x0) / 3;
                const float v1 = (y1 - y0) / 3;
                const SDL_FPoint uv[4] = {water_uv(0, 0), water_uv(u1, 0), water_uv(u1, v1), water_uv(0, v1)};
                const auto base = static_cast<int>(sea_vertices_.size());
                for (int i = 0; i < 4; ++i) {
                    sea_samples_.push_back({sea_vertices_.size(), uv[i]});
                    sea_vertices_.push_back(SDL_Vertex{{p[i].x, p[i].y}, colour, uv[i]});
                }
                for (const int k : {0, 1, 2, 0, 2, 3}) sea_indices_.push_back(base + k);
            }
        }
    }
    if (!sea_indices_.empty()) {
        const float du = water_phase(time, kSeaScrollU) * water_period_;
        const float dv = water_phase(time, kSeaScrollV) * water_period_;
        for (const auto& sample : sea_samples_) {
            sea_vertices_[sample.vertex].tex_coord = {sample.uv.x + du, sample.uv.y + dv};
        }
        SDL_RenderGeometry(renderer_, atlas_.get(), sea_vertices_.data(), static_cast<int>(sea_vertices_.size()),
                           sea_indices_.data(), static_cast<int>(sea_indices_.size()));
    }
}

void MapView::step(int delta) {
    Files& list = files();
    if (list.paths.empty()) return;
    const auto count = static_cast<long>(list.paths.size());
    list.current = static_cast<std::size_t>(((static_cast<long>(list.current) + delta) % count + count) % count);
    open_current();
}

float MapView::lift_per_height() const { return relief_ ? kLiftPerHeight * relief_scale_ : 0.0f; }

void MapView::update_screen_size() {
    int w = 0;
    int h = 0;
    SDL_GetRenderOutputSize(renderer_, &w, &h);
    if (hud_active()) {
        layout_ = hud_.layout(static_cast<float>(w), static_cast<float>(h), SDL_GetWindowPixelDensity(window_));
        map_rect_ = layout_.map;
    } else {
        map_rect_ = SDL_FRect{0, 0, static_cast<float>(w), static_cast<float>(h)};
    }
    camera_.width = map_rect_.w;
    camera_.height = map_rect_.h;
}

void MapView::fit(bool keep_game_center) {
    if (world_width_ <= 0 || world_height_ <= 0) return;
    update_screen_size();
    const Point previous_center = camera_.center;
    const auto range = zoom_range();
    const float ww = static_cast<float>(world_width_);
    const float wh = static_cast<float>(world_height_);
    camera_.center = Point{ww / 2, wh / 2};
    camera_.zoom = 1;
    const Point corners[4] = {camera_.project(0, 0), camera_.project(ww, 0), camera_.project(ww, wh), camera_.project(0, wh)};
    float min_x = corners[0].x, max_x = corners[0].x, min_y = corners[0].y, max_y = corners[0].y;
    for (const auto& c : corners) {
        min_x = std::min(min_x, c.x);
        max_x = std::max(max_x, c.x);
        min_y = std::min(min_y, c.y);
        max_y = std::max(max_y, c.y);
    }
    const float top = hud_active() ? 10 : (kGlyph * ui_scale(window_) + 6) * 3 + 12;
    const float fit_zoom = std::min((camera_.width - 20) / (max_x - min_x), (camera_.height - top - 10) / (max_y - min_y));
    camera_.zoom = range.clamp(fit_zoom);
    if (keep_game_center && playing_scenario() && fit_zoom < range.min) {
        camera_.center = previous_center;
    } else {
        camera_.pan(0, top / 2);  // keep the map below the text lines
    }
    // An explicit camera from the command line (for screenshots), used once.
    if (settings_.zoom && !std::isnan(*settings_.zoom)) camera_.zoom = range.clamp(*settings_.zoom);
    if (settings_.center) camera_.center = *settings_.center;
    settings_.zoom.reset();
    settings_.center.reset();
}

void MapView::draw_terrain(Mesh& mesh, const Camera& camera, float lift, bool cache, std::uint64_t time) {
    const float sea_u = water_phase(time, kSeaScrollU);
    const float sea_v = water_phase(time, kSeaScrollV);
    const float current = water_phase(time, 1600);
    const float current_second = current < 0.5f ? current + 0.5f : current - 0.5f;
    const float blend = 0.5f + 0.5f * std::cos(current * 2 * std::numbers::pi_v<float>);
    const float swash = water_phase(time, 2000) * 2 * std::numbers::pi_v<float>;
    const float rise = camera.isometric ? kMaxHeight * lift * camera.zoom : 0;
    for (auto& chunk : mesh.chunks) {
        // Skip chunks off the screen (with room for the highest hills).
        const Point c[4] = {camera.to_screen(chunk.x0, chunk.y0), camera.to_screen(chunk.x1, chunk.y0),
                            camera.to_screen(chunk.x1, chunk.y1), camera.to_screen(chunk.x0, chunk.y1)};
        float min_x = c[0].x, max_x = c[0].x, min_y = c[0].y, max_y = c[0].y;
        for (const auto& q : c) {
            min_x = std::min(min_x, q.x);
            max_x = std::max(max_x, q.x);
            min_y = std::min(min_y, q.y);
            max_y = std::max(max_y, q.y);
        }
        if (max_x < 0 || max_y < 0 || min_x > camera.width || min_y - rise > camera.height) continue;
        if (!cache || chunk.generation != generation_) {
            chunk.generation = cache ? generation_ : 0;
            for (std::size_t i = 0; i < chunk.vertices.size(); ++i) {
                const Point p = camera.to_screen(chunk.world[i * 3], chunk.world[i * 3 + 1], chunk.world[i * 3 + 2] * lift);
                chunk.vertices[i].position = SDL_FPoint{p.x, p.y};
            }
        }
        for (const auto& sample : chunk.sea) {
            auto& vertex = chunk.vertices[sample.vertex];
            vertex.tex_coord = water_uv(sample.uv.x + sea_u, sample.uv.y + sea_v);
            if (sample.shore_alpha > 0) {
                const auto at = sample.vertex * 3;
                const float phase = swash + 0.37f * chunk.world[at] + 0.51f * chunk.world[at + 1] + 0.13f * chunk.world[at + 2];
                vertex.color.a = sample.shore_alpha * (0.95f + 0.15f * std::sin(phase));
            }
        }
        for (const auto& sample : chunk.surf) {
            auto& vertex = chunk.vertices[sample.vertex];
            vertex.tex_coord = {water_foam_.u + (sample.uv.x + sea_u) * water_period_,
                                water_foam_.v + (sample.uv.y + sea_v) * water_period_};
            const auto at = sample.vertex * 3;
            const float phase = swash + 0.51f * chunk.world[at] + 0.63f * chunk.world[at + 1];
            vertex.color.a = sample.shore_alpha * (0.53f + 0.43f * std::sin(phase));
        }
        for (const auto& sample : chunk.river) {
            auto& vertex = chunk.vertices[sample.vertex];
            const Slot& texture = sample.foam ? water_foam_ : moving_water_;
            // Shift samples against the velocity so the pattern itself travels downstream.
            // Two half-offset cycles crossfade at the resets and preserve the world-space texture scale.
            const float phase = sample.second ? current_second : current;
            vertex.tex_coord = {texture.u + (sample.uv.x + 0.5f - sample.downstream.x * phase / 3) * water_period_,
                                texture.v + (sample.uv.y + 0.5f - sample.downstream.y * phase / 3) * water_period_};
            const float second = sample.opacity * blend;
            vertex.color.a = sample.second ? second : (sample.opacity - second) / (1 - second);
        }
        SDL_RenderGeometry(renderer_, atlas_.get(), chunk.vertices.data(), static_cast<int>(chunk.vertices.size()),
                           chunk.indices.data(), static_cast<int>(chunk.indices.size()));
    }
}

void MapView::build_impostor(Mesh& mesh, const std::string& key) {
    mesh.impostor.reset();
    mesh.impostor_key = key;
    // A camera at kImpostorZoom looking at the island's middle.
    Camera cam;
    cam.isometric = camera_.isometric;
    cam.rotation = camera_.rotation;
    cam.zoom = kImpostorZoom;
    const float w = static_cast<float>(mesh.width);
    const float h = static_cast<float>(mesh.height);
    const Point c[4] = {cam.project(0, 0), cam.project(w, 0), cam.project(w, h), cam.project(0, h)};
    float min_x = c[0].x, max_x = c[0].x, min_y = c[0].y, max_y = c[0].y;
    for (const auto& q : c) {
        min_x = std::min(min_x, q.x);
        max_x = std::max(max_x, q.x);
        min_y = std::min(min_y, q.y);
        max_y = std::max(max_y, q.y);
    }
    const float lift = lift_per_height();
    const float top = kImpostorMargin + (cam.isometric ? kMaxHeight * lift * cam.zoom : 0);
    mesh.impostor_w = std::ceil(max_x - min_x + 2 * kImpostorMargin);
    mesh.impostor_h = std::ceil(max_y - min_y + top + kImpostorMargin);
    cam.width = mesh.impostor_w;
    cam.height = mesh.impostor_h;
    cam.center = Point{static_cast<float>(mesh.x) + w / 2, static_cast<float>(mesh.y) + h / 2};
    // The island's middle at (width / 2, top + half the island's height) in the picture.
    mesh.impostor_anchor = Point{mesh.impostor_w / 2, top + (max_y - min_y) / 2};
    cam.pan(0, mesh.impostor_anchor.y - mesh.impostor_h / 2);

    TexturePtr target(SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                                        static_cast<int>(mesh.impostor_w), static_cast<int>(mesh.impostor_h)));
    if (!target) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "island picture %gx%g: %s", static_cast<double>(mesh.impostor_w),
                    static_cast<double>(mesh.impostor_h), SDL_GetError());
        return;
    }
    SDL_Texture* previous = SDL_GetRenderTarget(renderer_);
    SDL_SetRenderTarget(renderer_, target.get());
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 0);
    SDL_RenderClear(renderer_);
    draw_terrain(mesh, cam, lift, false);
    if (objects_on_ && cam.isometric) {
        const auto simulation = settings_.play ? std::span<const assets::Island>{islands_} : std::span<const assets::Island>{};
        objects_.draw(cam, lift, mesh.island, std::nullopt, simulation);
    }
    SDL_SetRenderTarget(renderer_, previous);
    // The picture holds premultiplied colours (cleared to transparent black, objects premultiplied).
    SDL_SetTextureBlendMode(target.get(), SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureScaleMode(target.get(), SDL_SCALEMODE_LINEAR);
    mesh.impostor = std::move(target);
}

Screen MapView::handle(const SDL_Event& event) {
    const Screen self = source_ == MapSource::Islands ? Screen::Island : Screen::Scenario;
    if (handle_city_ware_search(event)) return self;
    if (handle_ship_orders(event) || handle_shipyard_keys(event)) return self;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
        click_status_bar(event.button.x, event.button.y)) return self;
    if (!dragging_ && !road_drag_ && !area_drag_ && !minimap_drag_window_) {
        if (handle_option_tabs(event) || handle_audio_slider(event)) return self;
    }
    if (handle_player_panel(event) || handle_city_list_keys(event) || handle_research_keys(event) || handle_ship_route_keys(event)) return self;
    if (audio_page_ == AudioPage::Music) {
        if (handle_music(event)) return self;
    } else if (audio_page_ == AudioPage::Speech) {
        if (handle_speech(event)) return self;
    } else if (save_browser_ && handle_save_browser(event)) {
        return self;
    }
    switch (event.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        mouse_x_ = event.button.x;
        mouse_y_ = event.button.y;
        if (road_drag_ || area_drag_) {
            if (event.button.button == SDL_BUTTON_RIGHT) {
                road_drag_.reset();
                area_drag_.reset();
            }
            break;
        }
        // The minimap's left corner can lie inside the main viewport.
        if ((event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) &&
            !minimap_drag_window_ && !dragging_ && hud_active() &&
            hud_.button_at(layout_, mouse_x_, mouse_y_, building_frame_visible()) == Hud::Button::None) {
            if (const auto point = from_world_map(mouse_x_, mouse_y_)) {
                if (event.button.button == SDL_BUTTON_LEFT) minimap_drag_window_ = minimap_window();
                camera_.center = *point;
                hover_.reset();
                break;
            }
        }
        if (minimap_drag_window_) break;
        if (hud_active() && build_ && event.button.button == SDL_BUTTON_LEFT) {
            const auto grid = build_grid();
            if (mouse_x_ >= grid.tabs_left && mouse_x_ < grid.tabs_left + grid.tab_w && mouse_y_ >= grid.top) {
                const int category = static_cast<int>((mouse_y_ - grid.top) / grid.tab_h);
                if (category < static_cast<int>(build_menu_.size())) {
                    build_->scroll = 0;
                    select_build_button(category, -1);
                    break;
                }
            }
        }
        const bool on_map = event.button.x >= map_rect_.x && event.button.y >= map_rect_.y &&
                            event.button.x < map_rect_.x + map_rect_.w && event.button.y < map_rect_.y + map_rect_.h;
        if (!on_map) {
            if (hud_active()) {
                // The side panel's four tabs, then the options page's buttons.
                int clicked = -1;
                for (int k = 0; k < 4; ++k) {
                    const SDL_FRect r = side_tab_rect(k);
                    if (event.button.x >= r.x && event.button.y >= r.y && event.button.x < r.x + r.w && event.button.y < r.y + r.h) clicked = k;
                }
                if (clicked >= 0) {
                    const auto tab = static_cast<SideTab>(clicked);
                    close_save_browser();
                    if (tab == SideTab::Build) {
                        if (!build_) toggle_build();
                    } else {
                        if (build_) toggle_build();
                        side_tab_ = tab;
                    }
                    break;
                }
                if (event.button.button == SDL_BUTTON_LEFT && !build_ && !save_browser_ &&
                    audio_page_ == AudioPage::None && side_tab_ == SideTab::Options) {
                    for (const auto& [r, action] : option_buttons()) {
                        if (event.button.x >= r.x && event.button.y >= r.y && event.button.x < r.x + r.w && event.button.y < r.y + r.h) {
                            const Screen next = option_clicked(action);
                            if (next != self) return next;
                            break;
                        }
                    }
                }
            }
            if (hud_active() && build_) {
                const SDL_FPoint pointer{mouse_x_, mouse_y_};
                const auto button = demolition_button();
                if (event.button.button == SDL_BUTTON_LEFT && SDL_PointInRectFloat(&pointer, &button)) {
                    toggle_demolition();
                    break;
                }
                bool used = false;
                for (const auto& item : build_panel_items()) {
                    const SDL_FRect& r = item.rect;
                    if (event.button.x < r.x || event.button.y < r.y || event.button.x >= r.x + r.w || event.button.y >= r.y + r.h) continue;
                    if (item.tab >= 0) continue;
                    select_build_button(build_->tab, item.button);
                    used = true;
                    break;
                }
                if (used) break;
            }
            if (hud_active() && event.button.button == SDL_BUTTON_LEFT && click_research(event.button.x, event.button.y)) break;
            if (hud_active() && event.button.button == SDL_BUTTON_LEFT && click_shipyard(event.button.x, event.button.y)) break;
            if (hud_active() && event.button.button == SDL_BUTTON_LEFT && click_warehouse_upgrade(event.button.x, event.button.y)) break;
            if (hud_active() && event.button.button == SDL_BUTTON_LEFT && click_production_controls(event.button.x, event.button.y)) break;
            if (hud_active() && event.button.button == SDL_BUTTON_LEFT && click_house_details(event.button.x, event.button.y)) break;
            if (hud_active() && event.button.button == SDL_BUTTON_LEFT && click_ship_trade_route(event.button.x, event.button.y)) break;
            if ((event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) &&
                click_ship_trade(event.button.x, event.button.y, event.button.button == SDL_BUTTON_RIGHT)) break;
            if (hud_active()) {
                const auto button = hud_.button_at(layout_, event.button.x, event.button.y, building_frame_visible());
                const bool left = event.button.button == SDL_BUTTON_LEFT;
                const bool right = event.button.button == SDL_BUTTON_RIGHT;
                if ((!left && !right) || !click_city_panel(event.button.x, event.button.y, right)) {
                    if (button != Hud::Button::None) hud_click(button);
                }
            }
            break;
        }
        press_x_ = event.button.x;
        press_y_ = event.button.y;
        if (build_ && (build_->demolish || build_->plant) && event.button.button == SDL_BUTTON_LEFT) {
            if (const auto anchor = drag_field_at(mouse_x_, mouse_y_)) {
                area_drag_ = AreaDrag{*anchor, *anchor};
                update_hover(mouse_x_ - map_rect_.x, mouse_y_ - map_rect_.y);
            }
            break;
        }
        if (build_ && !build_->demolish && build_->road && event.button.button == SDL_BUTTON_LEFT) {
            if (const auto anchor = field_at(mouse_x_ - map_rect_.x, mouse_y_ - map_rect_.y)) {
                road_drag_ = RoadDrag{*anchor, {}};
                update_road_drag(mouse_x_, mouse_y_);
            }
            break;
        }
        if (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) dragging_ = true;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        mouse_x_ = event.button.x;
        mouse_y_ = event.button.y;
        if (minimap_drag_window_) {
            if (event.button.button == SDL_BUTTON_LEFT) {
                if (const auto point = from_world_map(mouse_x_, mouse_y_, true)) camera_.center = *point;
                minimap_drag_window_.reset();
            }
            break;
        }
        if (road_drag_) {
            if (event.button.button == SDL_BUTTON_LEFT) finish_road_drag(mouse_x_, mouse_y_);
            break;
        }
        if (area_drag_) {
            if (event.button.button == SDL_BUTTON_LEFT) finish_area_drag(mouse_x_, mouse_y_);
            break;
        }
        // A click (no drag) on a city's territory selects it; elsewhere it clears the selection.
        if (build_ && (build_->id || build_->demolish) && dragging_ && std::abs(event.button.x - press_x_) < 4 &&
            std::abs(event.button.y - press_y_) < 4) {
            // Building: a left click puts the building there, a right click puts the building down.
            if (event.button.button == SDL_BUTTON_LEFT) {
                update_hover(event.button.x - map_rect_.x, event.button.y - map_rect_.y);
                place_hovered();
            } else if (event.button.button == SDL_BUTTON_RIGHT) {
                if (build_->demolish) toggle_demolition();
                else select_build_button(build_->tab, -1);
                hover_.reset();
            }
            dragging_ = false;
            break;
        }
        if (dragging_ && event.button.button == SDL_BUTTON_LEFT && std::abs(event.button.x - press_x_) < 4 &&
            std::abs(event.button.y - press_y_) < 4) {
            const float mx = event.button.x - map_rect_.x;
            const float my = event.button.y - map_rect_.y;
            if (hud_active() && !build_ && side_tab_ == SideTab::Info && pick_plan_port(mx, my)) {
                dragging_ = false;
                break;
            }
            // A ship first, then a building (their panels need the frame), else a city's territory.
            const int previous_unit = selected_unit_;
            selected_unit_ = hud_active() ? unit_at(mx, my) : -1;
            if (selected_unit_ != previous_unit) {
                trade_route_editor_.reset();
                ship_cargo_ = {};
                build_message_.clear();
            }
            selected_building_ = hud_active() && selected_unit_ < 0 ? building_at(mx, my) : std::nullopt;
            house_details_ = false;
            select_city(selected_unit_ < 0 ? city_at(mx, my) : -1);
            if (selected_unit_ >= 0 || selected_building_ || selected_city_ >= 0) {
                close_save_browser();
                side_tab_ = SideTab::Info;
            }
            if (selected_unit_ >= 0) {
                const auto& u = units_[static_cast<std::size_t>(selected_unit_)];
                SDL_Log("Ship %d \"%s\" at %.1f,%.1f, %d holds, at warehouse of city %d", selected_unit_, u.name.c_str(),
                        static_cast<double>(u.x), static_cast<double>(u.y), u.holds, assets::docked_city(world(), object_lookup(), selected_unit_));
            }
            make_building_picture();
        }
        // A right click (no drag) with a ship selected: it sails there.
        if (dragging_ && event.button.button == SDL_BUTTON_RIGHT && std::abs(event.button.x - press_x_) < 4 &&
            std::abs(event.button.y - press_y_) < 4 && selected_unit_ >= 0 && !build_) {
            sail_selected_to(event.button.x - map_rect_.x, event.button.y - map_rect_.y);
        }
        dragging_ = false;
        break;
    case SDL_EVENT_MOUSE_MOTION:
        mouse_x_ = event.motion.x;
        mouse_y_ = event.motion.y;
        if (minimap_drag_window_) {
            if (const auto point = from_world_map(mouse_x_, mouse_y_, true)) camera_.center = *point;
            break;
        }
        if (road_drag_) {
            update_road_drag(mouse_x_, mouse_y_);
            break;
        }
        if (area_drag_) {
            update_area_drag(mouse_x_, mouse_y_);
            break;
        }
        if (dragging_) camera_.pan(event.motion.xrel, event.motion.yrel);
        if (build_) update_hover(event.motion.x - map_rect_.x, event.motion.y - map_rect_.y);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (minimap_drag_window_) break;
        if (scroll_ship_trade_route(event.wheel.mouse_x, event.wheel.mouse_y, event.wheel.integer_y)) break;
        if (scroll_ship_cargo(event.wheel.mouse_x, event.wheel.mouse_y, event.wheel.integer_y)) break;
        if (scroll_house_details(event.wheel.mouse_x, event.wheel.mouse_y, event.wheel.integer_y)) break;
        if (scroll_city_panel(event.wheel.mouse_x, event.wheel.mouse_y, event.wheel.integer_y)) break;
        // Trackpads send many small fractional steps, mouse wheels whole ones; a sideways swipe has y == 0.
        // mouse_x/mouse_y are already in render coordinates (the app converts every event).
        if (build_ && hud_active() && event.wheel.mouse_x >= layout_.panel.x && event.wheel.mouse_y >= layout_.panel.y &&
            event.wheel.mouse_x < layout_.panel.x + layout_.panel.w && event.wheel.mouse_y < layout_.panel.y + layout_.panel.h) {
            // Over the build menu: its rows of icons.
            const int count = static_cast<int>(build_menu_[static_cast<std::size_t>(build_->tab)].buttons.size());
            const int rows = (count + kBuildColumns - 1) / kBuildColumns;
            if (event.wheel.integer_y != 0) {
                build_->scroll = std::clamp(build_->scroll - event.wheel.integer_y, 0, std::max(0, rows - build_grid().rows));
            }
            break;
        }
        if (event.wheel.y != 0) {
            camera_.zoom_at(std::pow(1.15f, event.wheel.y), event.wheel.mouse_x - map_rect_.x,
                            event.wheel.mouse_y - map_rect_.y, zoom_range());
        }
        break;
    case SDL_EVENT_KEY_DOWN: {
        if (road_drag_) {
            if (event.key.key == SDLK_LSHIFT || event.key.key == SDLK_RSHIFT) update_road_drag(mouse_x_, mouse_y_);
            if (event.key.key == SDLK_ESCAPE) road_drag_.reset();
            if (event.key.key != SDLK_X) break;
        }
        if (area_drag_) {
            if (event.key.key == SDLK_ESCAPE) area_drag_.reset();
            if (event.key.key != SDLK_X) break;
        }
        const float step_px = std::min(camera_.width, camera_.height) / 10;
        switch (event.key.key) {
        case SDLK_ESCAPE:
            if (settings_page_ && side_tab_ == SideTab::Options) {
                if (!event.key.repeat) settings_page_ = false;
                break;
            }
            if (house_details_ && side_tab_ == SideTab::Info && !build_) {
                house_details_ = false;
                break;
            }
            if (trade_route_editor_ && side_tab_ == SideTab::Info) {
                trade_route_editor_.reset();
                break;
            }
            if (build_) {
                toggle_build();
                break;
            }
            return Screen::Menu;
        case SDLK_COMMA:
        case SDLK_PERIOD:
            if (!event.key.repeat) {
                const int direction = event.key.key == SDLK_COMMA ? -1 : 1;
                if (event.key.mod & SDL_KMOD_CTRL) cycle_owned_city(direction);
                else cycle_owned_ship(direction);
            }
            break;
        case SDLK_BACKSLASH:
            if (owns_selected_ship()) {
                const auto& ship = units_[static_cast<std::size_t>(selected_unit_)];
                camera_.center = {ship.x, ship.y};
            }
            break;
        case SDLK_C: toggle_build(); break;
        case SDLK_X:
            if (!event.key.repeat) toggle_demolition();
            break;
        case SDLK_F5: {
            const bool saved = save_game(save_path_ ? *save_path_ : default_save_path());
            if (saved) build_message_ = "saved";
            if (save_browser_) {
                if (saved) refresh_saves();
                save_browser_->message = saved ? "Quick save written" : "Could not write quick save";
            }
            break;
        }
        case SDLK_F9:
            if (!quick_load_game() && save_browser_) {
                save_browser_->message = "Could not load quick save";
            }
            break;
        case SDLK_SPACE:
            if (!event.key.repeat) option_clicked(OptionAction::Pause);
            break;
        case SDLK_1:
        case SDLK_2:
        case SDLK_3:
        case SDLK_4:
            option_clicked(static_cast<OptionAction>(static_cast<int>(OptionAction::Speed1) +
                                                     static_cast<int>(event.key.key - SDLK_1)));
            break;
        case SDLK_T:
            if (build_) {
                build_->rotation = (build_->rotation + 1) & 3;
                select_build_button(build_->tab, build_->button);
                float mx = 0;
                float my = 0;
                SDL_GetMouseState(&mx, &my);
                SDL_RenderCoordinatesFromWindow(renderer_, mx, my, &mx, &my);
                update_hover(mx - map_rect_.x, my - map_rect_.y);
            }
            break;
        case SDLK_LEFT:
        case SDLK_A: camera_.pan(step_px, 0); break;
        case SDLK_RIGHT:
        case SDLK_D: camera_.pan(-step_px, 0); break;
        case SDLK_UP:
        case SDLK_W: camera_.pan(0, step_px); break;
        case SDLK_DOWN:
        case SDLK_S: camera_.pan(0, -step_px); break;
        case SDLK_EQUALS:
        case SDLK_PLUS:
        case SDLK_KP_PLUS: camera_.zoom_at(1.25f, camera_.width / 2, camera_.height / 2, zoom_range()); break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS: camera_.zoom_at(1 / 1.25f, camera_.width / 2, camera_.height / 2, zoom_range()); break;
        case SDLK_PAGEUP: step(-1); break;
        case SDLK_PAGEDOWN: step(1); break;
        case SDLK_TAB:
            camera_.isometric = !camera_.isometric;
            fit(true);
            break;
        case SDLK_G:
            if (settings_.play || event.key.repeat) break;
            if (event.key.mod & SDL_KMOD_SHIFT) {
                preview_time_ms_ = preview_time_ms_.value_or(settings_.time_ms.value_or(SDL_GetTicks())) + 50;
            } else if (preview_time_ms_) {
                preview_time_ms_.reset();
            } else {
                preview_time_ms_ = settings_.time_ms.value_or(SDL_GetTicks());
            }
            break;
        case SDLK_R:
            relief_ = !relief_;
            build_meshes();
            break;
        case SDLK_O: objects_on_ = !objects_on_; break;
        case SDLK_H: if (!event.key.repeat) option_clicked(OptionAction::Shadows); break;
        case SDLK_Y:
            if (event.key.repeat) break;
            if (event.key.mod & SDL_KMOD_SHIFT) {
                waterway_records_on_ = !waterway_records_on_;
            } else {
                option_clicked(OptionAction::WaterEffects);
            }
            break;
        case SDLK_N: if (!event.key.repeat) option_clicked(OptionAction::Names); break;
        case SDLK_B: if (!event.key.repeat) option_clicked(OptionAction::Borders); break;
        case SDLK_F:
            if (!event.key.repeat) focus_fire();
            break;
        case SDLK_K:
            if (!event.key.repeat) focus_depleted_mine();
            break;
        case SDLK_J:
            if (!event.key.repeat) focus_illness();
            break;
        case SDLK_I:
            if (!event.key.repeat) entrance_overlay_ = !entrance_overlay_;
            break;
        case SDLK_LCTRL:
        case SDLK_RCTRL:
            if (build_) update_hover(mouse_x_ - map_rect_.x, mouse_y_ - map_rect_.y);
            break;
        case SDLK_L:
            if (!event.key.repeat) city_records_on_ = !city_records_on_;
            break;
        case SDLK_V:
            if (event.key.repeat) break;
            if (event.key.mod & SDL_KMOD_SHIFT) {
                using enum assets::AmbientKind;
                if (!ambient_route_filter_) ambient_route_filter_ = Walker;
                else if (*ambient_route_filter_ == Walker) ambient_route_filter_ = Wildlife;
                else if (*ambient_route_filter_ == Wildlife) ambient_route_filter_ = Whale;
                else ambient_route_filter_.reset();
                ambient_routes_on_ = true;
            } else {
                ambient_routes_on_ = !ambient_routes_on_;
            }
            break;
        case SDLK_M:
            if (event.key.repeat) break;
            if (event.key.mod & SDL_KMOD_SHIFT) {
                const auto& resources = assets::kMountainResources;
                const auto current = std::ranges::find(resources, survey_resource_);
                if (current == resources.end()) survey_resource_ = resources.front();
                else if (current + 1 == resources.end()) survey_resource_ = assets::MountainResource::None;
                else survey_resource_ = *(current + 1);
                mining_survey_on_ = true;
            } else {
                mining_survey_on_ = !mining_survey_on_;
            }
            break;
        case SDLK_Q: turn_view(-1); break;
        case SDLK_E: turn_view(1); break;
        case SDLK_U: {
            close_save_browser();
            trade_route_editor_.reset();
            house_details_ = false;
            // Keep the middle of the map where it is.
            const Point middle = camera_.to_world(camera_.width / 2, camera_.height / 2);
            hud_on_ = !hud_on_;
            minimap_drag_window_.reset();
            update_screen_size();
            camera_.center = middle;
            break;
        }
        case SDLK_LEFTBRACKET: relief_scale_ = std::max(0.25f, relief_scale_ / 1.25f); break;
        case SDLK_RIGHTBRACKET: relief_scale_ = std::min(8.0f, relief_scale_ * 1.25f); break;
        case SDLK_HOME: fit(true); break;
        default: break;
        }
        break;
    }
    case SDL_EVENT_KEY_UP:
        if (road_drag_ && (event.key.key == SDLK_LSHIFT || event.key.key == SDLK_RSHIFT)) {
            update_road_drag(mouse_x_, mouse_y_);
        }
        if (build_ && (event.key.key == SDLK_LCTRL || event.key.key == SDLK_RCTRL)) {
            update_hover(mouse_x_ - map_rect_.x, mouse_y_ - map_rect_.y);
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        audio_slider_drag_ = false;
        minimap_drag_window_.reset();
        dragging_ = false;
        road_drag_.reset();
        area_drag_.reset();
        [[fallthrough]];
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        mouse_x_ = mouse_y_ = -1;
        hover_.reset();
        break;
    default: break;
    }
    return self;
}

// The names of the cities above their centres, in their owner's colour.
void MapView::draw_city_names(float ui, float lift) {
    if (!names_on_ || cities_.empty()) return;
    for (const auto& city : cities_) {
        if (city.island < 0 || static_cast<std::size_t>(city.island) >= islands_.size()) continue;
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        const float height = static_cast<float>(island.height_at(city.x - island.x, city.y - island.y));
        const Point p = camera_.to_screen(static_cast<float>(city.x) + 0.5f, static_cast<float>(city.y) + 0.5f, height * lift);
        int colour = city.player % static_cast<int>(assets::kPlayerColours.size());
        for (const auto& player : players_) {
            if (player.number == city.player) colour = player.colour_or_default();
        }
        const auto& c = assets::kPlayerColours[static_cast<std::size_t>(colour)];
        const float scale = std::clamp(camera_.zoom / 10, 1.0f, 2.0f) * ui;
        const float w = text_width(city.name, scale);
        // Above the centre, out of the way of the town hall's roof.
        const float y = p.y - (camera_.isometric ? 3 * camera_.zoom : 0) - kGlyph * scale;
        if (p.x + w / 2 < 0 || p.x - w / 2 > camera_.width || y + kGlyph * scale < 0 || y > camera_.height) continue;
        draw_text(renderer_, p.x - w / 2, y, scale, SDL_Color{c.r, c.g, c.b, 255}, city.name);
    }
}

void MapView::draw() {
    research_drawn_stamp_.reset();
    research_drawn_topics_.clear();
    shipyard_drawn_.reset();
    player_drawn_stamp_.reset();
    player_drawn_rows_.clear();
    const Uint64 t0 = SDL_GetTicksNS();
    tick();
    if (road_drag_) update_road_drag(mouse_x_, mouse_y_);
    if (area_drag_) update_area_drag(mouse_x_, mouse_y_);
    if (!plant_islands_changed_.empty()) {
        objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
        for (auto& mesh : meshes_) {
            if (plant_islands_changed_.contains(mesh.island)) mesh.impostor.reset();
        }
        if (selected_building_ && plant_islands_changed_.contains(selected_building_->island)) refresh_selected_building();
        plant_islands_changed_.clear();
    }
    update_screen_size();
    SDL_SetRenderDrawColor(renderer_, 24, 48, 84, 255);
    SDL_RenderClear(renderer_);
    // The map in its rectangle: the camera's (0, 0) is its corner.
    const SDL_Rect map_viewport{static_cast<int>(map_rect_.x), static_cast<int>(map_rect_.y), static_cast<int>(map_rect_.w),
                                static_cast<int>(map_rect_.h)};
    SDL_SetRenderViewport(renderer_, &map_viewport);

    // Screen positions are recomputed only when the camera or the relief changed.
    const float lift = lift_per_height();
    if (!same_camera(camera_, drawn_camera_) || lift != drawn_lift_) {
        ++generation_;
        drawn_camera_ = camera_;
        drawn_lift_ = lift;
    }

    const auto now = settings_.play ? static_cast<std::uint64_t>((static_cast<double>(economy_.seconds) + clock_carry_) * 1000)
                                    : SDL_GetTicks();
    const auto animation_time = settings_.play ? settings_.time_ms.value_or(now) :
        preview_time_ms_.value_or(settings_.time_ms.value_or(now));
    const auto water_time = objects_.waterways() ? animation_time : 0;
    if (camera_.zoom >= Camera::kDetailedTerrainZoom && atlas_ && water_period_ > 0) {
        draw_open_sea(water_time);
    } else if (whole_world_) {
        // The open sea of the whole world, under the islands (which bring their own coastal water).
        // From afar one colour, the sea texture's average.
        const float ww = static_cast<float>(world_width_);
        const float wh = static_cast<float>(world_height_);
        const Point p[4] = {camera_.to_screen(0, 0), camera_.to_screen(ww, 0), camera_.to_screen(ww, wh), camera_.to_screen(0, wh)};
        SDL_Vertex sea[4];
        for (int i = 0; i < 4; ++i) sea[i] = SDL_Vertex{{p[i].x, p[i].y}, sea_color_, {0, 0}};
        const int quad[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(renderer_, nullptr, sea, 4, quad, 6);
    } else if (atlas_) {
        SDL_SetRenderDrawColorFloat(renderer_, sea_color_.r, sea_color_.g, sea_color_.b, 1);
        SDL_RenderFillRect(renderer_, nullptr);
    }

    const bool far = camera_.zoom < Camera::kDetailedTerrainZoom;
    if (atlas_) {
        char key[64];
        SDL_snprintf(key, sizeof key, "%d %.4f %d %d %d %d", camera_.isometric ? 1 : 0, static_cast<double>(lift),
                     objects_on_ ? 1 : 0, relief_ ? 1 : 0, objects_.shadows() ? 1 : 0, camera_.rotation);
        for (auto& mesh : meshes_) {
            if (mesh.chunks.empty()) continue;
            // Skip islands off the screen (with room for the highest hills).
            const float x0 = static_cast<float>(mesh.x);
            const float y0 = static_cast<float>(mesh.y);
            const float x1 = x0 + static_cast<float>(mesh.width);
            const float y1 = y0 + static_cast<float>(mesh.height);
            const Point c[4] = {camera_.to_screen(x0, y0), camera_.to_screen(x1, y0), camera_.to_screen(x1, y1),
                                camera_.to_screen(x0, y1)};
            float min_x = c[0].x, max_x = c[0].x, min_y = c[0].y, max_y = c[0].y;
            for (const auto& q : c) {
                min_x = std::min(min_x, q.x);
                max_x = std::max(max_x, q.x);
                min_y = std::min(min_y, q.y);
                max_y = std::max(max_y, q.y);
            }
            min_y -= camera_.isometric ? kMaxHeight * lift * camera_.zoom + kImpostorMargin : 0;
            if (max_x < 0 || max_y < 0 || min_x > camera_.width || min_y > camera_.height) continue;

            if (far) {
                if (!mesh.impostor || mesh.impostor_key != key) {
                    build_impostor(mesh, key);
                    SDL_SetRenderViewport(renderer_, &map_viewport);  // a render target was used meanwhile
                }
                if (mesh.impostor) {
                    const float s = camera_.zoom / kImpostorZoom;
                    const Point middle = camera_.to_screen(x0 + static_cast<float>(mesh.width) / 2, y0 + static_cast<float>(mesh.height) / 2);
                    const SDL_FRect dst{middle.x - mesh.impostor_anchor.x * s, middle.y - mesh.impostor_anchor.y * s,
                                        mesh.impostor_w * s, mesh.impostor_h * s};
                    SDL_RenderTexture(renderer_, mesh.impostor.get(), nullptr, &dst);
                }
            } else {
                draw_terrain(mesh, camera_, lift, true, water_time);
            }
        }
    }
    // Objects only in the isometric view: their sprites are drawn for it. Far away they are in the pictures.
    const Uint64 t_terrain = SDL_GetTicksNS();
    if (objects_on_ && camera_.isometric) {
        const auto simulation = settings_.play ? std::span<const assets::Island>{islands_} : std::span<const assets::Island>{};
        objects_.draw(camera_, lift, far ? ObjectLayer::kAtSea : ObjectLayer::kAll, animation_time, simulation);
    }
    draw_sailing_ships(lift);
    draw_collection_carts(lift);
    draw_production_collection(lift);
    draw_tavern_porters(lift);
    draw_fire_incidents(lift);
    draw_paused_production(lift);
    const Uint64 t_objects = SDL_GetTicksNS();
    draw_build_ghost(lift);
    // Time spent on the map by the CPU (A1503_PROFILE=1): the GPU's part is in SDL_RenderPresent.
    static int profile_frames = 0;
    if (SDL_getenv("A1503_PROFILE") && ++profile_frames % 60 == 0) {
        SDL_Log("profile: map %.2f ms (CPU): terrain %.2f, objects %.2f (%zu drawn)", static_cast<double>(SDL_GetTicksNS() - t0) / 1e6,
                static_cast<double>(t_terrain - t0) / 1e6, static_cast<double>(t_objects - t_terrain) / 1e6, objects_.drawn());
    }

    const float ui = ui_scale(window_);
    const float line = kGlyph * ui + 6;
    draw_borders(ui, lift);
    const bool placing_mine = placing_mountain_resource() != assets::MountainResource::None;
    const bool show_survey = placing_mine || mining_survey_on_;
    const std::string survey = show_survey ? draw_mining_survey(ui, lift, placing_mine && !mining_survey_on_) : "";
    draw_city_names(ui, lift);
    const bool show_access = entrance_overlay_ || (build_ && (SDL_GetModState() & SDL_KMOD_CTRL));
    const std::string access = show_access ? draw_building_access(ui, lift) : "";
    const auto visible_routes = ambient_routes_on_ && !far ? objects_.draw_ambient_routes(camera_, lift, ambient_route_filter_) : 0;
    const std::string city_records = city_records_on_ ? draw_city_records(ui, lift) : "";
    const std::string water_records = waterway_records_on_ ? draw_waterway_records(ui, lift) : "";
    draw_fertility_preview(lift);
    SDL_SetRenderViewport(renderer_, nullptr);

    const Files& list = source_ == MapSource::Islands ? island_files_ : scenario_files_;
    std::string title = source_ == MapSource::Islands ? "no islands found" : "no scenarios found";
    if (!list.paths.empty()) {
        title = "[" + std::to_string(list.current + 1) + "/" + std::to_string(list.paths.size()) + "] " +
                list.paths[list.current].generic_string();
    }
    char view[128];
    SDL_snprintf(view, sizeof view, "  %s %d°  zoom %.1f  relief %s  objects %s  shadows %s",
                 camera_.isometric ? "isometric" : "top-down", camera_.rotation * 90, static_cast<double>(camera_.zoom),
                 relief_ ? "on" : "off", objects_on_ ? "on" : "off", objects_.shadows() ? "on" : "off");
    std::string state = view;
    if (relief_ && relief_scale_ != 1.0f) {
        char scale[32];
        SDL_snprintf(scale, sizeof scale, " x%.2f", static_cast<double>(relief_scale_));
        state += scale;
    }
    const std::string& problem = !error_.empty() ? error_ : objects_.error();
    std::size_t fires = 0;
    for (const auto& island : islands_) fires += island.fires.size();
    std::string info = show_survey ? survey : info_ + state;
    if (show_access && !access.empty()) info = access;
    if (ambient_routes_on_ && !show_access && !show_survey) {
        const auto label = ambient_route_filter_ ? assets::ambient_kind_name(*ambient_route_filter_) :
                                                  "Gold walkers, green wildlife, blue whales";
        info = far ? "Ambient routes | zoom in" :
                     std::string(label) + " | " + std::to_string(visible_routes) + " visible | Shift+V to filter";
    }
    if (!settings_.play && preview_time_ms_ && !show_access && !show_survey && !ambient_routes_on_) {
        info = "Frame " + std::to_string(*preview_time_ms_) + " ms | G resume | Shift+G +50 ms";
        if (!camera_.isometric || far) info += " | zoom in with isometric view";
    }
    if (city_records_on_ && !show_access && !show_survey && !ambient_routes_on_) info = city_records;
    if (waterway_records_on_ && !show_access && !show_survey && !ambient_routes_on_ && !city_records_on_) info = water_records;
    std::size_t sick = 0;
    if (last_step_.sick_houses > 0) {
        for (const auto& island : islands_) {
            sick += static_cast<std::size_t>(std::ranges::count_if(island.buildings, [](const auto& b) {
                return b.illness_seconds > 0;
            }));
        }
    }
    const bool show_illness = sick > 0 && !show_access && !show_survey;
    if (show_illness) {
        info = std::to_string(sick) + (sick == 1 ? " sick household" : " sick households") + " | J to locate";
    }
    const bool depleted = last_step_.small_mines_depleted > 0 || economy_.seconds < ore_alert_until_;
    const bool show_depletion = depleted && !show_access && !show_survey && !show_illness;
    if (show_depletion) info = "Shallow ore depleted | K to locate small mines";
    if (fires > 0) info = std::to_string(fires) + (fires == 1 ? " house on fire" : " houses on fire") + " | F to locate";
    if (!problem.empty()) info = problem;
    const auto info_color = problem.empty() && fires == 0 && !show_illness && !show_depletion ? kWhite : kRed;
    const std::string hints = std::string(settings_.play ? "" : "G animation  ") + "I entrances  M mining survey  V routes  L city records  Y water effects  K depleted mines  Drag/WASD move  Wheel/+- zoom  PgUp/PgDn " +
                              (source_ == MapSource::Islands ? "island" : "scenario") +
                              "  Q/E turn  Tab view  R relief  [ ] height  O objects  H shadows  N names  B borders  U frame  click: city  Esc menu" +
                              (settings_.play && source_ == MapSource::Scenarios ? "  Space pause  1-4 speed" : "");

    if (hud_active()) {
        draw_hud(lift);
        const float s = layout_.scale;
        draw_status_bar(title, list.paths.empty() ? title : list.paths[list.current].filename().string(), fires, sick, depleted);
        const bool diagnostic = show_access || show_survey || ambient_routes_on_ || city_records_on_ ||
                                waterway_records_on_ || preview_time_ms_ || !problem.empty();
        if (hud_help_ || diagnostic) {
            const float height = (hud_help_ ? 76 : 29) * s;
            const SDL_FRect backdrop{8*s, 8*s, layout_.map.w - 56*s, height};
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer_, 16, 29, 39, 233);
            SDL_RenderFillRect(renderer_, &backdrop);
            const float width = backdrop.w - 16*s;
            if (hud_help_) {
                draw_text(renderer_, 16*s, 13*s, s, kGold, fit_text(title, width, s));
                draw_wrapped(16*s, 42*s, width, .9f*s, kWhite, hints);
            }
            draw_text(renderer_, 16*s, (hud_help_ ? 27 : 17)*s, s, info_color, fit_text(info, width, s));
        }
        return;
    }
    draw_city_panel(ui, line * 3 + 12);
    draw_text(renderer_, 10, 8, ui, kGold, title);
    draw_text(renderer_, 10, 8 + line, ui, info_color, info);
    draw_text(renderer_, 10, 8 + line * 2, ui, kGrey, hints);
}

std::string MapView::draw_building_access(float ui, float lift) {
    std::optional<SelectedBuilding> selected = selected_building_;
    if (build_ && !build_->demolish && hover_ && build_->id) {
        selected = SelectedBuilding{hover_->island, hover_building_id_ ? hover_building_id_ : build_->id,
                                    hover_->x, hover_->y, hover_->rotation};
    }
    if (!selected) return entrance_overlay_ ? "Entrances | Select or place a building" : "";
    const auto& target = *selected;
    const auto* object = objects_.object(target.id);
    if (!object || object->entrances.empty()) return entrance_overlay_ ? "No entrance points in building data" : "";
    const auto& island = islands_[static_cast<std::size_t>(target.island)];
    if (target.x < 0 || target.y < 0 || target.x >= island.width || target.y >= island.height) return "";
    const auto lookup = object_lookup();
    const float x = static_cast<float>(island.x + target.x), y = static_cast<float>(island.y + target.y);
    const float height = island.height_at(target.x, target.y) * lift;
    const float r = 3 * ui;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 120, 221, 247, 255);
    for (const auto point : object->entrances) {
        const auto door = assets::turn_entrance(*object, point, target.rotation);
        const auto p = camera_.to_screen(x + door.x, y + door.y, height);
        const SDL_FRect marker{p.x - r, p.y - r, 2 * r, 2 * r};
        SDL_RenderFillRect(renderer_, &marker);
    }
    int connected = 0;
    for (const auto& raw : object->exits) {
        const auto exit = assets::turn_exit(*object, raw, target.rotation);
        const bool road = assets::entrance_has_road(island, lookup, target.x, target.y, exit);
        connected += road;
        const float edge_x = x + static_cast<float>(exit.x) + 0.5f;
        const float edge_y = y + static_cast<float>(exit.y) + 0.5f;
        const auto a = camera_.to_screen(edge_x, edge_y, height);
        const auto b = camera_.to_screen(edge_x + static_cast<float>(exit.dx) * 0.85f,
                                        edge_y + static_cast<float>(exit.dy) * 0.85f, height);
        if (road) SDL_SetRenderDrawColor(renderer_, 153, 249, 112, 255);
        else SDL_SetRenderDrawColor(renderer_, 247, 193, 101, 255);
        SDL_RenderLine(renderer_, a.x, a.y, b.x, b.y);
        const SDL_FRect end{b.x - r, b.y - r, 2 * r, 2 * r};
        SDL_RenderRect(renderer_, &end);
    }
    return "Entrances | " + std::to_string(connected) + "/" + std::to_string(object->exits.size()) + " road links | Ctrl to align";
}

std::string MapView::draw_waterway_records(float ui, float lift) {
    if (camera_.zoom < Camera::kDetailedTerrainZoom) return "FLUESSE | zoom in";
    const float size = 4 * ui;
    float nearest = 4 * size * size;
    const float mx = mouse_x_ - map_rect_.x, my = mouse_y_ - map_rect_.y;
    std::string hovered;
    std::size_t visible = 0;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    for (const auto& island : islands_) {
        for (const auto& b : island.waterways) {
            const auto p = camera_.to_screen(static_cast<float>(island.x + b.x) + 0.5f,
                                             static_cast<float>(island.y + b.y) + 0.5f, static_cast<float>(b.height) * lift);
            if (p.x < -size || p.x > camera_.width + size || p.y < -size || p.y > camera_.height + size) continue;
            ++visible;
            switch (assets::waterway_kind(b.id)) {
            case assets::WaterwayKind::River: SDL_SetRenderDrawColor(renderer_, 211, 170, 255, 235); break;
            case assets::WaterwayKind::Surf: SDL_SetRenderDrawColor(renderer_, 132, 224, 251, 235); break;
            case assets::WaterwayKind::Unknown: SDL_SetRenderDrawColor(renderer_, 185, 185, 185, 235); break;
            }
            const SDL_FRect marker{p.x - size, p.y - size, 2 * size, 2 * size};
            SDL_RenderRect(renderer_, &marker);
            const float dx = mx - p.x, dy = my - p.y;
            const float distance = dx * dx + dy * dy;
            if (distance >= nearest) continue;
            nearest = distance;
            const auto* asset = objects_.object(b.id);
            hovered = (asset ? asset->title : "FLUESSE") + " #" + std::to_string(b.id) + " | " +
                      std::to_string(b.x) + "," + std::to_string(b.y) + " | turn " + std::to_string(b.rotation) +
                      " | HEIGHT " + std::to_string(b.height);
        }
    }
    return hovered.empty() ? "FLUESSE | " + std::to_string(visible) + " visible | violet river, blue surf" : hovered;
}

std::string MapView::draw_city_records(float ui, float lift) {
    if (cities_.empty()) return "City records | open a scenario";
    if (camera_.zoom < Camera::kDetailedTerrainZoom) return "City records | zoom in";
    const float size = 5 * ui;
    const float mx = mouse_x_ - map_rect_.x, my = mouse_y_ - map_rect_.y;
    float nearest = 4 * size * size;
    std::string hovered;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    for (const auto& city : cities_) {
        if (city.island < 0 || static_cast<std::size_t>(city.island) >= islands_.size()) continue;
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        for (const auto& b : city.buildings) {
            if ((!b.slice && b.crew.empty() && !b.warehouse) || b.x < 0 || b.y < 0 ||
                b.x >= island.width || b.y >= island.height) continue;
            const auto p = camera_.to_screen(static_cast<float>(island.x + b.x) + 0.5f,
                                             static_cast<float>(island.y + b.y) + 0.5f, island.height_at(b.x, b.y) * lift);
            if (p.x < -size || p.x > camera_.width + size || p.y < -size || p.y > camera_.height + size) continue;
            if (b.slice) SDL_SetRenderDrawColor(renderer_, 248, 188, 78, 245);
            else if (!b.crew.empty()) SDL_SetRenderDrawColor(renderer_, 133, 216, 248, 245);
            else SDL_SetRenderDrawColor(renderer_, 179, 234, 134, 245);
            const SDL_FRect marker{p.x - size, p.y - size, 2 * size, 2 * size};
            SDL_RenderRect(renderer_, &marker);
            const float dx = mx - p.x, dy = my - p.y;
            const float distance = dx * dx + dy * dy;
            if (distance >= nearest) continue;
            nearest = distance;
            hovered = city.name + " " + std::to_string(b.x) + "," + std::to_string(b.y);
            if (b.warehouse) hovered += " | KONTID " + std::to_string(b.warehouse);
            if (!b.crew.empty()) hovered += " | CREW " + std::to_string(b.crew.size());
            if (b.slice) {
                char values[72];
                SDL_snprintf(values, sizeof values, " | SLICE %.4g,%.4g", static_cast<double>((*b.slice)[0]),
                             static_cast<double>((*b.slice)[1]));
                hovered += values;
            }
        }
    }
    return hovered.empty() ? "City records | gold SLICE, blue CREW, green KONTID" : hovered;
}

assets::MountainResource MapView::placing_mountain_resource() const {
    using assets::MountainResource;
    if (!build_ || build_->demolish) return MountainResource::None;
    const auto resource = assets::mountain_resource(build_->id);
    const auto since = resource == MountainResource::Ore ? assets::EconomyRules::MountainMines :
                                                           assets::EconomyRules::MountainResources;
    return economy_.economy_rules >= since ? resource : MountainResource::None;
}

std::string MapView::draw_mining_survey(float ui, float lift, bool placement) {
    if (camera_.zoom < Camera::kDetailedTerrainZoom) return "Mining survey: zoom in to see markers";
    const float size = 4 * ui;
    const auto project = [&](const assets::Island& island, float x, float y) {
        const float height = island.height_at(static_cast<int>(x), static_cast<int>(y)) * lift;
        return camera_.to_screen(static_cast<float>(island.x) + x, static_cast<float>(island.y) + y, height);
    };
    const auto visible = [&](Point p) {
        return p.x >= -2 * size && p.x <= camera_.width + 2 * size &&
               p.y >= -2 * size && p.y <= camera_.height + 2 * size;
    };
    const float mouse_x = mouse_x_ - map_rect_.x;
    const float mouse_y = mouse_y_ - map_rect_.y;
    float hover_distance = 4 * size * size;
    const auto closer = [&](Point p) {
        const float dx = mouse_x - p.x, dy = mouse_y - p.y;
        const float distance = dx * dx + dy * dy;
        if (distance >= hover_distance) return false;
        hover_distance = distance;
        return true;
    };
    std::string hovered;
    std::array<Point, 4> offsets;
    for (std::size_t rotation = 0; rotation < offsets.size(); ++rotation) {
        const assets::BridgeSpan direction{0, 0, static_cast<int>(rotation)};
        const Point step = camera_.project(static_cast<float>(direction.dx()), static_cast<float>(direction.dy()));
        const float ratio = 2 * size / std::hypot(step.x, step.y);
        offsets[rotation] = {step.x * ratio, step.y * ratio};
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    const auto building_resource = placing_mountain_resource();
    const auto resource = building_resource != assets::MountainResource::None ? building_resource : survey_resource_;
    for (const auto& island : islands_) {
        const auto draw_site = [&](const assets::MiningSite& site, bool original) {
            const float x = static_cast<float>(site.x) + 0.5f;
            const float y = static_cast<float>(site.y) + 0.5f;
            const Point p = project(island, x, y);
            if (!visible(p)) return;
            const auto* reserve = economy_.economy_rules >= assets::EconomyRules::OreReserves ?
                assets::ore_reserve_at(island, site.x, site.y) : nullptr;
            const auto refusal = !original && resource != assets::MountainResource::None ?
                assets::mountain_resource_refusal(island, resource, site) : assets::Refusal::None;
            if (building_resource == assets::MountainResource::None && refusal != assets::Refusal::None) return;
            const bool depleted = reserve && reserve->remaining == 0 &&
                                  (!placement || resource == assets::MountainResource::Ore);
            if (refusal != assets::Refusal::None) SDL_SetRenderDrawColor(renderer_, 155, 151, 145, 255);
            else SDL_SetRenderDrawColor(renderer_, depleted ? 240 : 251, depleted ? 104 : 198, 84, 255);
            const SDL_FRect box{p.x - size, p.y - size, 2 * size, 2 * size};
            SDL_RenderRect(renderer_, &box);
            const auto offset = offsets[static_cast<std::size_t>(site.rotation)];
            SDL_RenderLine(renderer_, p.x, p.y, p.x + offset.x, p.y + offset.y);
            if (closer(p)) {
                hovered = "Mining site " + std::to_string(site.x) + "," + std::to_string(site.y) +
                          " on island " + std::to_string(island.number) + " | rotation " + std::to_string(site.rotation);
                if (original) hovered += " | scenario building";
                if (refusal == assets::Refusal::MineralClimate) {
                    hovered += " | requires " + std::string(assets::mountain_resource_climates(resource));
                } else if (refusal != assets::Refusal::None) {
                    hovered += " | " + std::string(assets::refusal_text(refusal));
                } else if (reserve && (!placement || resource == assets::MountainResource::Ore)) {
                    hovered += " | shallow ore " + std::to_string(reserve->remaining) + " t";
                }
            }
        };
        std::set<std::tuple<int, int, int>> shown;
        if (economy_.economy_rules >= assets::EconomyRules::MountainResources) {
            for (const auto& original : island.authored_mines) {
                const auto actual = assets::mountain_resource(original.id);
                if (actual == assets::MountainResource::Ore ||
                    (resource != assets::MountainResource::None && resource != actual)) continue;
                if (shown.emplace(original.site.x, original.site.y, original.site.rotation).second) draw_site(original.site, true);
            }
        }
        for (const auto& site : island.mining_sites) {
            if (!shown.contains({site.x, site.y, site.rotation})) draw_site(site, false);
        }
        if (placement || resource != assets::MountainResource::None) continue;
        SDL_SetRenderDrawColor(renderer_, 117, 224, 242, 255);
        for (const auto& occurrence : island.mining_occurrences) {
            const Point p = project(island, occurrence.x, occurrence.y);
            if (!visible(p)) continue;
            const SDL_FPoint diamond[]{{p.x, p.y - size}, {p.x + size, p.y}, {p.x, p.y + size},
                                       {p.x - size, p.y}, {p.x, p.y - size}};
            SDL_RenderLines(renderer_, diamond, 5);
            if (closer(p)) {
                char details[112];
                SDL_snprintf(details, sizeof details, "Occurrence %.1f,%.1f on island %u | raw value %u",
                             static_cast<double>(occurrence.x), static_cast<double>(occurrence.y),
                             island.number, occurrence.raw_value);
                hovered = details;
            }
        }
    }
    if (!hovered.empty()) return hovered;
    if (placement && resource == assets::MountainResource::Ore) return "Place the mine at a gold marker or upgrade a small mine";
    if (placement) return std::string(assets::mountain_resource_name(resource)) + " | gold = suitable site | grey = unavailable";
    if (resource != assets::MountainResource::None) {
        return std::string(assets::mountain_resource_name(resource)) + " survey | Shift+M to change filter";
    }
    return "Mining survey: gold = sites | cyan = occurrences | Shift+M to filter";
}

// The part of the world the world map shows: all of it, or at zoom 2 and 4 a half or a quarter
// around the view's middle (kept inside the world).
static SDL_FRect world_window(int zoom, float world_w, float world_h, Point centre) {
    const float w = world_w / static_cast<float>(zoom);
    const float h = world_h / static_cast<float>(zoom);
    return SDL_FRect{std::clamp(centre.x - w / 2, 0.0f, world_w - w), std::clamp(centre.y - h / 2, 0.0f, world_h - h), w, h};
}

MinimapDiamond MapView::minimap_diamond() const {
    MinimapDiamond diamond;
    for (std::size_t i = 0; i < diamond.corners.size(); ++i) {
        diamond.corners[i] = {layout_.diamond[i].x, layout_.diamond[i].y};
    }
    return diamond;
}

SDL_FRect MapView::minimap_window() const {
    if (minimap_drag_window_) return *minimap_drag_window_;
    return world_window(world_map_zoom_, static_cast<float>(world_width_), static_cast<float>(world_height_), camera_.center);
}

std::optional<Point> MapView::from_world_map(float sx, float sy, bool clamp_to_edge) const {
    if (!world_map_) return std::nullopt;
    if (!clamp_to_edge && (sx < layout_.diamond[3].x - 1 || sx > layout_.diamond[1].x + 1 ||
                          sy < layout_.diamond[0].y - 1 || sy > layout_.diamond[2].y + 1)) return std::nullopt;
    const auto uv = minimap_diamond().unproject({sx, sy}, clamp_to_edge);
    if (!uv) return std::nullopt;
    const SDL_FRect win = minimap_window();
    return Point{win.x + uv->x * win.w, win.y + uv->y * win.h};
}

// One pixel per land field, with transparent water showing the minimap's parchment.
void MapView::build_world_map() {
    world_map_.reset();
    if (world_width_ <= 0 || world_height_ <= 0 || world_width_ > 4096 || world_height_ > 4096) return;
    assets::RgbaImage image;
    image.width = world_width_;
    image.height = world_height_;
    image.pixels.assign(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height), {0, 0, 0, 0});
    for (std::size_t i = 0; i < islands_.size(); ++i) {
        const auto& island = islands_[i];
        for (int fy = 0; fy < island.height; ++fy) {
            for (int fx = 0; fx < island.width; ++fx) {
                const int x = island.x + fx;
                const int y = island.y + fy;
                if (x < 0 || y < 0 || x >= image.width || y >= image.height) continue;
                const auto texture = static_cast<std::uint16_t>(island.gfx_at(fx, fy) >> 8);
                const auto it = mean_colours_.find(texture);
                if (texture == 0 || it == mean_colours_.end() || island.height_at(fx, fy) < 32) continue;
                const auto& c = it->second;
                image.pixels[static_cast<std::size_t>(y * image.width + x)] = {
                    static_cast<std::uint8_t>((c.r + 94) / 2), static_cast<std::uint8_t>((c.g + 94) / 2),
                    static_cast<std::uint8_t>((c.b + 34) / 2), 255};
            }
        }
    }
    for (const auto& city : cities_) {
        if (city.island < 0) continue;
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        const auto& c = assets::kPlayerColours[static_cast<std::size_t>(city_colour(city))];
        for (const auto& block : city.territory) {
            for (int bit = 0; bit < 64; ++bit) {
                if (!((block.mask >> bit) & 1)) continue;
                const int x = island.x + block.x + bit % 8;
                const int y = island.y + block.y + bit / 8;
                if (x < 0 || y < 0 || x >= image.width || y >= image.height) continue;
                auto& p = image.pixels[static_cast<std::size_t>(y * image.width + x)];
                if (p.a == 0) continue;
                p.r = static_cast<std::uint8_t>((p.r + 3*c.r) / 4);
                p.g = static_cast<std::uint8_t>((p.g + 3*c.g) / 4);
                p.b = static_cast<std::uint8_t>((p.b + 3*c.b) / 4);
            }
        }
    }
    world_map_ = make_texture(renderer_, image, SDL_SCALEMODE_LINEAR);
}

void MapView::draw_hud(float lift) {
    (void)lift;
    hud_.draw_frame(layout_);
    // The world map in the parchment's diamond, and the part the map shows.
    if (world_map_) {
        const SDL_FColor white{1, 1, 1, 1};
        SDL_Vertex v[4];
        const SDL_FRect win = minimap_window();
        const float u0 = win.x / static_cast<float>(world_width_), u1 = (win.x + win.w) / static_cast<float>(world_width_);
        const float v0 = win.y / static_cast<float>(world_height_), v1 = (win.y + win.h) / static_cast<float>(world_height_);
        const SDL_FPoint uv[4] = {{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}};  // top, right, bottom, left
        for (int i = 0; i < 4; ++i) v[i] = SDL_Vertex{layout_.diamond[static_cast<std::size_t>(i)], white, uv[i]};
        const int quad[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(renderer_, world_map_.get(), v, 4, quad, 6);
    }
    const Point corners[4] = {camera_.to_world(0, 0), camera_.to_world(camera_.width, 0),
                              camera_.to_world(camera_.width, camera_.height), camera_.to_world(0, camera_.height)};
    const auto window = minimap_window();
    SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 230);
    if (window.w > 0 && window.h > 0) {
        const auto diamond = minimap_diamond();
        for (std::size_t i = 0; i < 4; ++i) {
            const auto start = corners[i], end = corners[(i + 1) % 4];
            float first = 0, last = 1;
            const auto clip_axis = [&](float offset, float delta, float span) {
                if (delta == 0) return offset >= 0 && offset <= span;
                const float a = -offset / delta, b = (span - offset) / delta;
                first = std::max(first, std::min(a, b));
                last = std::min(last, std::max(a, b));
                return first <= last;
            };
            const float dx = end.x - start.x, dy = end.y - start.y;
            const float x = start.x - window.x, y = start.y - window.y;
            if (!clip_axis(x, dx, window.w) || !clip_axis(y, dy, window.h)) continue;
            const auto project = [&](float t) {
                return diamond.project({(x + dx*t) / window.w, (y + dy*t) / window.h});
            };
            const auto a = project(first), b = project(last);
            SDL_RenderLine(renderer_, a.x, a.y, b.x, b.y);
        }
    }
    hud_.draw_map_frame(layout_, {mouse_x_, mouse_y_});
    draw_side_tabs();
    if (build_) {
        draw_build_panel();
    } else if (side_tab_ == SideTab::Player) {
        draw_player_page();
    } else if (side_tab_ == SideTab::Options) {
        draw_options_page();
    } else if (selected_unit_ >= 0 && static_cast<std::size_t>(selected_unit_) < units_.size()) {
        draw_ship_page();
    } else if (selected_building_) {
        draw_building_side_panel();
    } else {
        draw_city_side_panel();
    }
}

// ---------------------------------------------------------------- ships

// Where a unit is drawn now: sailing, between where it was a game second ago and where it is.
static assets::Waypoint drawn_at(const assets::Unit& unit, const std::vector<assets::Waypoint>& before, std::size_t u, double carry) {
    if (unit.route.empty() || u >= before.size()) return assets::Waypoint{unit.x, unit.y};
    const auto t = static_cast<float>(std::clamp(carry, 0.0, 1.0));
    return assets::Waypoint{before[u].x + (unit.x - before[u].x) * t, before[u].y + (unit.y - before[u].y) * t};
}

// The ship under map point (mx, my): its picture stands above its point on the water.
int MapView::unit_at(float mx, float my) const {
    int best = -1;
    float best_d = 0;
    const float r = std::max(14.0f, camera_.zoom * 2.2f);
    for (std::size_t u = 0; u < units_.size(); ++u) {
        if (units_[u].kind != assets::UnitKind::Ship) continue;
        const auto at = drawn_at(units_[u], units_before_, u, clock_carry_);
        const Point a = camera_.to_screen(at.x, at.y, 0);
        if (mx < a.x - r || mx > a.x + r || my < a.y - 2.2f * r || my > a.y + 0.6f * r) continue;
        const float d = std::hypot(mx - a.x, my - (a.y - r));
        if (best < 0 || d < best_d) {
            best = static_cast<int>(u);
            best_d = d;
        }
    }
    return best;
}

void MapView::sail_selected_to(float mx, float my) {
    auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    const int human = human_player();
    if (human < 0 || unit.player != players_[static_cast<std::size_t>(human)].number) {
        build_message_ = "not your ship";
        return;
    }
    const Point p = camera_.to_world(mx, my);
    const int x = static_cast<int>(std::floor(p.x)), y = static_cast<int>(std::floor(p.y));
    const bool had_trade_route = unit.trade.has_value();
    if (!assets::order_sail(world(), selected_unit_, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f)) {
        build_message_ = "no way by water to there";
        return;
    }
    build_message_ = settings_.play ? (had_trade_route ? "Trade route stopped. Manual course set." : "")
                                    : "the ship sails while the game runs (Singleplayer)";
    log_wait();
    assets::Action a;
    a.kind = assets::Action::Kind::Sail;
    a.unit = selected_unit_;
    a.x = x;
    a.y = y;
    actions_.push_back(a);
    units_before_.resize(units_.size());
    units_before_[static_cast<std::size_t>(selected_unit_)] = assets::Waypoint{unit.x, unit.y};
    objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);  // it is drawn apart now
    if (save_path_) save_game(*save_path_);
}

void MapView::draw_sailing_ships(float lift) {
    (void)lift;
    if (!objects_on_ || !camera_.isometric) return;
    for (std::size_t u = 0; u < units_.size(); ++u) {
        const auto& unit = units_[u];
        const auto at = drawn_at(unit, units_before_, u, clock_carry_);
        if (static_cast<int>(u) == selected_unit_) {
            const Point a = camera_.to_screen(at.x, at.y, 0);
            const bool suspended = unit.trade && (unit.trade->paused || unit.trade->pause_requested);
            const auto& route = suspended ? unit.trade->resume_route : unit.route;
            if (unit.trade && unit.trade->plan) {
                // The whole round of a planned route, with a mark at every berth.
                SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 110);
                const auto& plan = *unit.trade->plan;
                for (std::size_t i = 0; i < plan.legs.size(); ++i) {
                    std::vector<SDL_FPoint> leg;
                    const Point from = camera_.to_screen(plan.berths[i].x, plan.berths[i].y, 0);
                    leg.push_back({from.x, from.y});
                    for (const auto& point : plan.legs[i]) {
                        const Point screen = camera_.to_screen(point.x, point.y, 0);
                        leg.push_back({screen.x, screen.y});
                    }
                    SDL_RenderLines(renderer_, leg.data(), static_cast<int>(leg.size()));
                    const SDL_FPoint mark[] = {{from.x, from.y - 4}, {from.x + 6, from.y}, {from.x, from.y + 4}, {from.x - 6, from.y}, {from.x, from.y - 4}};
                    SDL_RenderLines(renderer_, mark, 5);
                }
            }
            if (!route.empty()) {
                std::vector<SDL_FPoint> course;
                course.reserve(route.size() + 2);
                course.push_back({a.x, a.y});
                const auto append = [&](const assets::Waypoint& point) {
                    const Point screen = camera_.to_screen(point.x, point.y, 0);
                    course.push_back({screen.x, screen.y});
                };
                append({unit.x, unit.y});
                for (const auto& point : route) append(point);
                SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
                const SDL_Color colour = suspended ? kGold : SDL_Color{128, 225, 255, 220};
                SDL_SetRenderDrawColor(renderer_, colour.r, colour.g, colour.b, 220);
                SDL_RenderLines(renderer_, course.data(), static_cast<int>(course.size()));
                const auto [x, y] = course.back();
                const SDL_FPoint destination[] = {{x, y - 4}, {x + 6, y}, {x, y + 4}, {x - 6, y}, {x, y - 4}};
                SDL_RenderLines(renderer_, destination, 5);
            }
            // A golden ring marks the selected ship.
            const float r = std::max(10.0f, camera_.zoom * 1.6f);
            SDL_FPoint ring[33];
            for (int k = 0; k <= 32; ++k) {
                const float t = static_cast<float>(k) / 32 * 2 * 3.14159265f;
                ring[k] = SDL_FPoint{a.x + r * std::cos(t), a.y + r * 0.5f * std::sin(t)};
            }
            SDL_SetRenderDrawColor(renderer_, 255, 205, 90, 230);
            SDL_RenderLines(renderer_, ring, 33);
        }
        if (unit.route.empty()) continue;
        objects_.draw_unit(camera_, unit, at.x, at.y, 4, players_);
    }
}

void MapView::draw_collection_carts(float lift) {
    if (!objects_on_ || !camera_.isometric || economy_.collection_carts.empty()) return;
    const int human = human_player();
    if (human < 0) return;
    assets::Unit wagon;
    wagon.figure = 220;  // Figuren.dat: Marktler/Wagen
    wagon.player = players_[static_cast<std::size_t>(human)].number;
    for (const auto& [depot, cart] : economy_.collection_carts) {
        if (cart.route.size() < 2 || cart.delivery_second <= economy_.seconds) continue;
        const auto& island = islands_[static_cast<std::size_t>(std::get<0>(depot))];
        const double elapsed = static_cast<double>(economy_.seconds - cart.departure_second) + clock_carry_;
        const double half_trip = static_cast<double>(cart.delivery_second - cart.departure_second) / 2;
        const double length = static_cast<double>(cart.route.size() - 1);
        const bool returning = elapsed >= half_trip;
        const double leg = returning ? 2 * half_trip - elapsed : elapsed;
        const double along = std::clamp(leg * length / half_trip, 0.0, length);
        // The first and last half fields are inside the buildings.
        if (along < 0.5 || along > length - 0.5) continue;
        const auto segment = static_cast<std::size_t>(returning ? std::ceil(along) - 1 : std::floor(along));
        const auto& a = cart.route[segment];
        const auto& b = cart.route[segment + 1];
        const float t = static_cast<float>(along - static_cast<double>(segment));
        const float dx = static_cast<float>(b.x - a.x), dy = static_cast<float>(b.y - a.y);
        const float heading = returning ? -1.0f : 1.0f;
        wagon.direction = assets::ship_direction(dx * heading, dy * heading) / 2;  // eight sprite directions
        const float x = static_cast<float>(island.x + a.x) + 0.5f + dx * t;
        const float y = static_cast<float>(island.y + a.y) + 0.5f + dy * t;
        const float altitude = std::lerp(static_cast<float>(a.height), static_cast<float>(b.height), t);
        objects_.draw_unit(camera_, wagon, x, y, returning ? 5 : 4, players_, altitude * lift,
                           static_cast<std::uint64_t>(elapsed * 1000));
    }
}

void MapView::draw_tavern_porters(float lift) {
    if (!objects_on_ || !camera_.isometric || economy_.tavern_deliveries.empty()) return;
    const int human = human_player();
    if (human < 0) return;
    assets::Unit porter;
    porter.figure = 221;  // Figuren.dat: Marktler/Träger
    porter.player = players_[static_cast<std::size_t>(human)].number;
    const auto animation_ms = static_cast<std::uint64_t>((static_cast<double>(economy_.seconds) + clock_carry_) * 1000);
    for (const auto& [tavern, delivery] : economy_.tavern_deliveries) {
        const auto& island = islands_[static_cast<std::size_t>(std::get<0>(tavern))];
        const auto [x0, y0] = delivery.route[delivery.position];
        const auto next = delivery.returning ? (delivery.position == 0 ? 0 : delivery.position - 1) :
            std::min(delivery.position + 1, delivery.route.size() - 1);
        const auto [x1, y1] = delivery.route[next];
        const auto dx = static_cast<float>(x1 - x0), dy = static_cast<float>(y1 - y0);
        const bool moving = !delivery.waiting && next != delivery.position;
        const float t = moving ? static_cast<float>(clock_carry_) : 0.0f;
        const float x = static_cast<float>(island.x + x0) + 0.5f + dx * t;
        const float y = static_cast<float>(island.y + y0) + 0.5f + dy * t;
        const auto height = [&](int fx, int fy) {
            return static_cast<float>(std::max<int>(assets::BridgeSpan::deck_height, island.height_at(fx, fy)));
        };
        porter.direction = assets::ship_direction(dx, dy) / 2;
        objects_.draw_unit(camera_, porter, x, y, moving ? 4 : 0, players_,
                           std::lerp(height(x0, y0), height(x1, y1), t) * lift, animation_ms);
    }
}

std::optional<MapView::SelectedBuilding> MapView::building_at(float sx, float sy) const {
    const Point w = camera_.to_world(sx, sy);
    const int x = static_cast<int>(std::floor(w.x));
    const int y = static_cast<int>(std::floor(w.y));
    for (std::size_t i = 0; i < islands_.size(); ++i) {
        const auto& island = islands_[i];
        const int fx = x - island.x;
        const int fy = y - island.y;
        if (fx < 0 || fy < 0 || fx >= island.width || fy >= island.height) continue;
        for (const auto& b : island.buildings) {
            const auto* info = objects_.object(b.id);
            if (!info) continue;
            // A turned object lies across: width and depth swap (presumed for objects that are not square).
            const int w_fields = (b.rotation & 1) ? info->size_y : info->size_x;
            const int h_fields = (b.rotation & 1) ? info->size_x : info->size_y;
            if (fx >= b.x && fy >= b.y && fx < b.x + w_fields && fy < b.y + h_fields) {
                return SelectedBuilding{static_cast<int>(i), b.id, b.x, b.y, b.rotation};
            }
        }
        return std::nullopt;
    }
    return std::nullopt;
}

void MapView::make_building_picture() {
    building_picture_.reset();
    if (!selected_building_) return;
    const auto image = objects_.picture(selected_building_->id, selected_building_->rotation,
                                        static_cast<int>(Hud::kPictureBox.w * 2), static_cast<int>(Hud::kPictureBox.h * 2));
    if (image.width <= 0) return;
    building_picture_ = make_texture(renderer_, image, SDL_SCALEMODE_LINEAR);
    building_picture_w_ = static_cast<float>(image.width);
    building_picture_h_ = static_cast<float>(image.height);
}

void MapView::refresh_selected_building() {
    if (!selected_building_) return;
    auto& selected = *selected_building_;
    const auto& island = islands_[static_cast<std::size_t>(selected.island)];
    if (const auto at = assets::building_covering(island, object_lookup(), selected.x, selected.y)) {
        if (island.buildings[*at].id == selected.id) return;
        selected.id = island.buildings[*at].id;
    } else {
        selected_building_.reset();
        house_details_ = false;
    }
    make_building_picture();
}

// Turns the view by quarters (positive: clockwise), keeping the middle of the map where it is. The
// terrain's back-to-front order and the objects' sprites depend on it, so both are made again.
void MapView::turn_view(int quarters) {
    const Point middle = camera_.to_world(camera_.width / 2, camera_.height / 2);
    camera_.rotation = (camera_.rotation + quarters + 4) & 3;
    camera_.center = middle;
    const Uint64 started = SDL_GetTicksNS();
    build_meshes();
    objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
    SDL_Log("View turned to %d degrees (%.0f ms)", camera_.rotation * 90, static_cast<double>(SDL_GetTicksNS() - started) / 1e6);
}

void MapView::hud_click(Hud::Button button) {
    const float in = 1.25f;
    switch (button) {
    case Hud::Button::MapZoomIn: world_map_zoom_ = std::min(4, world_map_zoom_ * 2); break;
    case Hud::Button::MapZoomOut: world_map_zoom_ = std::max(1, world_map_zoom_ / 2); break;
    case Hud::Button::ViewZoomIn: camera_.zoom_at(in, camera_.width / 2, camera_.height / 2, zoom_range()); break;
    case Hud::Button::ViewZoomOut: camera_.zoom_at(1 / in, camera_.width / 2, camera_.height / 2, zoom_range()); break;
    case Hud::Button::PictureLeft:
    case Hud::Button::PictureRight:
        if (selected_building_) {
            selected_building_->rotation = (selected_building_->rotation + (button == Hud::Button::PictureLeft ? 3 : 1)) & 3;
            make_building_picture();
        }
        break;
    case Hud::Button::PanelClose:
        selected_building_.reset();
        house_details_ = false;
        building_picture_.reset();
        break;
    case Hud::Button::RotateLeft: turn_view(-1); break;
    case Hud::Button::RotateRight: turn_view(1); break;
    case Hud::Button::None: break;
    }
}

// The selected building on the game's building panel: its name, its picture (the arrows turn it),
// what it costs to build, and below the picture its size, its city and, for a house, how many live
// in it at most (Data/BGruppen.dat).
void MapView::draw_building_side_panel() {
    const auto& sel = *selected_building_;
    const auto* info = objects_.object(sel.id);
    if (!info) return;
    const float s = layout_.scale;
    std::string name = info->title;
    if (texts_) {
        if (const auto text = texts_->entry("ANLAGEN", static_cast<int>(info->id))) name = *text;
    }
    if (sel.id == 1342) name = assets::research_name(assets::ResearchTopic::DeepWell);
    if (house_details_) {
        if (const auto status = assets::household_status(economy_, world(), object_lookup(), sel.island, sel.x, sel.y, sel.id)) {
            draw_house_details(*status, name);
            return;
        }
        house_details_ = false;
    }
    if (const auto yard = selected_shipyard()) {
        draw_side_page(name, kGold);
        draw_shipyard(*yard);
        return;
    }
    if (const int city = selected_research_city(); city >= 0) {
        draw_side_page(name, kGold);
        draw_research(city);
        return;
    }
    hud_.draw_building_panel(layout_);
    const SDL_FRect name_box = hud_.on_building_panel(layout_, Hud::kNameBox);
    draw_text(renderer_, name_box.x + (name_box.w - text_width(name, s)) / 2, name_box.y + 6 * s, s, kGold, name);
    if (building_picture_) {
        const SDL_FRect box = hud_.on_building_panel(layout_, Hud::kPictureBox);
        const float fit = std::min({box.w / building_picture_w_, box.h / building_picture_h_, s});
        const SDL_FRect dst{box.x + (box.w - building_picture_w_ * fit) / 2, box.y + (box.h - building_picture_h_ * fit) / 2,
                            building_picture_w_ * fit, building_picture_h_ * fit};
        SDL_RenderTexture(renderer_, building_picture_.get(), nullptr, &dst);
    }
    // Costs: tools, wood, bricks, marble beside their icons, gold in the long box.
    const auto value_in = [&](SDL_FRect box_in_panel, const std::string& text) {
        const SDL_FRect box = hud_.on_building_panel(layout_, box_in_panel);
        draw_text(renderer_, box.x + box.w - text_width(text, s) - 8 * s, box.y + 6 * s, s, kWhite, text);
    };
    for (std::size_t k = 0; k < 4; ++k) value_in(Hud::kCostBoxes[k], std::to_string(info->build_materials[k]));
    value_in(Hud::kCostBoxes[4], std::to_string(info->build_gold));
    // Between the picture and the costs.
    const SDL_FRect below = hud_.on_building_panel(layout_, SDL_FRect{16, 206, 188, 50});
    float y = below.y;
    const auto line = [&](const std::string& text, SDL_Color colour) {
        draw_text(renderer_, below.x, y, 0.9f * s, colour, text);
        y += 15 * s;
    };
    line(std::to_string(info->size_x) + " x " + std::to_string(info->size_y) + " fields", kWhite);
    if (economy_.economy_rules >= assets::EconomyRules::CivicResearch) {
        if (const int bonus = assets::irrigation_bonus(info->id); bonus > 0) {
            line("Fertility +" + std::to_string(bonus) + " pp", kGold);
        } else if (info->kind == "BIBLIOTHEK") {
            line("Knowledge limit +10", kGold);
        }
    }
    for (const auto& city : cities_) {
        if (city.island == sel.island && city.owns(sel.x, sel.y)) {
            const auto& c = assets::kPlayerColours[static_cast<std::size_t>(city_colour(city))];
            line("in " + city.name, SDL_Color{c.r, c.g, c.b, 255});
            break;
        }
    }
    if (economy_.economy_rules != assets::EconomyRules::SharedStock &&
        sel.island >= 0 && static_cast<std::size_t>(sel.island) < islands_.size()) {
        const auto& island = islands_[static_cast<std::size_t>(sel.island)];
        if (const auto fire = island.fires.find({sel.x, sel.y}); fire != island.fires.end()) {
            line("Burns down in " + std::to_string(assets::kFireBurnAge - fire->second.age) + " s", kRed);
        }
        if (economy_.economy_rules >= assets::EconomyRules::CityFires && info->kind == "FEUERWEHR") {
            const auto crew = island.fire_crews.find({sel.x, sel.y});
            if (crew == island.fire_crews.end()) line("Crew ready", kGold);
            else if (crew->second.waiting) line("Crew route blocked", kRed);
            else if (crew->second.returning) line("Crew returning", kGold);
            else if (crew->second.position + 1 == crew->second.route.size()) line("Crew fighting fire", kGold);
            else line("Crew on the way", kGold);
        }
        const auto& buildings = island.buildings;
        const auto it = std::ranges::find_if(buildings, [&](const auto& b) {
            return b.x == sel.x && b.y == sel.y && b.id == sel.id;
        });
        if (economy_.economy_rules >= assets::EconomyRules::OreReserves && assets::is_ore_mine(sel.id)) {
            if (const auto* reserve = assets::ore_reserve_at(island, sel.x, sel.y)) {
                if (reserve->remaining > 0) {
                    line("Ore " + std::to_string(reserve->remaining) + "/" + std::to_string(reserve->initial) + " t", kGold);
                } else if (assets::ore_mine_upgrade(sel.id)) {
                    line("Shallow ore depleted", kRed);
                    line("Upgrade for deep ore", kWhite);
                } else {
                    line("Mining deep ore", kGold);
                }
            } else {
                line("No surveyed reserve", kGrey);
            }
        }
        if (economy_.economy_rules >= assets::EconomyRules::CityHealth) {
            if (it != buildings.end() && it->illness_seconds > 0) line("Household is sick", kRed);
            if (info->kind == "ARZT") {
                line(economy_.research(assets::ResearchTopic::FasterHealing).complete ?
                     "Treats up to 2 homes per ton" : "Treats 1 home per ton", kGold);
                line("Requires medicinal herbs", kWhite);
            }
        }
        if (it != buildings.end() && info->kind == "WIRT" &&
            economy_.economy_rules >= assets::EconomyRules::TavernDeliveries) {
            std::string text = "Alcohol " + std::to_string(it->local_stock) + " t";
            if (const auto trip = economy_.tavern_deliveries.find({sel.island, sel.x, sel.y, sel.id});
                trip != economy_.tavern_deliveries.end()) {
                const auto& delivery = trip->second;
                if (delivery.waiting) {
                    text += "   Blocked";
                } else {
                    const auto last = delivery.route.size() - 1;
                    const auto back = std::max<std::size_t>(1, delivery.returning ? delivery.position : last);
                    const auto eta = delivery.returning ? back : back + std::max<std::size_t>(1, last - delivery.position);
                    text += "   ETA " + std::to_string(eta) + " s";
                }
            }
            line(text, kGold);
        } else if (it != buildings.end() && assets::production_lines(*info, ware_types_, economy_.economy_rules)[1].product >= 0) {
            line("Food " + std::to_string(it->secondary_stock) + " t   Alcohol " +
                 std::to_string(it->local_stock) + " t", kGold);
        } else if (it != buildings.end() && assets::production_wares(*info, ware_types_).product >= 0) {
            if (it->ready_trees >= 0) {
                line("Stock " + std::to_string(it->local_stock) + " t  Trees " + std::to_string(it->ready_trees), kGold);
            } else if (it->crop_yield_percent >= 0) {
                std::string yield = "Stock " + std::to_string(it->local_stock) + " t  Yield " +
                    std::to_string(it->crop_yield_percent) + "%";
                line(yield, kGold);
                if (economy_.economy_rules >= assets::EconomyRules::CropSuitability && island.has_crop_records &&
                    island.climate >= 0 && island.climate < 6) {
                    const auto* crop = assets::special_crop(info->raw);
                    if (crop) line("Island crop limit " + std::to_string(assets::crop_suitability(island, *crop)) + "%", kGold);
                }
            } else if (it->pasture_yield_percent >= 0) {
                line("Stock " + std::to_string(it->local_stock) + " t  Pasture " +
                     std::to_string(it->pasture_yield_percent) + "%", kGold);
            } else {
                line("Local stock: " + std::to_string(it->local_stock) + " t", kGold);
            }
        } else if (it != buildings.end() && it->growth_seconds >= 0 && info->kind == "ROHSTWACHS" &&
                   info->production_seconds > 0) {
            const int percent = static_cast<int>(100 * it->growth_seconds / info->production_seconds);
            line("Crop growth " + std::to_string(percent) + "%", kGold);
        }
    }
    if (bgruppen_) {
        if (const auto* people = bgruppen_->find_class(info->kind)) {
            const auto it = economy_.inhabitants.find({sel.island, sel.x, sel.y, static_cast<int>(sel.id)});
            if (owns_city(selected_city_)) {
                const auto occupied = it == economy_.inhabitants.end() ? 1 : static_cast<int>(it->second + 0.5);
                line(std::to_string(occupied) + " / " + std::to_string(people->max_inhabitants) + " residents", kGold);
                draw_panel_button(house_details_button(), "Household needs");
            } else {
                line("Capacity " + std::to_string(people->max_inhabitants), kWhite);
            }
        }
    }
    if (sel.id == 1302 || sel.id == 1304) {
        const auto check = assets::check_warehouse_upgrade(world(), object_lookup(), sel.island, sel.x, sel.y);
        if (check.id) draw_warehouse_upgrade(check);
    }
    if (const auto* site = assets::production_site(world(), object_lookup(), sel.island, sel.x, sel.y, sel.id)) {
        draw_production_controls(*info, *site);
    }
}

SDL_FRect MapView::production_button(int line) const {
    if (line < 0) return hud_.on_building_panel(layout_, {16, 396, 188, 24});
    return hud_.on_building_panel(layout_, {16.0f + 96.0f * static_cast<float>(line), 368, 92, 23});
}

SDL_FRect MapView::ore_upgrade_button() const {
    return hud_.on_building_panel(layout_, {16, 368, 188, 23});
}

assets::BuildCheck MapView::check_selected_ore_upgrade(int island, const assets::IslandObject& site) {
    const auto id = assets::ore_mine_upgrade(site.id);
    const auto* target = id && economy_.economy_rules >= assets::EconomyRules::MountainMines ? objects_.object(id) : nullptr;
    if (!target) return {};
    return assets::check_build(world(), object_lookup(), *target, island, site.x, site.y, site.rotation);
}

void MapView::draw_production_controls(const assets::AnlageInfo& info, const assets::IslandObject& site) {
    const float s = layout_.scale;
    const auto lines = assets::production_lines(info, ware_types_, economy_.economy_rules);
    const auto panel = hud_.on_building_panel(layout_, {12, 345, 196, 79});
    SDL_SetRenderDrawColor(renderer_, 33, 27, 21, 255);
    SDL_RenderFillRect(renderer_, &panel);
    const auto button = [&](int index, const std::string& label, bool on) {
        const auto box = production_button(index);
        const SDL_FPoint cursor{mouse_x_, mouse_y_};
        const bool hovered = SDL_PointInRectFloat(&cursor, &box);
        SDL_SetRenderDrawColor(renderer_, hovered ? 87 : 58, hovered ? 65 : 45, 30, 255);
        SDL_RenderFillRect(renderer_, &box);
        SDL_SetRenderDrawColor(renderer_, on ? 220 : 122, on ? 174 : 107, on ? 82 : 85, 255);
        SDL_RenderRect(renderer_, &box);
        const float ts = 0.95f * s;
        draw_text(renderer_, box.x + (box.w - text_width(label, ts)) / 2, box.y + 7 * s, ts, on ? kGold : kWhite, label);
    };
    const bool dual = lines[0].product >= 0 && lines[1].product >= 0;
    const bool primary = lines[0].product >= 0 && site.production.primary;
    const bool secondary = lines[1].product >= 0 && site.production.secondary;
    std::string state = production_status_text(info, site);
    const auto upgrade = check_selected_ore_upgrade(selected_building_->island, site);
    if (upgrade.id && !dual) {
        const auto box = ore_upgrade_button();
        if (upgrade.placement.refusal == assets::Refusal::MiningResearch) state = "Requires large mine research";
        else if (upgrade.placement.refusal == assets::Refusal::TooExpensive) state = "Missing " + upgrade.missing;
        else if (!upgrade.ok()) state = assets::refusal_text(upgrade.placement.refusal);
        const SDL_FPoint cursor{mouse_x_, mouse_y_};
        if (upgrade.ok() && SDL_PointInRectFloat(&cursor, &box)) {
            const auto* target = objects_.object(upgrade.id);
            state = assets::missing_for(assets::costs(*target), 0, {}, assets::material_wares(ware_types_));
        }
        draw_panel_button(box, "Upgrade ore mine", upgrade.ok());
    }
    const float label_size = s * 0.9f;
    draw_text(renderer_, panel.x + 6 * s, panel.y + (dual || upgrade.id ? 6 : 18) * s, label_size, kGold,
              fit_text(state, panel.w - 12 * s, label_size));
    if (dual) {
        button(0, std::string("Alcohol ") + (primary ? "on" : "off"), primary);
        button(1, std::string("Food ") + (secondary ? "on" : "off"), secondary);
    }
    button(-1, site.production.paused ? "Resume production" : "Pause production", site.production.paused);
}

bool MapView::click_production_controls(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0 || !selected_building_) return false;
    const auto& sel = *selected_building_;
    const auto* site = assets::production_site(world(), object_lookup(), sel.island, sel.x, sel.y, sel.id);
    if (!site) return false;
    const SDL_FPoint cursor{x, y};
    const auto hit = [&](int index) {
        const auto box = production_button(index);
        return SDL_PointInRectFloat(&cursor, &box);
    };
    const auto upgrade_box = ore_upgrade_button();
    if (assets::ore_mine_upgrade(sel.id) && SDL_PointInRectFloat(&cursor, &upgrade_box)) {
        const auto check = check_selected_ore_upgrade(sel.island, *site);
        if (!check.id) return false;
        if (!check.ok() || !check.placement.replaced_building) return true;
        const int island = sel.island, bx = site->x, by = site->y, rotation = site->rotation;
        const auto result = assets::build(world(), object_lookup(), objects_.object_ids(), check.id, island, bx, by, rotation);
        if (!result.ok()) return true;
        log_wait();
        actions_.push_back(assets::Action{assets::Action::Kind::Build, result.id, island, bx, by, rotation});
        after_change(island);
        return true;
    }
    auto policy = site->production;
    if (hit(-1)) {
        policy.paused = !policy.paused;
    } else {
        const auto lines = assets::production_lines(*objects_.object(sel.id), ware_types_, economy_.economy_rules);
        if (lines[0].product < 0 || lines[1].product < 0) return false;
        if (hit(0)) policy.primary = !policy.primary;
        else if (hit(1)) policy.secondary = !policy.secondary;
        else return false;
    }
    apply_production_policy(sel.island, *site, policy);
    return true;
}

void MapView::focus_fire() {
    for (const auto& island : islands_) {
        if (island.fires.empty()) continue;
        const auto [x, y] = island.fires.begin()->first;
        const auto building = std::ranges::find_if(island.buildings, [&](const auto& b) { return b.x == x && b.y == y; });
        if (building == island.buildings.end()) continue;
        focus_building(island, *building);
        return;
    }
}

bool MapView::is_depleted_mine(const assets::Island& island, const assets::IslandObject& building) const {
    if (economy_.economy_rules < assets::EconomyRules::OreReserves || !assets::ore_mine_upgrade(building.id)) return false;
    const auto* reserve = assets::ore_reserve_at(island, building.x, building.y);
    return reserve && reserve->remaining == 0;
}

void MapView::focus_depleted_mine() {
    const auto human = human_player();
    if (human < 0) return;
    const int player = players_[static_cast<std::size_t>(human)].number;
    focus_next_building(last_mine_focus_, [&](int index, const auto& b) {
        if (!is_depleted_mine(islands_[static_cast<std::size_t>(index)], b)) return false;
        return std::ranges::any_of(cities_, [&](const auto& city) {
            return city.island == index && city.player == player && city.owns(b.x, b.y);
        });
    });
}

void MapView::focus_illness() {
    focus_next_building(last_illness_focus_, [](const auto&, const auto& b) { return b.illness_seconds > 0; });
}

void MapView::focus_next_building(std::optional<std::tuple<int, int, int>>& cursor,
                                const std::function<bool(int, const assets::IslandObject&)>& matches) {
    using Position = std::tuple<int, int, int>;
    std::optional<Position> first;
    std::optional<Position> next;
    for (std::size_t i = 0; i < islands_.size(); ++i) {
        for (const auto& b : islands_[i].buildings) {
            if (!matches(static_cast<int>(i), b)) continue;
            const Position key{static_cast<int>(i), b.y, b.x};
            if (!first || key < *first) first = key;
            if ((!cursor || key > *cursor) && (!next || key < *next)) next = key;
        }
    }
    cursor = next ? next : first;
    if (!cursor) return;
    const auto [i, y, x] = *cursor;
    const auto& island = islands_[static_cast<std::size_t>(i)];
    const auto building = std::ranges::find_if(island.buildings, [&](const auto& b) {
        return b.x == x && b.y == y && matches(i, b);
    });
    if (building != island.buildings.end()) focus_building(island, *building);
}

void MapView::focus_building(const assets::Island& island, const assets::IslandObject& building) {
    const auto* info = objects_.object(building.id);
    const auto area = info ? assets::footprint(*info, building.x, building.y, building.rotation) :
                            assets::Footprint{building.x, building.y};
    camera_.center = {static_cast<float>(island.x + area.x) + static_cast<float>(area.width) / 2,
                      static_cast<float>(island.y + area.y) + static_cast<float>(area.height) / 2};
    camera_.zoom = zoom_range().clamp(std::max(camera_.zoom, 16.0f));
    update_hover_at_mouse();
}

void MapView::draw_fire_incidents(float lift) {
    if (economy_.economy_rules < assets::EconomyRules::CityFires) return;
    const bool effects = objects_on_ && camera_.isometric && camera_.zoom >= Camera::kDetailedTerrainZoom;
    const float phase = static_cast<float>(clock_carry_);
    const auto animation_ms = settings_.time_ms.value_or(static_cast<std::uint64_t>(
        (static_cast<double>(economy_.seconds) + clock_carry_) * 1000));
    const auto visible = [&](Point screen) {
        const float margin = 4 * camera_.zoom;
        return screen.x >= -margin && screen.y >= -margin && screen.x <= camera_.width + margin &&
               screen.y <= camera_.height + margin;
    };
    assets::Unit flame;
    flame.figure = 1596;
    flame.player = -1;
    assets::Unit firefighter;
    firefighter.figure = 145;
    firefighter.player = -1;
    for (const auto& island : islands_) {
        for (const auto& [tile, fire] : island.fires) {
            const auto [fx, fy] = tile;
            const auto building = std::ranges::find_if(island.buildings, [&](const auto& b) { return b.x == fx && b.y == fy; });
            if (building == island.buildings.end()) continue;
            const auto* info = objects_.object(building->id);
            if (!info) continue;
            const auto area = assets::footprint(*info, fx, fy, building->rotation);
            const float x = static_cast<float>(island.x + fx) + static_cast<float>(area.width) / 2;
            const float y = static_cast<float>(island.y + fy) + static_cast<float>(area.height) / 2;
            const float base = static_cast<float>(building->height) * lift;
            float roof = base + 1.25f;
            for (const auto& fire_pos : info->fire_positions) roof = std::max(roof, base + fire_pos.lift);
            const auto point = camera_.to_screen(x, y, roof);
            if (!visible(point)) continue;
            if (effects && info->fire_positions.empty()) {
                objects_.draw_unit(camera_, flame, x, y, 0, {}, roof, animation_ms);
            } else if (effects) {
                for (std::size_t i = 0; i < info->fire_positions.size(); ++i) {
                    const auto& fire_pos = info->fire_positions[i];
                    const auto place = assets::turn_entrance(*info, {static_cast<float>(info->size_x) / 2 + fire_pos.x,
                                                                  static_cast<float>(info->size_y) / 2 + fire_pos.y},
                                                              building->rotation);
                    objects_.draw_unit(camera_, flame, static_cast<float>(island.x + fx) + place.x,
                                       static_cast<float>(island.y + fy) + place.y, 0, {}, base + fire_pos.lift, animation_ms + i * 173);
                }
            }
            const float size = std::clamp(camera_.zoom * 0.45f, 6.0f, 11.0f);
            const SDL_FRect badge{point.x - size, point.y - (effects ? 3 * size : size), 2 * size, 2 * size};
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer_, 88, 27, 18, 248);
            SDL_RenderFillRect(renderer_, &badge);
            SDL_SetRenderDrawColor(renderer_, 252, 172, 91, 255);
            SDL_RenderRect(renderer_, &badge);
            const float text_scale = size / 9.0f;
            draw_text(renderer_, point.x - text_width("!", text_scale) / 2, badge.y + size - 4 * text_scale, text_scale, kWhite, "!");
        }
        if (!effects) continue;
        for (const auto& [station, crew] : island.fire_crews) {
            const auto [ax, ay] = crew.route[crew.position];
            const bool fighting = !crew.returning && crew.position + 1 == crew.route.size();
            const auto next = crew.returning ? (crew.position > 0 ? crew.position - 1 : 0) :
                              std::min(crew.position + 1, crew.route.size() - 1);
            const auto [bx, by] = crew.route[next];
            const float t = crew.waiting || next == crew.position ? 0.0f : phase;
            const float x = static_cast<float>(island.x + ax) + 0.5f + static_cast<float>(bx - ax) * t;
            const float y = static_cast<float>(island.y + ay) + 0.5f + static_cast<float>(by - ay) * t;
            const auto height = [&](int fx, int fy) { return static_cast<float>(std::max<int>(48, island.height_at(fx, fy))); };
            const float elevation = std::lerp(height(ax, ay), height(bx, by), t) * lift;
            if (!visible(camera_.to_screen(x, y, elevation))) continue;
            const auto [dx, dy] = fighting ? std::pair{crew.target.first - ax, crew.target.second - ay} :
                                              std::pair{bx - ax, by - ay};
            firefighter.direction = assets::ship_direction(static_cast<float>(dx), static_cast<float>(dy)) / 2;
            objects_.draw_unit(camera_, firefighter, x, y, fighting ? 12 : 4, {}, elevation, crew.waiting ? 0 : animation_ms);
        }
    }
}

void MapView::draw_paused_production(float lift) {
    if (!objects_on_ || !camera_.isometric || camera_.zoom < Camera::kDetailedTerrainZoom ||
        economy_.economy_rules < assets::EconomyRules::ProductionControls) return;
    std::set<std::tuple<int, int, int, int>> seen;
    const float s = std::clamp(camera_.zoom / 22.0f, 0.75f, 1.25f);
    for (std::size_t i = 0; i < islands_.size(); ++i) {
        const auto& island = islands_[i];
        for (const auto& b : island.buildings) {
            const auto& policy = b.production;
            if (!policy.paused && (policy.primary || policy.secondary)) continue;
            if (!seen.emplace(static_cast<int>(i), b.x, b.y, b.id).second) continue;
            const auto* info = objects_.object(b.id);
            if (!info) continue;
            const auto f = assets::footprint(*info, b.x, b.y, b.rotation);
            const float x = static_cast<float>(island.x + b.x) + static_cast<float>(f.width) / 2;
            const float y = static_cast<float>(island.y + b.y) + static_cast<float>(f.height) / 2;
            const auto point = camera_.to_screen(x, y, static_cast<float>(b.height) * lift);
            const SDL_FRect badge{point.x - 12 * s, point.y - 2 * camera_.zoom - 8 * s, 24 * s, 15 * s};
            if (badge.x + badge.w < 0 || badge.y + badge.h < 0 || badge.x > camera_.width || badge.y > camera_.height) continue;
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer_, 34, 28, 23, 220);
            SDL_RenderFillRect(renderer_, &badge);
            draw_text(renderer_, badge.x + (badge.w - text_width("Zz", s)) / 2, badge.y + 3 * s, s, kGold, "Zz");
        }
    }
}

SDL_FRect MapView::warehouse_upgrade_button() const {
    return hud_.on_building_panel(layout_, SDL_FRect{16, 393, 188, 28});
}

void MapView::draw_warehouse_upgrade(const assets::WarehouseUpgrade& check) {
    const float s = layout_.scale;
    const auto area = hud_.on_building_panel(layout_, SDL_FRect{12, 347, 196, 74});
    SDL_SetRenderDrawColor(renderer_, 31, 26, 21, 255);
    SDL_RenderFillRect(renderer_, &area);
    const auto price = assets::missing_for(check.price, 0, {}, assets::material_wares(ware_types_));
    const float next = draw_wrapped(area.x + 4 * s, area.y + 4 * s, area.w - 8 * s, 0.9f * s, kWhite, price);
    if (!check.ok()) {
        const std::string reason = check.refusal == assets::Refusal::Locked ? "Needs " + english_classes(check.missing) :
                                  "Missing " + check.missing;
        draw_wrapped(area.x + 4 * s, next, area.w - 8 * s, 0.85f * s, kRed, reason);
    }
    const auto button = warehouse_upgrade_button();
    SDL_SetRenderDrawColor(renderer_, 51, 41, 29, 255);
    SDL_RenderFillRect(renderer_, &button);
    SDL_SetRenderDrawColor(renderer_, 133, 104, 64, 255);
    SDL_RenderRect(renderer_, &button);
    draw_text(renderer_, button.x + 6 * s, button.y + 8 * s, 0.95f * s, check.ok() ? kGold : kGrey,
              check.id == 1304 ? "Upgrade to Warehouse II" : "Upgrade to Warehouse III");
}

bool MapView::click_warehouse_upgrade(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0 || !selected_building_) return false;
    auto& sel = *selected_building_;
    if (sel.id != 1302 && sel.id != 1304) return false;
    const auto button = warehouse_upgrade_button();
    if (x < button.x || y < button.y || x >= button.x + button.w || y >= button.y + button.h) return false;
    const auto check = assets::upgrade_warehouse(world(), object_lookup(), sel.island, sel.x, sel.y,
                                                 sel.id == 1302 ? 1304 : 1306);
    if (!check.ok()) return check.id != 0;
    log_wait();
    actions_.push_back(assets::Action{assets::Action::Kind::UpgradeWarehouse, check.id, sel.island, sel.x, sel.y});
    sel.id = check.id;
    make_building_picture();
    after_change(sel.island);
    return true;
}

// The selected city on the side bar's stone: name, owner, territory, and its stock as the game's
// ware icons with their tons.
// A text with the German class names (PIONIER, ...) in English and lower case.
std::string MapView::english_classes(std::string text) const {
    for (const char* german : {"PIONIER", "SIEDLER", "BUERGER", "KAUFLEUTE", "ARISTOKRATEN"}) {
        if (const auto at = text.find(german); at != std::string::npos) {
            std::string english = class_name(german);
            english[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(english[0])));
            text.replace(at, std::strlen(german), english);
        }
    }
    return text;
}

// The English name of a class of inhabitants (BGruppen.dat names them in German).
std::string MapView::class_name(const std::string& people) const {
    static const std::pair<const char*, const char*> kNames[] = {
        {"PIONIER", "Pioneers"}, {"SIEDLER", "Settlers"}, {"BUERGER", "Citizens"}, {"KAUFLEUTE", "Merchants"}, {"ARISTOKRATEN", "Aristocrats"}};
    for (const auto& [german, english] : kNames) {
        if (people == german) return english;
    }
    return people;
}

// ---------------------------------------------------------------- building

assets::ObjectLookup MapView::object_lookup() const {
    return [this](std::uint16_t id) { return objects_.object(id); };
}

void MapView::toggle_build() {
    close_save_browser();
    if (build_) {
        road_drag_.reset();
        area_drag_.reset();
        build_.reset();
        hover_.reset();
        building_picture_.reset();
        side_tab_ = SideTab::Info;
        return;
    }
    if (!hud_active()) {
        build_message_ = "building needs the game's frame (key U)";
        return;
    }
    load_build_menu();
    if (build_menu_.empty()) {
        build_message_ = "no build menu (Texte.dat)";
        return;
    }
    build_ = Build{};
    side_tab_ = SideTab::Build;
    selected_building_.reset();
    house_details_ = false;
    building_picture_.reset();
    build_message_.clear();
}

void MapView::toggle_demolition() {
    if (!build_) toggle_build();
    if (!build_) return;
    road_drag_.reset();
    area_drag_.reset();
    build_->demolish = !build_->demolish;
    build_message_.clear();
    update_hover_at_mouse();
}

SDL_FRect MapView::demolition_button() const {
    const float s = layout_.scale;
    const auto& p = layout_.panel;
    return {p.x + p.w - 57*s, std::min(p.y + p.h - 57*s, p.y + 533*s), 53*s, 53*s};
}

// The tabs' icons in a row at the top of the stone panel, then the chosen tab's buttons as rows; the
// picture of the chosen building at the bottom.
std::vector<MapView::PanelItem> MapView::build_panel_items() const {
    std::vector<PanelItem> items;
    if (!build_) return items;
    const auto g = build_grid();
    // The categories down the left (VIEWBAUTAB), as in the game.
    for (std::size_t t = 0; t < build_menu_.size(); ++t) {
        items.push_back(PanelItem{SDL_FRect{g.tabs_left, g.top + g.tab_h * static_cast<float>(t), g.tab_w, g.tab_h}, static_cast<int>(t), -1});
    }
    const auto& tab = build_menu_[static_cast<std::size_t>(build_->tab)];
    for (int r = 0; r < g.rows; ++r) {
        for (int c = 0; c < kBuildColumns; ++c) {
            const int b = (build_->scroll + r) * kBuildColumns + c;
            if (b >= static_cast<int>(tab.buttons.size())) break;
            if (tab.buttons[static_cast<std::size_t>(b)].name.empty()) continue;
            items.push_back(PanelItem{SDL_FRect{g.left + g.cell * static_cast<float>(c) + g.gap / 2, g.top + g.cell * static_cast<float>(r) + g.gap / 2,
                                                g.cell - g.gap, g.cell - g.gap},
                                      -1, b});
        }
    }
    return items;
}

// Where the build menu's parts lie below the plank: the categories in a column at the left, the
// buttons' icons in a grid of kBuildColumns beside them (scrolled by rows), the chosen building below.
MapView::BuildGrid MapView::build_grid() const {
    BuildGrid g;
    const float s = layout_.scale;
    const SDL_FRect& p = layout_.panel;
    g.top = side_content_top() + 13*s;
    g.tabs_left = p.x - 18*s;
    g.tab_w = 42*s;
    g.tab_h = 46*s;
    g.left = p.x + 26*s;
    g.cell = 52*s;
    g.gap = 2*s;
    const float detail_limit = std::min(demolition_button().y - 24*s, p.y + p.h - 122*s);
    g.rows = std::max(1, static_cast<int>((detail_limit - g.top) / g.cell));
    g.info_top = g.top + static_cast<float>(g.rows)*g.cell + 8*s;
    return g;
}

// The side panel below the world map, as in the game: four tabs (MAINTAB: build, player, info,
// options), a wooden plank with the title, the page below it.
SDL_FRect MapView::side_tab_rect(int k) const {
    const float s = layout_.scale;
    return {layout_.panel.x + 61*static_cast<float>(k)*s, layout_.panel.y, 61*s, 63*s};
}
float MapView::side_content_top() const { return layout_.panel.y + (63 + 48) * layout_.scale; }

void MapView::draw_side_page(const std::string& title, SDL_Color colour) {
    const float s = layout_.scale;
    const SDL_FRect& p = layout_.panel;
    if (side_tab_ == SideTab::Options && !settings_page_) {
        const char* background = "OPTION_BACKGROUND";
        if (audio_page_ == AudioPage::Music) background = "OPTION_BACKGROUND_LIST";
        else if (save_browser_ && audio_page_ == AudioPage::None) background = "OPTION_BK_SAVELIST";
        hud_.draw_panel_background(layout_, "VIEWINFOPIONIERMAIN_BK");
        hud_.draw_panel_background(layout_, background, 56.0f);
    } else {
        hud_.draw_panel_background(layout_, "VIEWINFOPIONIERMAIN_BK");
    }
    draw_side_heading({p.x + 2*s, p.y + 63*s, 241*s, 48*s}, title, colour);
}

void MapView::draw_side_heading(SDL_FRect heading, const std::string& title, SDL_Color colour, const char* plank) {
    const float s = layout_.scale;
    if (!hud_.draw_icon(plank, heading)) {
        SDL_SetRenderDrawColor(renderer_, 70, 50, 27, 255);
        SDL_RenderFillRect(renderer_, &heading);
    }
    const float size = (side_tab_ == SideTab::Options ? 1.72f : 1.5f)*s;
    const auto label = fit_text(title, heading.w - 24*s, size);
    const float x = heading.x + (heading.w - text_width(label, size)) / 2;
    const float y = heading.y + (heading.h - kGlyph*size) / 2;
    draw_text(renderer_, x, y, size, colour, label);
}

void MapView::draw_panel_button(SDL_FRect rect, const std::string& label, bool enabled, bool active) {
    const SDL_FPoint mouse{mouse_x_, mouse_y_};
    const float s = layout_.scale;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 31, 57, 72, (active || (enabled && SDL_PointInRectFloat(&mouse, &rect))) ? 235 : 190);
    SDL_RenderFillRect(renderer_, &rect);
    SDL_SetRenderDrawColor(renderer_, 200, 165, 90, active ? 255 : 135);
    SDL_RenderRect(renderer_, &rect);
    draw_text(renderer_, rect.x + (rect.w - text_width(label, s)) / 2, rect.y + (rect.h - kGlyph * s) / 2,
              s, enabled ? (active ? kGold : kWhite) : kGrey, label);
}

void MapView::draw_side_tabs() {
    constexpr std::array names{"Build", "Player", "Info", "Options"};
    for (std::size_t k = 0; k < names.size(); ++k) {
        const bool active = static_cast<std::size_t>(build_ ? SideTab::Build : side_tab_) == k;
        const auto tab = side_tab_rect(static_cast<int>(k));
        const auto icon = "MAINTAB#" + std::to_string(k + (active ? 4 : 0));
        if (!hud_.draw_icon(icon, tab)) draw_panel_button(tab, names[k], true, active);
    }
}

std::vector<std::pair<SDL_FRect, MapView::OptionAction>> MapView::status_time_buttons() const {
    const float s = layout_.scale;
    const auto& bar = layout_.bottom;
    if (!hud_active() || !hud_help_ || !settings_.play || source_ != MapSource::Scenarios || bar.w < 755*s) return {};
    const float gap = 2*s, speed_width = 24*s, pause_width = 45*s, h = 23*s;
    const float y = bar.y + (bar.h - h) / 2;
    float x = bar.x + bar.w - 36*s - pause_width - 4 * (speed_width + gap);
    std::vector<std::pair<SDL_FRect, OptionAction>> buttons;
    buttons.push_back({{x, y, pause_width, h}, OptionAction::Pause});
    x += pause_width + gap;
    for (const auto action : {OptionAction::Speed1, OptionAction::Speed2, OptionAction::Speed4, OptionAction::Speed8}) {
        buttons.push_back({{x, y, speed_width, h}, action});
        x += speed_width + gap;
    }
    return buttons;
}

SDL_FRect MapView::status_help_rect() const {
    const auto& bar = layout_.bottom;
    const float s = layout_.scale;
    return {bar.x + bar.w - 34*s, bar.y, 34*s, bar.h};
}

bool MapView::click_status_bar(float x, float y) {
    if (!hud_active()) return false;
    const SDL_FPoint cursor{x, y};
    const auto help = status_help_rect();
    if (SDL_PointInRectFloat(&cursor, &help)) {
        option_clicked(OptionAction::ActiveHelp);
        return true;
    }
    for (std::size_t i = 0; i < status_alerts_.size(); ++i) {
        if (!SDL_PointInRectFloat(&cursor, &status_alerts_[i])) continue;
        if (i == 0) focus_fire();
        if (i == 1) focus_illness();
        if (i == 2) focus_depleted_mine();
        if (i == 3) focus_route_warning();
        return true;
    }
    for (const auto& [rect, action] : status_time_buttons()) {
        if (!SDL_PointInRectFloat(&cursor, &rect)) continue;
        option_clicked(action);
        return true;
    }
    return false;
}

std::optional<assets::Costs> MapView::status_construction_cost() const {
    if (!build_ || !build_->id || build_->demolish) return std::nullopt;
    if (road_drag_ && road_drag_->end.island >= 0) return road_drag_->preview.cost;
    if (area_drag_ && area_drag_->moved && area_drag_->end.island >= 0) return area_drag_->planting.cost;
    if (hover_ && !hover_bridge_.empty()) return hover_bridge_cost_;
    const auto id = hover_ && hover_building_id_ ? hover_building_id_ : build_->id;
    const auto* object = objects_.object(id);
    return object ? std::optional{assets::costs(*object)} : std::nullopt;
}

void MapView::draw_crop_meter(SDL_FRect icon, int percent) {
    const float s = layout_.scale;
    const SDL_FRect meter{icon.x + 25*s, icon.y + s/2, 5*s, 29*s};
    const float fill = meter.h * static_cast<float>(percent) / 100;
    const SDL_FRect green{meter.x, meter.y + meter.h - fill, meter.w, fill};
    SDL_SetRenderDrawColor(renderer_, 23, 23, 19, 255);
    SDL_RenderFillRect(renderer_, &meter);
    float width = 0, height = 0;
    if (SDL_Texture* texture = hud_.texture("STATUSBAR_BALKEN", &width, &height)) {
        const float visible = height * static_cast<float>(percent) / 100;
        const SDL_FRect src{0, height - visible, width, visible};
        SDL_RenderTexture(renderer_, texture, &src, &green);
    } else {
        SDL_SetRenderDrawColor(renderer_, 77, 185, 56, 255);
        SDL_RenderFillRect(renderer_, &green);
    }
}

void MapView::draw_status_bar(std::string title, const std::string& short_title,
                              std::size_t fires, std::size_t sick, bool ore) {
    const auto& bar = layout_.bottom;
    const float s = layout_.scale;
    const float y = bar.y + (bar.h - 24*s) / 2;
    const auto help = status_help_rect();
    const auto buttons = status_time_buttons();
    if (!hud_.draw_icon("STATUSBAR_FRAGEZEICHEN", help)) draw_panel_button(help, "?", true, hud_help_);
    for (const auto& [rect, action] : buttons) {
        if (action == OptionAction::Pause) {
            draw_panel_button(rect, paused_ ? "Run" : "Pause", true, paused_);
        } else {
            const int multiplier = 1 << (static_cast<int>(action) - static_cast<int>(OptionAction::Speed1));
            draw_panel_button(rect, "x" + std::to_string(multiplier), true, !paused_ && speed_ == multiplier);
        }
    }
    const float right = (buttons.empty() ? help.x : buttons.front().first.x) - 6*s;
    const SDL_FPoint pointer{mouse_x_, mouse_y_};
    std::string tooltip;
    float x = bar.x;
    const auto counter = [&](const char* tag, const std::string& status_icon, int icon, float icon_width,
                             const std::string& value, const char* label, SDL_Color colour = kWhite) {
        const float number_scale = 1.25f*s;
        const float w = text_width(value, number_scale) + (icon_width + 4)*s;
        const SDL_FRect box{x, bar.y, w, bar.h};
        if (box.x + box.w > right) return;
        const SDL_FRect badge{x, bar.y, icon_width*s, bar.h};
        if (!hud_.draw_icon(status_icon, badge) &&
            (icon < 0 || !hud_.draw_ware_icon(static_cast<std::size_t>(icon), badge))) {
            draw_text(renderer_, x + (badge.w - text_width(tag, s)) / 2, y + 8*s, s, kGold, tag);
        }
        const float text_x = x + icon_width*s;
        const float text_y = y + (24*s - kGlyph*number_scale) / 2;
        draw_text(renderer_, text_x, text_y, number_scale, colour, value);
        if (SDL_PointInRectFloat(&pointer, &box)) tooltip = label;
        x += w;
    };

    const int human = human_player();
    if (human >= 0) {
        const auto& player = players_[static_cast<std::size_t>(human)];
        const SDL_FPoint point{pointer.x - map_rect_.x, pointer.y - map_rect_.y};
        const bool over_world = SDL_PointInRectFloat(&pointer, &map_rect_) &&
                                !from_world_map(pointer.x, pointer.y) && !over_option_tabs(pointer);
        const auto field = over_world ? field_at(point.x, point.y) : std::nullopt;
        bool over_land = false;
        if (over_world) {
            status_island_ = -1;
            if (field) {
                const auto& island = islands_[static_cast<std::size_t>(field->island)];
                over_land = !assets::is_water(world(), island.x + field->x, island.y + field->y);
                if (over_land && (!playing_scenario() || island.surveyed_by(player.number) ||
                                  std::ranges::any_of(cities_, [&](const auto& city) {
                                      return city.player == player.number && city.island == field->island;
                                  }))) {
                    status_island_ = field->island;
                }
            }
        }
        int crop_island = status_island_;
        if (crop_island < 0 && !over_land && owns_selected_ship()) {
            crop_island = assets::nearest_survey_island(world(), units_[static_cast<std::size_t>(selected_unit_)]);
        }
        int city = -1;
        if (field) {
            for (std::size_t i = 0; i < cities_.size(); ++i) {
                if (cities_[i].island == field->island && cities_[i].owns(field->x, field->y)) {
                    city = static_cast<int>(i);
                    break;
                }
            }
        }
        if (over_world) status_city_ = city;
        const int warehouse = owns_city(city) ? city : owns_city(selected_city_) ? selected_city_ : -1;
        const auto cost = status_construction_cost();
        const bool drag_cost = (road_drag_ && road_drag_->end.island >= 0) ||
                               (area_drag_ && area_drag_->moved && area_drag_->end.island >= 0);
        const bool founding = cost && !drag_cost && hover_ && hover_founds_;
        const int paying_city = cost && !drag_cost && hover_ && owns_city(hover_city_) ? hover_city_ : warehouse;
        const bool blink = (SDL_GetTicks() / 360) % 2 == 0;
        constexpr SDL_Color blue{152, 203, 255, 255};
        const auto price_colour = [&](bool shortfall) { return !cost ? kWhite : shortfall && blink ? kRed : blue; };
        counter("G", "STATUSBAR_GELDSYMBOL", -1, 33, std::to_string(cost ? cost->gold : player.money),
                cost ? "Construction cost" : "Treasury", price_colour(cost && player.money < cost->gold));
        const auto materials = assets::material_wares(ware_types_);
        constexpr std::array tags{"T", "W", "B", "M"};
        constexpr std::array labels{"Tools", "Wood", "Bricks", "Marble"};
        for (std::size_t i = 0; i < materials.size(); ++i) {
            const int ware = materials[i];
            if (ware < 0 || static_cast<std::size_t>(ware) >= ware_icon_.size()) continue;
            long long stock = 0;
            if (founding) {
                if (hover_funding_ship_ >= 0 && static_cast<std::size_t>(hover_funding_ship_) < units_.size()) {
                    for (const auto& hold : units_[static_cast<std::size_t>(hover_funding_ship_)].cargo) {
                        if (hold.ware == ware) stock += hold.tons;
                    }
                }
            } else {
                for (std::size_t c = 0; c < cities_.size(); ++c) {
                    if (cities_[c].player != player.number || (paying_city >= 0 && static_cast<int>(c) != paying_city)) continue;
                    if (static_cast<std::size_t>(ware) < cities_[c].stock.size()) stock += cities_[c].stock[static_cast<std::size_t>(ware)];
                }
            }
            const std::string label = std::string(labels[i]) +
                (founding ? " | founding ship" : drag_cost ? " | planned cost" : cost ? " | construction cost" :
                 warehouse >= 0 ? " | town stock" : " | total stock");
            x = std::max(x, bar.x + (130 + 60*static_cast<float>(i))*s);
            counter(tags[i], "STATUSBAR_BAUMAT#" + std::to_string(i), ware_icon_[static_cast<std::size_t>(ware)], 30,
                    std::to_string(cost ? cost->materials[i] : stock), label.c_str(),
                    price_colour(cost && !drag_cost && stock < cost->materials[i]));
        }
        const int population_city = status_city_ >= 0 ? status_city_ : warehouse;
        const bool foreign_population = population_city >= 0 && !owns_city(population_city);
        double inhabitants = last_step_.inhabitants;
        if (population_city >= 0) {
            const auto stamp = std::tuple{population_city, economy_.seconds, actions_.size()};
            if (status_population_stamp_ != stamp) {
                status_population_stamp_ = stamp;
                status_population_ = 0;
                if (foreign_population) {
                    status_population_ = assets::city_housing_capacity(world(), object_lookup(), population_city);
                } else {
                    for (const auto& group : assets::city_people(economy_, world(), object_lookup(), population_city)) {
                        status_population_ += group.inhabitants;
                    }
                }
            }
            inhabitants = status_population_;
        }
        x = std::max(x, bar.x + 400*s);
        const auto population = foreign_population
            ? bgruppen_ ? "Max " + std::to_string(std::llround(inhabitants)) : std::string("-")
            : std::to_string(std::llround(inhabitants));
        counter("P", "STATUSBAR_EINWOHNER", -1, 40, population,
                foreign_population ? "Foreign city housing capacity" :
                population_city >= 0 ? "City population" : "Residents in your cities");

        if (crop_island >= 0) {
            const auto& island = islands_[static_cast<std::size_t>(crop_island)];
            x = std::max(x, bar.x + 546*s);
            for (const auto& crop : assets::special_crops()) {
                const int percent = assets::crop_suitability(island, crop);
                if (percent == 0) continue;
                if (x + 34*s > right) break;
                const SDL_FRect icon{x, bar.y + (bar.h - 30*s) / 2, 30*s, 30*s};
                if (!hud_.draw_icon("STATUSBAR_ROSHTOFFE#" + std::to_string(crop.icon), icon)) continue;
                draw_crop_meter(icon, percent);
                if (SDL_PointInRectFloat(&pointer, &icon)) {
                    const auto name = texts_ ? texts_->line("WARE_ANBAU", crop.icon, crop.label) : std::string(crop.label);
                    tooltip = name + " " + std::to_string(percent) + "%";
                }
                x += 41*s;
            }
        }
    } else {
        const float width = right - x;
        if (text_width(title, s) > width) title = short_title;
        draw_text(renderer_, x, y + 8*s, s, kWhite, fit_text(std::move(title), width, s));
    }

    status_alerts_ = {};
    if (human >= 0) {
        const auto failed_routes = static_cast<std::size_t>(std::ranges::count_if(units_, [&](const auto& ship) {
            return ship.kind == assets::UnitKind::Ship && ship.holds > 0 && ship.player == players_[static_cast<std::size_t>(human)].number &&
                ship.trade && ship.trade->failed_pickups >= 3;
        }));
        const std::array counts{fires, sick, static_cast<std::size_t>(ore), failed_routes};
        constexpr std::array keys{"F", "J", "K", "!"};
        constexpr std::array icons{"STATUSBAR_FIRE", "STATUSBAR_ILLNESS", "STATUSBAR_ORE", ""};
        constexpr std::array labels{"Locate a fire", "Locate a sick household", "Locate depleted ore", "Route: 3 skipped actions; locate ship"};
        float alert_x = bar.x;
        for (std::size_t i = 0; i < counts.size(); ++i) {
            if (!counts[i]) continue;
            auto& box = status_alerts_[i];
            box = {alert_x, bar.y - 35*s, 35*s, 35*s};
            if (!hud_.draw_icon(icons[i], box)) draw_panel_button(box, keys[i], true);
            if (SDL_PointInRectFloat(&pointer, &box)) {
                tooltip = labels[i];
                if (counts[i] > 1) tooltip += " (" + std::to_string(counts[i]) + ")";
            }
            alert_x += box.w;
        }
    }
    if (hud_help_ && settings_.play && source_ == MapSource::Scenarios) {
        char clock[32];
        std::snprintf(clock, sizeof clock, "%lld:%02lld", static_cast<long long>(economy_.seconds / 60),
                      static_cast<long long>(economy_.seconds % 60));
        const float clock_x = right - text_width(clock, s);
        if (clock_x > x + 8*s) draw_text(renderer_, clock_x, y + 8*s, s, paused_ ? kGold : kWhite, clock);
    }
    if (SDL_PointInRectFloat(&pointer, &help)) tooltip = "Controls and map details";
    if (!tooltip.empty()) {
        const float w = text_width(tooltip, s) + 14*s;
        const SDL_FRect tip{std::clamp(pointer.x - w/2, 4*s, std::max(4*s, bar.w - w - 4*s)), bar.y - (pointer.y < bar.y ? 57 : 26)*s, w, 23*s};
        SDL_SetRenderDrawColor(renderer_, 23, 38, 49, 255);
        SDL_RenderFillRect(renderer_, &tip);
        draw_text(renderer_, tip.x + 7*s, tip.y + 7*s, s, kWhite, tooltip);
    }
}

namespace {

struct OptionIcon {
    SDL_FRect bounds;
    const char* texture;
    const char* label;
};

// Coordinates are relative to the sidebar and the bottom of its title plank.
constexpr std::array kOptionIcons{
    OptionIcon{{25, 55, 74, 62}, "ADDON_SPIELERSTATISTIK", "Player statistics"},
    OptionIcon{{155, 64, 69, 62}, "OPTION_GAMESETTINGS", "Game settings"},
    OptionIcon{{155, 147, 69, 62}, "OPTION_HELPPLAYER", "Active help"},
    OptionIcon{{155, 225, 69, 62}, "OPTION_BILANZ", "Rating"},
    OptionIcon{{147, 356, 92, 109}, "OPTION_EXIT", "Main menu"}
};

}  // namespace

std::vector<std::pair<SDL_FRect, MapView::OptionAction>> MapView::option_buttons() const {
    const float s = layout_.scale;
    const SDL_FRect& p = layout_.panel;
    std::vector<std::pair<SDL_FRect, OptionAction>> out;
    float y = side_content_top();
    if (!settings_page_) {
        constexpr std::array actions{OptionAction::Statistics, OptionAction::Settings, OptionAction::ActiveHelp,
                                     OptionAction::Balance, OptionAction::Menu};
        for (std::size_t i = 0; i < actions.size(); ++i) {
            const auto r = kOptionIcons[i].bounds;
            out.emplace_back(SDL_FRect{p.x + r.x*s, y + r.y*s, r.w*s, r.h*s}, actions[i]);
        }
        return out;
    }
    y += 14*s;
    const float x = p.x + 30*s, w = p.w - 48*s, h = 30*s;
    for (const auto action : {OptionAction::Save, OptionAction::Load, OptionAction::Pause}) {
        out.emplace_back(SDL_FRect{x, y, w, h}, action);
        y += h + 8*s;
    }
    constexpr int first_speed = static_cast<int>(OptionAction::Speed1);
    constexpr int speed_count = static_cast<int>(OptionAction::Speed8) - first_speed + 1;
    const float gap = 4*s;
    const float speed_width = (w - (speed_count - 1)*gap)/speed_count;
    for (int k = 0; k < speed_count; ++k) {
        out.emplace_back(SDL_FRect{x + (speed_width + gap)*k, y, speed_width, h},
                         static_cast<OptionAction>(first_speed + k));
    }
    y += h + 12*s;
    for (const auto action : {OptionAction::EdgeScroll, OptionAction::EdgeSpeed, OptionAction::Names,
                              OptionAction::Borders, OptionAction::Shadows, OptionAction::WaterEffects}) {
        out.emplace_back(SDL_FRect{x, y, w, h}, action);
        y += h + 5*s;
    }
    return out;
}

void MapView::draw_options_page() {
    if (audio_page_ == AudioPage::Music) {
        draw_music();
    } else if (audio_page_ == AudioPage::Speech) {
        draw_speech();
    } else if (save_browser_) {
        draw_save_browser();
    } else {
        draw_side_page(settings_page_ ? "Game settings" : "Options menu", kWhite);
        const auto buttons = option_buttons();
        const float s = layout_.scale;
        if (!settings_page_) {
            const SDL_FPoint point{mouse_x_, mouse_y_};
            for (std::size_t i = 0; i < buttons.size(); ++i) {
                const auto& [r, action] = buttons[i];
                const auto& icon = kOptionIcons[i];
                const bool hover = SDL_PointInRectFloat(&point, &r);
                const bool help = action == OptionAction::ActiveHelp;
                std::string key = icon.texture;
                if (hover || (help && hud_help_)) key += "#hover";
                if (!hud_.draw_icon(key, r)) draw_panel_button(r, icon.label, true, help && hud_help_);
                if (hover) {
                    const std::string label = help ? (hud_help_ ? "Active help: on" : "Active help: off") : icon.label;
                    const float x = std::min(r.x, layout_.side.x + layout_.side.w - text_width(label, s) - 5*s);
                    draw_text(renderer_, x, r.y + r.h - 2*s, s, kWhite, label);
                }
            }
        } else {
            for (const auto& [r, action] : buttons) {
                if (action == OptionAction::Save) draw_panel_button(r, "Quick save (F5)", source_ == MapSource::Scenarios);
                else if (action == OptionAction::Load) draw_panel_button(r, "Quick load (F9)", source_ == MapSource::Scenarios);
                else if (action == OptionAction::Pause) draw_panel_button(r, paused_ ? "Continue (Space)" : "Pause (Space)", settings_.play, paused_);
                else if (action >= OptionAction::Speed1 && action <= OptionAction::Speed8) {
                    const int speed = 1 << (static_cast<int>(action) - static_cast<int>(OptionAction::Speed1));
                    draw_panel_button(r, "x" + std::to_string(speed), settings_.play, speed_ == speed);
                } else {
                    std::string label;
                    bool on = false;
                    switch (action) {
                    case OptionAction::EdgeScroll: label = "Edge scrolling"; on = edge_scroll_on_; break;
                    case OptionAction::EdgeSpeed:
                        label = std::string("Edge speed: ") + (edge_scroll_speed_ == 360 ? "slow" : edge_scroll_speed_ == 720 ? "normal" : "fast");
                        break;
                    case OptionAction::Names: label = "City names"; on = names_on_; break;
                    case OptionAction::Borders: label = "City borders"; on = borders_on_; break;
                    case OptionAction::Shadows: label = "Shadows"; on = objects_.shadows(); break;
                    case OptionAction::WaterEffects: label = "Water effects"; on = objects_.waterways(); break;
                    default: break;
                    }
                    const SDL_FPoint pointer{mouse_x_, mouse_y_};
                    const bool hovered = SDL_PointInRectFloat(&pointer, &r);
                    const auto key = hovered ? "DIPLISTE_UNTERGRUND#1" : "DIPLISTE_UNTERGRUND#0";
                    if (auto* tile = hud_.texture(key)) {
                        SDL_RenderTexture(renderer_, tile, nullptr, &r);
                        const float size = s < 0.78f ? std::min(1.71f*s, 0.98f) : 1.71f*s;
                        draw_text(renderer_, r.x + 5*s, r.y + (r.h - kGlyph*size)/2, size, kWhite,
                                  fit_text(label, r.w - 30*s, size));
                        if (action != OptionAction::EdgeSpeed) {
                            hud_.draw_icon(on ? "OPTION_HACKERL#1" : "OPTION_HACKERL#0",
                                           {r.x + r.w - 22*s, r.y + 3*s, 19*s, 18*s});
                        }
                    } else {
                        if (action != OptionAction::EdgeSpeed) label += on ? ": on" : ": off";
                        draw_panel_button(r, label, true, on);
                    }
                }
            }
            if (!build_message_.empty()) {
                const auto last = buttons.back().first;
                draw_wrapped(last.x, last.y + last.h + 12*s, layout_.panel.w - 48*s, s, kGold, build_message_);
            }
        }
    }
    draw_option_tabs();
}

Screen MapView::option_clicked(OptionAction action) {
    const Screen self = source_ == MapSource::Islands ? Screen::Island : Screen::Scenario;
    switch (action) {
    case OptionAction::Save:
        if (save_game(save_path_ ? *save_path_ : default_save_path())) build_message_ = "saved";
        break;
    case OptionAction::Load: quick_load_game(); break;
    case OptionAction::Pause:
        if (settings_.play) paused_ = !paused_;
        break;
    case OptionAction::Speed1:
    case OptionAction::Speed2:
    case OptionAction::Speed4:
    case OptionAction::Speed8:
        if (settings_.play) {
            speed_ = 1 << (static_cast<int>(action) - static_cast<int>(OptionAction::Speed1));
            paused_ = false;
        }
        break;
    case OptionAction::Settings: settings_page_ = true; break;
    case OptionAction::Statistics:
        player_page_ = PlayerPage::Cities;
        side_tab_ = SideTab::Player;
        break;
    case OptionAction::Balance:
        player_page_ = PlayerPage::Balance;
        side_tab_ = SideTab::Player;
        break;
    case OptionAction::ActiveHelp:
        hud_help_ = !hud_help_;
        preferences_changed();
        break;
    case OptionAction::EdgeScroll:
        edge_scroll_on_ = !edge_scroll_on_;
        preferences_changed();
        break;
    case OptionAction::EdgeSpeed:
        edge_scroll_speed_ = edge_scroll_speed_ == 360 ? 720 : edge_scroll_speed_ == 720 ? 1080 : 360;
        preferences_changed();
        break;
    case OptionAction::Names:
        names_on_ = !names_on_;
        preferences_changed();
        break;
    case OptionAction::Borders:
        borders_on_ = !borders_on_;
        preferences_changed();
        break;
    case OptionAction::Shadows:
        objects_.set_shadows(!objects_.shadows());
        preferences_changed();
        break;
    case OptionAction::WaterEffects:
        objects_.set_waterways(!objects_.waterways());
        build_meshes();
        preferences_changed();
        break;
    case OptionAction::Menu: return Screen::Menu;
    }
    return self;
}

std::uint16_t MapView::menu_build_id(const assets::BuildButton& button) const {
    if (button.ids.empty()) return 0;
    if (button.ids.front() == 1341 && economy_.economy_rules >= assets::EconomyRules::CivicResearch &&
        economy_.research(assets::ResearchTopic::DeepWell).complete &&
        std::ranges::find(button.ids, 1342) != button.ids.end()) return 1342;
    return button.ids.front();
}

void MapView::select_build_button(int tab, int button) {
    road_drag_.reset();
    area_drag_.reset();
    build_->road = false;
    build_->plant = false;
    if (button >= 0) build_->demolish = false;
    if (build_->tab != tab || build_->button != button) hover_.reset();
    build_->tab = tab;
    build_->button = button;
    build_->id = 0;
    building_picture_.reset();
    const auto& buttons = build_menu_[static_cast<std::size_t>(tab)].buttons;
    if (button < 0 || button >= static_cast<int>(buttons.size())) return;
    const auto& b = buttons[static_cast<std::size_t>(button)];
    if (b.ids.empty()) {
        build_message_ = b.name + ": not matched to a building yet";
        return;
    }
    build_->id = menu_build_id(b);
    build_message_.clear();
    if (const auto* info = objects_.object(build_->id)) {
        build_->road = assets::is_road(*info);
        build_->plant = assets::is_planting_tool(*info);
    }
    const auto image = objects_.picture(build_->id, hover_ ? hover_->rotation : build_->rotation, static_cast<int>(Hud::kPictureBox.w * 2),
                                        static_cast<int>(Hud::kPictureBox.h * 2));
    if (image.width > 0) {
        building_picture_ = make_texture(renderer_, image, SDL_SCALEMODE_LINEAR);
        building_picture_w_ = static_cast<float>(image.width);
        building_picture_h_ = static_cast<float>(image.height);
    }
}

bool MapView::unlocked(std::uint16_t id) {
    // Inhabitants change at most once a game second and with the player's actions.
    const auto stamp = std::make_pair(economy_.seconds, actions_.size());
    if (stamp != unlocked_stamp_) {
        unlocked_.clear();
        unlocked_stamp_ = stamp;
    }
    if (const auto it = unlocked_.find(id); it != unlocked_.end()) return it->second;
    const assets::AnlageInfo* object = object_lookup()(id);
    return unlocked_[id] = !object || (!assets::missing_research(world(), id) && assets::has_level_anywhere(world(), object_lookup(), *object));
}

void MapView::draw_build_panel() {
    const float s = layout_.scale;
    const SDL_FRect& p = layout_.panel;
    const auto items = build_panel_items();
    const auto g = build_grid();
    const auto& tab = build_menu_[static_cast<std::size_t>(build_->tab)];
    draw_side_page(build_->demolish ? "Demolish" : tab.name, kWhite);
    const auto inside = [&](const SDL_FRect& r) { return mouse_x_ >= r.x && mouse_y_ >= r.y && mouse_x_ < r.x + r.w && mouse_y_ < r.y + r.h; };
    const auto button = demolition_button();
    const auto art = build_->demolish || inside(button) ? "ABRISSICON#1" : "ABRISSICON#0";
    if (!hud_.draw_icon(art, button)) draw_panel_button(button, "X", true, build_->demolish);
    int hovered = -1;  // the button under the mouse
    SDL_FRect hovered_rect{};
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    for (const auto& item : items) {
        if (item.tab >= 0) {
            // VIEWBAUTAB: grey and coloured per category; the game's order is the tabs' order.
            const bool active = item.tab == build_->tab;
            if (SDL_Texture* icon = hud_.texture("VIEWBAUTAB#" + std::to_string(item.tab * 2 + (active || inside(item.rect) ? 1 : 0)))) {
                SDL_RenderTexture(renderer_, icon, nullptr, &item.rect);
            } else if (SDL_Texture* thumb = hud_.texture(build_menu_[static_cast<std::size_t>(item.tab)].thumbnail)) {
                SDL_RenderTexture(renderer_, thumb, nullptr, &item.rect);
            }
            continue;
        }
        const auto& b = tab.buttons[static_cast<std::size_t>(item.button)];
        const bool chosen = !build_->demolish && item.button == build_->button;
        if (inside(item.rect)) {
            hovered = item.button;
            hovered_rect = item.rect;
        }
        // A building not to be had yet shows the game's "?"; one not matched yet its grey icon.
        const auto id = menu_build_id(b);
        const bool locked = id && !unlocked(id);
        SDL_Texture* icon = locked ? hud_.texture("NO_KLICK#" + std::to_string(inside(item.rect) ? 1 : 0))
                                   : hud_.build_icon(tab.thumbnail, static_cast<std::size_t>(item.button), b.ids.empty() ? 2 : chosen || inside(item.rect) ? 1 : 0);
        if (icon) {
            SDL_RenderTexture(renderer_, icon, nullptr, &item.rect);
        } else {
            SDL_SetRenderDrawColor(renderer_, 60, 50, 40, 200);
            SDL_RenderFillRect(renderer_, &item.rect);
            draw_wrapped(item.rect.x + 2 * s, item.rect.y + 2 * s, item.rect.w - 4 * s, 0.8f * s, kWhite, b.name);
        }
        if (chosen) {
            SDL_SetRenderDrawColor(renderer_, 255, 205, 90, 255);
            const SDL_FRect frame{item.rect.x - 1 * s, item.rect.y - 1 * s, item.rect.w + 2 * s, item.rect.h + 2 * s};
            SDL_RenderRect(renderer_, &frame);
            SDL_RenderRect(renderer_, &item.rect);
        }
    }
    const int rows = (static_cast<int>(tab.buttons.size()) + kBuildColumns - 1) / kBuildColumns;
    if (rows > g.rows) {
        // More rows than fit: a hint where the wheel leads.
        const std::string more = (build_->scroll > 0 ? "^ " : "") + std::string("wheel: more") + (build_->scroll + g.rows < rows ? " v" : "");
        draw_text(renderer_, g.left + 2 * s, g.top + g.cell * static_cast<float>(g.rows) + 1 * s, 0.9f * s, kGrey, more);
    }
    // The tooltip, as in the game: the name and what it needs, over the icons.
    if (hovered >= 0) {
        const auto& b = tab.buttons[static_cast<std::size_t>(hovered)];
        const auto id = menu_build_id(b);
        const auto name = id == 1342 ? assets::research_name(assets::ResearchTopic::DeepWell) : b.name;
        std::string need;
        if (id && !unlocked(id)) {
            if (const auto* info = objects_.object(id)) assets::has_level_anywhere(world(), object_lookup(), *info, &need);
            if (const auto topic = assets::missing_research(world(), id)) {
                need = std::string(assets::research_name(*topic)) + " research";
            } else {
                need = need.empty() ? b.needs : english_classes(need);
            }
        }
        const float ts = 1.15f * s;
        const float tw = std::max(text_width(name, ts), need.empty() ? 0.0f : text_width(need, ts)) + 12 * s;
        const float th = (need.empty() ? 1 : 2) * 10.5f * ts + 8 * s;
        const float left = p.x + 2*s;
        const float tx = std::clamp(hovered_rect.x + hovered_rect.w / 2 - tw / 2, left, std::max(left, p.x + p.w - tw - 2*s));
        const SDL_FRect box{tx, hovered_rect.y + hovered_rect.h * 0.55f, tw, th};
        SDL_SetRenderDrawColor(renderer_, 25, 20, 14, 225);
        SDL_RenderFillRect(renderer_, &box);
        SDL_SetRenderDrawColor(renderer_, 200, 165, 90, 255);
        SDL_RenderRect(renderer_, &box);
        float y = draw_wrapped(box.x + 6 * s, box.y + 4 * s, tw, ts, kWhite, name);
        if (!need.empty()) draw_wrapped(box.x + 6 * s, y, tw, ts, kRed, need);
    }
    // The chosen building: name, picture, size, costs, what it needs.
    float y = g.info_top;
    if (road_drag_ && road_drag_->end.island >= 0) {
        const auto& preview = road_drag_->preview;
        const auto fields = std::ranges::count_if(preview.fields, [](const auto& field) {
            return field.state == assets::RoadLineState::New;
        });
        const float width = p.x + p.w - 6 * s - g.left;
        y = draw_wrapped(g.left, y, width, 1.1f * s, kGold,
                         std::to_string(fields) + " new road fields, " + std::to_string(preview.cost.gold) + " gold");
        const char* names[] = {"tools", "wood", "bricks", "marble"};
        std::string materials;
        for (std::size_t i = 0; i < preview.cost.materials.size(); ++i) {
            if (preview.cost.materials[i] <= 0) continue;
            if (!materials.empty()) materials += ", ";
            materials += std::to_string(preview.cost.materials[i]) + " " + names[i];
        }
        if (!materials.empty()) y = draw_wrapped(g.left, y, width, s, kWhite, materials);
        if (preview.refusal != assets::Refusal::None) {
            std::string reason = assets::refusal_text(preview.refusal);
            if (!preview.missing.empty()) reason += " " + english_classes(preview.missing);
            y = draw_wrapped(g.left, y, width, s, kRed, reason);
        }
        draw_wrapped(g.left, y + 2 * s, width, s, kWhite, "Release to build. Shift swaps the turn. Esc cancels.");
        return;
    }
    if (!build_->demolish && area_drag_ && area_drag_->moved && area_drag_->end.island >= 0) {
        const auto& planting = area_drag_->planting;
        const float width = p.x + p.w - 6 * s - g.left;
        y = draw_wrapped(g.left, y, width, 1.1f * s, kGold,
                         std::to_string(planting.actions.size()) + " plantable fields, " + std::to_string(planting.cost.gold) + " gold");
        if (planting.skipped > 0) {
            y = draw_wrapped(g.left, y, width, s, kWhite, std::to_string(planting.skipped) + " fields skipped");
        }
        if (area_drag_->fertility_summary) {
            const auto& fertility = *area_drag_->fertility_summary;
            y = draw_wrapped(g.left, y, width, s, kGold, "Fertility " + std::to_string(fertility.fertility) +
                "% (" + std::to_string(fertility.minimum) + "-" + std::to_string(fertility.maximum) + "%)");
            if (area_drag_->infertile_fields) {
                y = draw_wrapped(g.left, y, width, s, kRed,
                    std::to_string(area_drag_->infertile_fields) + " fields with 0% fertility");
            }
        }
        draw_wrapped(g.left, y + 2 * s, width, s, kWhite, "Release to plant. Esc cancels.");
        return;
    }
    const int shown = build_->button;
    if (shown >= 0 && !build_->demolish) {
        const auto& b = tab.buttons[static_cast<std::size_t>(shown)];
        const bool alternate = hover_ && hover_building_id_ && hover_building_id_ != build_->id;
        const auto name = alternate && texts_ ? texts_->entry("ANLAGEN", hover_building_id_) : std::nullopt;
        const auto label = build_->id == 1342 ? assets::research_name(assets::ResearchTopic::DeepWell) : b.name;
        y = draw_wrapped(g.left, y, p.x + p.w - 6 * s - g.left, 1.2f * s, kGold, name.value_or(label));
        const auto* info = objects_.object(alternate ? hover_building_id_ : build_->id);
        const bool showing_picture = building_picture_ != nullptr;
        const float detail_right = y < button.y + button.h && y + 50*s > button.y ? button.x - 6*s : p.x + p.w - 8*s;
        if (showing_picture) {
            const SDL_FRect box{detail_right - 70*s, y, 70*s, 50*s};
            const float fit = std::min({box.w / building_picture_w_, box.h / building_picture_h_, s});
            const SDL_FRect dst{box.x + (box.w - building_picture_w_ * fit) / 2, box.y + (box.h - building_picture_h_ * fit) / 2,
                                building_picture_w_ * fit, building_picture_h_ * fit};
            SDL_RenderTexture(renderer_, building_picture_.get(), nullptr, &dst);
        }
        const float text_w = detail_right - g.left - (showing_picture ? 72*s : 0);
        if (info) {
            const bool bridge = hover_ && !hover_bridge_.empty();
            const auto* upgrade = shown == build_->button && hover_check_.replaced_building ? objects_.object(hover_building_id_) : nullptr;
            const auto c = bridge ? hover_bridge_cost_ : assets::costs(upgrade ? *upgrade : *info);
            std::string cost = bridge ? std::to_string(hover_bridge_.size()) + " fields" :
                               std::to_string(info->size_x) + "x" + std::to_string(info->size_y);
            cost += ": " + std::to_string(c.gold) + " gold";
            y = draw_wrapped(g.left, y, text_w, 1.05f * s, kWhite, cost);
            const auto wares = assets::material_wares(ware_types_);
            const char* names[] = {"tools", "wood", "bricks", "marble"};
            for (std::size_t k = 0; k < c.materials.size(); ++k) {
                if (c.materials[k] <= 0) continue;
                const auto ware = static_cast<std::size_t>(wares[k]);
                const int icon = ware < ware_icon_.size() ? ware_icon_[ware] : -1;
                const SDL_FRect rect{g.left, y, 14 * s, 14 * s};
                const std::string amount = std::to_string(c.materials[k]);
                if (icon >= 0 && hud_.draw_ware_icon(static_cast<std::size_t>(icon), rect)) {
                    draw_text(renderer_, g.left + 17 * s, y + 3 * s, s, kWhite, amount);
                    y += 15 * s;
                } else {
                    y = draw_wrapped(g.left, y, text_w, s, kWhite, amount + " " + names[k]);
                }
            }
            if (!unlocked(build_->id)) {
                std::string missing;
                assets::has_level_anywhere(world(), object_lookup(), *info, &missing);
                const auto topic = assets::missing_research(world(), build_->id);
                const auto need = topic ? std::string(assets::research_name(*topic)) + " research" :
                    missing.empty() ? b.needs : english_classes(missing);
                y = draw_wrapped(g.left, y, text_w, 1.0f * s, kRed, "needs " + need);
            }
        }
    }
    std::string message = build_message_;
    if (build_->demolish) {
        const float width = p.x + p.w - 6 * s - g.left;
        if (area_drag_ && area_drag_->moved && area_drag_->end.island >= 0) {
            const auto roads = std::ranges::count_if(area_drag_->targets, [](const auto& t) { return t.road; });
            const auto plants = static_cast<std::ptrdiff_t>(area_drag_->targets.size()) - roads;
            y = draw_wrapped(g.left, y, width, 1.1f * s, kGold,
                             std::to_string(roads) + " roads, " + std::to_string(plants) + " plants");
            draw_wrapped(g.left, y + 2 * s, width, s, kWhite, "Release to clear. Esc cancels.");
            return;
        }
        y = draw_wrapped(g.left, y, width, 1.1f * s, kGold, "Click an object or drag to clear roads and plants.");
        if (hover_ && message.empty()) {
            std::string name;
            if (demolish_check_.id && texts_) {
                if (const auto text = texts_->entry("ANLAGEN", demolish_check_.id)) name = *text;
            }
            message = demolish_check_.ok ? "demolish " + name : demolish_check_.reason + (name.empty() ? "" : ": " + name);
        }
        if (!message.empty()) draw_wrapped(g.left, y, width, s, demolish_check_.ok || !build_message_.empty() ? kGold : kRed, message);
        return;
    }
    if (build_->id && hover_ && (message.empty() || !build_->road)) {
        message = hover_check_.ok() && hover_check_.replaced_building ?
            (build_->id == 1342 ? "Upgrade well" : "Upgrade small ore mine") :
            assets::refusal_text(hover_check_.refusal);
        if (hover_check_.blocker && texts_) {
            if (const auto name = texts_->entry("ANLAGEN", hover_check_.blocker)) message += ": " + *name;
        }
        if (hover_check_.refusal == assets::Refusal::CivicResearch) message = "Research " + hover_missing_ + " first";
        if (hover_check_.refusal == assets::Refusal::MineralClimate) {
            message = "Requires " + std::string(assets::mountain_resource_climates(placing_mountain_resource()));
        }
        if (hover_check_.refusal == assets::Refusal::TooExpensive) message = "missing: " + hover_missing_;
        if (hover_check_.refusal == assets::Refusal::Locked) message = "needs " + english_classes(hover_missing_);
        if (hover_check_.ok() && hover_founds_) {
            message = "founds a new city";
        } else if (hover_check_.ok() && hover_city_ >= 0) {
            message += " (" + cities_[static_cast<std::size_t>(hover_city_)].name + ")";
        }
        if (hover_check_.ok() && !hover_check_.cleared.empty()) message += ", clears " + std::to_string(hover_check_.cleared.size()) + " plants";
        if (hover_check_.ok() && placing_mountain_resource() == assets::MountainResource::Ore && economy_.economy_rules >= assets::EconomyRules::OreReserves) {
            const auto& island = islands_[static_cast<std::size_t>(hover_->island)];
            if (const auto* reserve = assets::ore_reserve_at(island, hover_->x, hover_->y)) {
                if (reserve->remaining > 0) message += " | ore " + std::to_string(reserve->remaining) + " t";
                else if (assets::ore_mine_upgrade(build_->id)) message += " | shallow ore depleted";
                else message += " | deep ore";
            }
        }
    }
    if (message.empty() && build_->road) message = "Click or drag to lay road";
    if (message.empty() && build_->plant) message = "Click or drag to plant";
    if (!message.empty()) draw_wrapped(g.left, y + 2 * s, p.x + p.w - 6 * s - g.left, 1.0f * s, hover_ && hover_check_.ok() ? kGold : kRed, message);
}

// The build menu from Texte.dat, once; logs tabs whose icons and buttons do not pair up.
void MapView::load_build_menu() {
    if (!build_menu_.empty() || !texts_) return;
    build_menu_ = assets::load_build_menu(*texts_, object_lookup(), objects_.object_ids());
    for (const auto& tab : build_menu_) {
        const auto n = tab.buttons.size();
        if (hud_.loaded() && (n == 0 || !hud_.build_icon(tab.thumbnail, n - 1, 0) || hud_.build_icon(tab.thumbnail, n, 0))) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "build menu %s: %zu buttons, icons do not match", tab.thumbnail.c_str(), n);
        }
    }
}

// Before the player has a city: how to found one, and what the player's ships carry for it.
void MapView::draw_founding_hint() {
    const int human = assets::human_player(players_);
    if (human < 0 || source_ != MapSource::Scenarios) return;
    const int number = players_[static_cast<std::size_t>(human)].number;
    const float s = layout_.scale;
    const SDL_FRect& p = layout_.panel;
    if (std::any_of(cities_.begin(), cities_.end(), [&](const assets::City& c) { return c.player == number; })) {
        draw_side_page("Info", kWhite);
        draw_wrapped(p.x + 14 * s, side_content_top() + 8 * s, p.w - 28 * s, 1.1f * s, kWhite, "Click a city or a building on the map.");
        return;
    }
    draw_side_page("Found a city", kWhite);
    float y = side_content_top() + 6 * s;
    y = draw_wrapped(p.x + 14 * s, y, p.w - 28 * s, 1.1f * s, kWhite,
                     "Click your ship and right-click the sea near a free shore to sail there. Then open the build tab (the house above), "
                     "the coastal buildings (the 5th, Neptune), and put the warehouse on the shore within 16 fields of the ship. "
                     "Your ship pays the materials and unloads its cargo into it.");
    for (const auto& unit : units_) {
        if (unit.kind != assets::UnitKind::Ship || unit.player != number) continue;
        y = draw_wrapped(p.x + 14 * s, y + 8 * s, p.w - 28 * s, 1.15f * s, kGold, unit.name.empty() ? "Ship" : unit.name);
        std::map<int, int> tons;  // holds of the same ware together, in ware order
        for (const auto& hold : unit.cargo) {
            if (hold.tons > 0) tons[hold.ware] += hold.tons;
        }
        std::string cargo;
        for (const auto& [ware, t] : tons) {
            const std::string name = ware >= 0 && static_cast<std::size_t>(ware) < ware_names_.size() ? ware_names_[static_cast<std::size_t>(ware)]
                                                                                                       : "ware " + std::to_string(ware);
            cargo += (cargo.empty() ? "" : ", ") + std::to_string(t) + "t " + name;
        }
        y = draw_wrapped(p.x + 14 * s, y, p.w - 28 * s, 1.0f * s, kWhite, cargo.empty() ? "empty" : cargo);
        if (y > p.y + p.h - 120 * s) break;
    }
}

// Text wrapped at spaces to `width`; returns the y below it.
float MapView::draw_wrapped(float x, float y, float width, float scale, SDL_Color colour, const std::string& text) const {
    const float line = 10.5f * scale;
    std::string row;
    std::size_t at = 0;
    while (at <= text.size()) {
        auto space = text.find(' ', at);
        if (space == std::string::npos) space = text.size();
        const std::string word = text.substr(at, space - at);
        if (!row.empty() && text_width(row + " " + word, scale) > width) {
            draw_text(renderer_, x, y, scale, colour, row);
            y += line;
            row = word;
        } else {
            row += (row.empty() ? "" : " ") + word;
        }
        at = space + 1;
    }
    if (!row.empty()) {
        draw_text(renderer_, x, y, scale, colour, row);
        y += line;
    }
    return y;
}

// The field under (mx, my) on the map, on an island: with relief the ground is raised, so the field
// is found by looking at the ground's height twice.
std::optional<MapView::Hover> MapView::field_at(float mx, float my) const {
    const float lift = lift_per_height();
    if (build_ && build_->demolish && camera_.isometric) {
        const auto deck = camera_.to_world(mx, my + assets::BridgeSpan::deck_height * lift * camera_.zoom);
        for (std::size_t i = 0; i < islands_.size(); ++i) {
            const auto& island = islands_[i];
            const int x = static_cast<int>(std::floor(deck.x)) - island.x;
            const int y = static_cast<int>(std::floor(deck.y)) - island.y;
            if (std::ranges::any_of(island.built_bridges, [&](const auto& bridge) { return bridge.contains(x, y); })) {
                return Hover{static_cast<int>(i), x, y};
            }
        }
    }
    Point w = camera_.to_world(mx, my);
    for (int pass = 0; pass < 2; ++pass) {
        float height = 0;
        for (const auto& island : islands_) {
            const int fx = static_cast<int>(std::floor(w.x)) - island.x;
            const int fy = static_cast<int>(std::floor(w.y)) - island.y;
            if (fx >= 0 && fy >= 0 && fx < island.width && fy < island.height) height = island.height_at(fx, fy);
        }
        w = camera_.to_world(mx, my + (camera_.isometric ? height * lift * camera_.zoom : 0));
    }
    for (std::size_t i = 0; i < islands_.size(); ++i) {
        const auto& island = islands_[i];
        const int fx = static_cast<int>(std::floor(w.x)) - island.x;
        const int fy = static_cast<int>(std::floor(w.y)) - island.y;
        if (fx >= 0 && fy >= 0 && fx < island.width && fy < island.height) return Hover{static_cast<int>(i), fx, fy};
    }
    return std::nullopt;
}

// The ground under the mouse: the chosen building's fields around it, checked; or, demolishing, the
// building there.
void MapView::update_hover(float mx, float my) {
    hover_.reset();
    hover_building_id_ = 0;
    hover_fertility_.reset();
    hover_city_ = -1;
    hover_funding_ship_ = -1;
    hover_founds_ = false;
    hover_missing_.clear();
    hover_market_territory_.clear();
    hover_bridge_.clear();
    demolish_check_ = {};
    if (!build_) return;
    const auto field = field_at(mx, my);
    if (!field) return;
    if (build_->demolish) {
        hover_ = field;
        demolish_check_ = assets::check_demolish(world(), object_lookup(), field->island, field->x, field->y);
        return;
    }
    if (!build_->id) return;
    const auto* info = objects_.object(build_->id);
    if (!info) return;
    // Centred on the mouse. A shore building that does not fit turned as chosen turns towards the
    // sea if it fits so.
    const auto at = [&](int rotation) {
        const auto f = assets::footprint(*info, 0, 0, rotation);
        return Hover{field->island, field->x - (f.width - 1) / 2, field->y - (f.height - 1) / 2, rotation};
    };
    hover_ = at(build_->rotation);
    const auto resource = placing_mountain_resource();
    if (resource != assets::MountainResource::None) {
        const auto& island = islands_[static_cast<std::size_t>(field->island)];
        const bool large = resource == assets::MountainResource::Ore && !assets::ore_mine_upgrade(info->id);
        bool over_small_mine = false;
        if (large) {
            const auto existing = assets::building_covering(island, object_lookup(), field->x, field->y);
            if (existing && assets::ore_mine_upgrade(island.buildings[*existing].id)) {
                const auto& mine = island.buildings[*existing];
                hover_ = Hover{field->island, mine.x, mine.y, mine.rotation};
                over_small_mine = true;
            }
        }
        if (!over_small_mine) {
            const float lift = lift_per_height();
            const float radius = 2.5f * camera_.zoom;
            float nearest = radius * radius;
            bool suitable = false;
            const auto consider = [&](const assets::MiningSite& site, bool original) {
                const Point p = camera_.to_screen(static_cast<float>(island.x + site.x) + 0.5f,
                                                  static_cast<float>(island.y + site.y) + 0.5f,
                                                  island.height_at(site.x, site.y) * lift);
                const float dx = p.x - mx, dy = p.y - my;
                const float distance = dx * dx + dy * dy;
                if (distance >= radius * radius) return;
                const bool allowed = original || assets::mountain_resource_refusal(island, resource, site) == assets::Refusal::None;
                if ((suitable && !allowed) || (suitable == allowed && distance >= nearest)) return;
                suitable = allowed;
                nearest = distance;
                hover_ = Hover{field->island, site.x, site.y, site.rotation};
            };
            for (const auto& site : island.mining_sites) consider(site, false);
            if (resource != assets::MountainResource::Ore) {
                for (const auto& original : island.authored_mines) {
                    if (assets::mountain_resource(original.id) == resource) consider(original.site, true);
                }
            }
        }
    }
    auto check = assets::check_build(world(), object_lookup(), *info, hover_->island, hover_->x, hover_->y, hover_->rotation);
    if (assets::is_shore_building(*info) && check.placement.refusal == assets::Refusal::Shore) {
        for (int turn = 1; turn < 4; ++turn) {
            const Hover other = at((build_->rotation + turn) & 3);
            const auto again = assets::check_build(world(), object_lookup(), *info, other.island, other.x, other.y, other.rotation);
            if (again.placement.refusal == assets::Refusal::Shore) continue;
            hover_ = other;
            check = again;
            break;
        }
    }
    if (!info->exits.empty() && !assets::is_shore_building(*info) && resource == assets::MountainResource::None &&
        (SDL_GetModState() & SDL_KMOD_CTRL)) {
        const auto& island = islands_[static_cast<std::size_t>(field->island)];
        const auto lookup = object_lookup();
        const auto links = [&](const Hover& candidate) {
            return std::ranges::count_if(info->exits, [&](const auto& exit) {
                return assets::entrance_has_road(island, lookup, candidate.x, candidate.y,
                                                 assets::turn_exit(*info, exit, candidate.rotation));
            });
        };
        auto best = check.ok() ? links(*hover_) : 0;
        for (int turn = 1; turn < 4; ++turn) {
            const auto candidate = at((build_->rotation + turn) & 3);
            const auto score = links(candidate);
            if (score <= best) continue;
            auto rotated = assets::check_build(world(), lookup, *info, candidate.island, candidate.x, candidate.y, candidate.rotation);
            if (!rotated.ok()) continue;
            hover_ = candidate;
            check = std::move(rotated);
            best = score;
        }
    }
    set_build_preview(std::move(check));
}

void MapView::set_build_preview(assets::BuildCheck check) {
    hover_check_ = std::move(check.placement);
    hover_building_id_ = check.id;
    hover_city_ = check.city;
    hover_funding_ship_ = check.ship >= 0 ? check.ship : check.nearby_ship;
    hover_founds_ = check.founds;
    hover_missing_ = std::move(check.missing);
    hover_market_territory_ = std::move(check.market_territory);
    hover_bridge_ = std::move(check.bridge);
    hover_bridge_cost_ = check.bridge_cost;
    hover_fertility_.reset();
    if (hover_) {
        if (const auto* farm = objects_.object(hover_building_id_)) {
            hover_fertility_ = assets::survey_crop_site(world(), object_lookup(), *farm,
                hover_->island, hover_->x, hover_->y, hover_->rotation, hover_city_);
            if (!hover_fertility_) {
                if (const auto percent = assets::crop_field_fertility(world(), object_lookup(), *farm,
                                                                     hover_->island, hover_->x, hover_->y)) {
                    hover_fertility_ = assets::CropSiteSurvey{1, *percent, *percent, *percent, 0};
                }
            }
        }
    }
}

// Building: the building's fields on the ground, green where it may stand, red where not.
// Demolishing: the fields of the building under the mouse, orange if it may go, red if not.
void MapView::draw_fertility_preview(float lift) {
    if (!build_ || build_->demolish || road_drag_) return;
    const bool dragging = area_drag_ && area_drag_->moved;
    const auto& summary = dragging ? area_drag_->fertility_summary : hover_fertility_;
    if (!summary || (dragging ? area_drag_->end.island < 0 : !hover_)) return;
    const auto& anchor = dragging ? area_drag_->end : *hover_;
    const auto& survey = *summary;
    const auto& island = islands_[static_cast<std::size_t>(anchor.island)];
    const auto* farm = objects_.object(dragging ? build_->id : hover_building_id_);
    if (!farm) return;
    const auto area = assets::footprint(*farm, anchor.x, anchor.y, anchor.rotation);
    const int fx = std::clamp(anchor.x, 0, island.width - 1), fy = std::clamp(anchor.y, 0, island.height - 1);
    const auto at = camera_.to_screen(static_cast<float>(island.x + area.x) + static_cast<float>(area.width)/2,
                                      static_cast<float>(island.y + area.y) + static_cast<float>(area.height)/2,
                                      (island.height_at(fx, fy) + 32)*lift);
    const float s = layout_.scale;
    const SDL_FRect bounds{std::clamp(at.x - 56*s, 0.0f, std::max(0.0f, map_rect_.w - 112*s)),
                           std::clamp(at.y - 22*s, 0.0f, std::max(0.0f, map_rect_.h - 30*s)), 112*s, 30*s};
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 23, 24, 19, 225);
    SDL_RenderFillRect(renderer_, &bounds);
    SDL_SetRenderDrawColor(renderer_, 195, 175, 123, 255);
    SDL_RenderRect(renderer_, &bounds);
    const std::string label = survey.fields ? "Fertility " + std::to_string(survey.fertility) + "%" : "No land in range";
    draw_text(renderer_, bounds.x + 5*s, bounds.y + 4*s, s, kWhite, label);
    const SDL_FRect track{bounds.x + 5*s, bounds.y + 19*s, 102*s, 6*s};
    SDL_SetRenderDrawColor(renderer_, 59, 57, 40, 255);
    SDL_RenderFillRect(renderer_, &track);
    const SDL_FRect fill{track.x, track.y, track.w*survey.fertility/100, track.h};
    SDL_SetRenderDrawColor(renderer_, survey.fertility ? 79 : 190, survey.fertility ? 179 : 58, 52, 255);
    SDL_RenderFillRect(renderer_, &fill);
}

void MapView::draw_build_ghost(float lift) {
    const bool area_preview = area_drag_ && area_drag_->moved && area_drag_->end.island >= 0;
    if (!build_ || (!road_drag_ && !area_preview && !hover_)) return;
    const int index = road_drag_ ? road_drag_->start.island : area_preview ? area_drag_->start.island : hover_->island;
    const auto& island = islands_[static_cast<std::size_t>(index)];
    const auto fertility_colour = [](int percent) {
        const float fraction = static_cast<float>(percent)/100;
        return SDL_FColor{0.95f - 0.7f*fraction, 0.2f + 0.7f*fraction, 0.18f, 0.55f};
    };
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    const auto corner = [&](int x, int y, int height = -1) {
        const float h = height < 0 ? assets::corner_height(island, x, y) : static_cast<float>(height);
        return camera_.to_screen(static_cast<float>(island.x + x), static_cast<float>(island.y + y), h * lift);
    };
    const auto add_field = [&](int fx, int fy, SDL_FColor c, int deck = -1) {
        const int cx[4] = {fx, fx + 1, fx + 1, fx};
        const int cy[4] = {fy, fy, fy + 1, fy + 1};
        const auto base = static_cast<int>(vertices.size());
        for (int k = 0; k < 4; ++k) {
            const Point p = corner(cx[k], cy[k], deck);
            vertices.push_back(SDL_Vertex{{p.x, p.y}, c, {0, 0}});
        }
        for (const int k : {0, 1, 2, 0, 2, 3}) indices.push_back(base + k);
    };
    const auto draw_fields = [&] {
        if (vertices.empty()) return;
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(renderer_, nullptr, vertices.data(), static_cast<int>(vertices.size()), indices.data(),
                           static_cast<int>(indices.size()));
    };
    if (road_drag_) {
        for (const auto& cell : road_drag_->preview.fields) {
            const auto colour = cell.state == assets::RoadLineState::Blocked ? SDL_FColor{0.95f, 0.2f, 0.15f, 0.48f} :
                                cell.state == assets::RoadLineState::Existing ? SDL_FColor{0.65f, 0.8f, 1.0f, 0.36f} :
                                    SDL_FColor{0.25f, 0.9f, 0.3f, 0.55f};
            add_field(cell.x, cell.y, colour, cell.deck);
        }
        draw_fields();
        return;
    }
    if (area_preview) {
        const SDL_FColor orange{1.0f, 0.6f, 0.1f, 0.55f};
        const SDL_FColor green{0.25f, 0.9f, 0.3f, 0.48f};
        if (build_->demolish) {
            std::set<std::pair<int, int>> marked;
            for (const auto& entry : area_drag_->targets) {
                const auto& f = entry.area;
                for (int y = f.y; y < f.y + f.height; ++y) {
                    for (int x = f.x; x < f.x + f.width; ++x) {
                        if (marked.emplace(x, y).second) add_field(x, y, orange);
                    }
                }
            }
        } else {
            const auto& actions = area_drag_->planting.actions;
            for (std::size_t i = 0; i < actions.size(); ++i) {
                auto colour = green;
                if (area_drag_->fertility_summary && i < area_drag_->fertility.size()) {
                    colour = fertility_colour(area_drag_->fertility[i]);
                }
                add_field(actions[i].x, actions[i].y, colour);
            }
        }
        draw_fields();
        const auto area = area_drag_->area();
        const int right = area.x + area.width, bottom = area.y + area.height;
        const Point corners[] = {corner(area.x, area.y), corner(right, area.y),
                                 corner(right, bottom), corner(area.x, bottom)};
        SDL_FPoint outline[5];
        for (std::size_t i = 0; i < 5; ++i) outline[i] = {corners[i % 4].x, corners[i % 4].y};
        if (build_->demolish) SDL_SetRenderDrawColor(renderer_, 255, 184, 78, 255);
        else SDL_SetRenderDrawColor(renderer_, 128, 237, 105, 255);
        SDL_RenderLines(renderer_, outline, 5);
        return;
    }
    assets::Footprint f;
    SDL_FColor colour;
    if (build_->demolish) {
        if (demolish_check_.plant) {
            f = *demolish_check_.plant;
        } else {
            const auto at = assets::building_covering(island, object_lookup(), hover_->x, hover_->y);
            if (!at) return;
            const auto& b = island.buildings[*at];
            const auto* info = objects_.object(b.id);
            if (!info) return;
            f = assets::footprint(*info, b.x, b.y, b.rotation);
        }
        colour = demolish_check_.ok ? SDL_FColor{1.0f, 0.6f, 0.1f, 0.5f} : SDL_FColor{0.95f, 0.2f, 0.15f, 0.45f};
    } else {
        const auto* info = build_->id ? objects_.object(build_->id) : nullptr;
        if (!info) return;
        f = assets::footprint(*info, hover_->x, hover_->y, hover_->rotation);
        colour = hover_check_.ok() ? SDL_FColor{0.25f, 0.9f, 0.3f, 0.45f} : SDL_FColor{0.95f, 0.2f, 0.15f, 0.45f};
        if (hover_check_.ok() && build_->plant && hover_fertility_) {
            colour = fertility_colour(hover_fertility_->fertility);
        }
    }
    // The building's service area (HEAD byte 17), faintly: not for roads and such.
    if (!build_->demolish) {
        const auto* info = objects_.object(build_->id);
        static const std::set<std::string, std::less<>> kNoArea = {"STRASSE", "RAMPE", "RAMPEHIGH", "RAMPELOW", "PIER", "ZIERDE", "MAUER", "ZAUN"};
        const SDL_FColor area{1.0f, 0.95f, 0.7f, 0.16f};
        if (!hover_market_territory_.empty() && hover_city_ >= 0) {
            const auto& city = cities_[static_cast<std::size_t>(hover_city_)];
            for (const auto& block : hover_market_territory_) {
                for (int bit = 0; bit < 64; ++bit) {
                    if (!(block.mask & (1ull << bit))) continue;
                    const int fx = block.x + bit % 8;
                    const int fy = block.y + bit / 8;
                    if (!city.owns(fx, fy)) add_field(fx, fy, area);
                }
            }
        } else if (info && info->kind != "MARKT" && info->reach > 0 && !kNoArea.count(info->kind)) {
            for (int fy = std::max(0, f.y - info->reach); fy < std::min(island.height, f.y + f.height + info->reach); ++fy) {
                for (int fx = std::max(0, f.x - info->reach); fx < std::min(island.width, f.x + f.width + info->reach); ++fx) {
                    if (!f.contains(fx, fy) && assets::in_reach(f, info->reach, fx, fy)) add_field(fx, fy, area);
                }
            }
        }
    }
    if (build_->demolish && demolish_check_.bridge) {
        const auto& span = *demolish_check_.bridge;
        for (int i = 0; i < span.length; ++i) {
            add_field(span.x + i * span.dx(), span.y + i * span.dy(), colour, assets::BridgeSpan::deck_height);
        }
    } else if (!build_->demolish && !hover_bridge_.empty()) {
        for (const auto& piece : hover_bridge_) add_field(piece.x, piece.y, colour, piece.height);
    } else {
        for (int fy = f.y; fy < f.y + f.height; ++fy) {
            for (int fx = f.x; fx < f.x + f.width; ++fx) add_field(fx, fy, colour);
        }
    }
    draw_fields();
}

// After the player changed island `island` (or all with -1): the objects, the islands' far-view
// pictures and the cities' summaries are made again.
void MapView::after_change(int island, bool territory_changed, bool persist) {
    status_population_stamp_.reset();
    if (territory_changed || cities_.size() != borders_cities_) {
        build_borders();
        build_world_map();
    }
    objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
    objects_.set_ambient(islands_, cities_, island);
    if (selected_building_ && (island < 0 || selected_building_->island == island)) refresh_selected_building();
    for (auto& mesh : meshes_) {
        if (island < 0 || mesh.island == island) mesh.impostor.reset();
    }
    summarise_cities();
    if (persist && save_path_) save_game(*save_path_);
}

void MapView::update_road_drag(float x, float y) {
    if (!road_drag_ || !build_) return;
    auto& drag = *road_drag_;
    const auto end = drag_field_at(x, y);
    if (!end || end->island != drag.start.island) {
        drag.end = {};
        drag.preview = {};
        return;
    }
    const bool alternate = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
    if (drag.end.island == end->island && drag.end.x == end->x && drag.end.y == end->y &&
        drag.alternate_turn == alternate && drag.preview_second == economy_.seconds) return;
    drag.end = *end;
    drag.alternate_turn = alternate;
    drag.preview_second = economy_.seconds;
    drag.preview = assets::preview_road_line(world(), object_lookup(), object_ids_, build_->id, end->island,
                                            drag.start.x, drag.start.y, end->x, end->y, alternate, build_->rotation);
}

std::optional<MapView::Hover> MapView::drag_field_at(float x, float y) const {
    const SDL_FPoint mouse{x, y};
    if (!SDL_PointInRectFloat(&mouse, &map_rect_) || (hud_active() && from_world_map(x, y))) return std::nullopt;
    return field_at(x - map_rect_.x, y - map_rect_.y);
}

assets::Footprint MapView::AreaDrag::area() const {
    return {std::min(start.x, end.x), std::min(start.y, end.y),
            std::abs(start.x - end.x) + 1, std::abs(start.y - end.y) + 1};
}

void MapView::update_area_drag(float x, float y) {
    auto& drag = *area_drag_;
    const auto end = drag_field_at(x, y);
    const bool was_dragging = drag.moved;
    drag.moved = drag.moved || std::abs(x - press_x_) >= 4 || std::abs(y - press_y_) >= 4 ||
                 (end && (end->x != drag.start.x || end->y != drag.start.y));
    if (!end || end->island != drag.start.island) {
        drag.end = {};
        drag.targets.clear();
        drag.planting = {};
        drag.fertility.clear();
        drag.fertility_summary.reset();
        drag.infertile_fields = 0;
        return;
    }
    if (was_dragging == drag.moved && end->island == drag.end.island && end->x == drag.end.x && end->y == drag.end.y &&
        drag.preview_second == economy_.seconds) return;
    drag.end = *end;
    drag.preview_second = economy_.seconds;
    if (!drag.moved) return;
    if (build_->demolish) drag.targets = assets::preview_clear_area(world(), object_lookup(), drag.start.island, drag.area());
    else {
        drag.planting = assets::preview_plant_area(world(), object_lookup(), object_ids_, build_->id, drag.start.island, drag.area());
        drag.fertility.clear();
        drag.fertility_summary.reset();
        drag.infertile_fields = 0;
        assets::CropSiteSurvey summary;
        summary.minimum = 100;
        int total = 0;
        for (const auto& action : drag.planting.actions) {
            const auto* plant = objects_.object(action.id);
            const auto fertility = plant ? assets::crop_field_fertility(world(), object_lookup(), *plant,
                                                                        action.island, action.x, action.y) : std::nullopt;
            if (!fertility) break;
            drag.fertility.push_back(*fertility);
            ++summary.fields;
            if (*fertility == 0) ++drag.infertile_fields;
            summary.minimum = std::min(summary.minimum, *fertility);
            summary.maximum = std::max(summary.maximum, *fertility);
            total += *fertility;
        }
        if (summary.fields && summary.fields == static_cast<int>(drag.planting.actions.size())) {
            summary.fertility = total / summary.fields;
            drag.fertility_summary = summary;
        } else {
            drag.fertility.clear();
        }
    }
}

void MapView::finish_area_drag(float x, float y) {
    update_area_drag(x, y);
    const auto start = area_drag_->start;
    const auto end = area_drag_->end;
    const bool rectangle = area_drag_->moved;
    const auto area = area_drag_->area();
    area_drag_.reset();
    if (end.island < 0) return;
    if (!rectangle) {
        update_hover(x - map_rect_.x, y - map_rect_.y);
        place_hovered();
        return;
    }
    if (!build_->demolish) {
        const auto result = assets::plant_area(world(), object_lookup(), object_ids_, build_->id, start.island, area);
        if (result.actions.empty()) {
            build_message_ = assets::refusal_text(result.refusal);
        } else {
            log_wait();
            actions_.insert(actions_.end(), result.actions.begin(), result.actions.end());
            placed_ += static_cast<int>(result.actions.size());
            build_message_ = "Planted " + std::to_string(result.actions.size()) + " fields";
            if (result.skipped > 0) build_message_ += ", skipped " + std::to_string(result.skipped);
            after_change(start.island);
        }
        update_hover(x - map_rect_.x, y - map_rect_.y);
        return;
    }
    const auto targets = assets::clear_area(world(), object_lookup(), object_ids_, start.island, area);
    update_hover(x - map_rect_.x, y - map_rect_.y);
    if (targets.empty()) {
        build_message_ = "No roads or plants to clear";
        return;
    }
    log_wait();
    assets::Action action{assets::Action::Kind::ClearArea, 0, start.island, start.x, start.y};
    action.end_x = end.x;
    action.end_y = end.y;
    actions_.push_back(action);
    const auto roads = std::ranges::count_if(targets, [](const auto& t) { return t.road; });
    const auto plants = static_cast<std::ptrdiff_t>(targets.size()) - roads;
    build_message_ = "Cleared " + std::to_string(roads) + " roads, " + std::to_string(plants) + " plants";
    after_change(start.island);
}

void MapView::finish_road_drag(float x, float y) {
    update_road_drag(x, y);
    const auto& drag = *road_drag_;
    const auto end = drag.end;
    const auto start = drag.start;
    const bool alternate = drag.alternate_turn;
    road_drag_.reset();
    if (end.island < 0) return;
    const auto road = assets::build_road_line(world(), object_lookup(), object_ids_, build_->id, end.island,
                                             start.x, start.y, end.x, end.y, alternate, build_->rotation);
    std::string reason;
    if (road.refusal != assets::Refusal::None) {
        reason = assets::refusal_text(road.refusal);
        if (!road.missing.empty()) reason += " " + english_classes(road.missing);
    }
    if (road.actions.empty()) {
        build_message_ = reason.empty() ? "Road already built" : std::move(reason);
    } else {
        log_wait();
        actions_.insert(actions_.end(), road.actions.begin(), road.actions.end());
        placed_ += static_cast<int>(road.actions.size());
        const auto count = std::ranges::count_if(road.fields, [](const auto& field) {
            return field.state == assets::RoadLineState::New;
        });
        build_message_ = "Built " + std::to_string(count) + (count == 1 ? " road field" : " road fields");
        if (!reason.empty()) build_message_ += ". Stopped: " + reason;
        after_change(end.island);
    }
    update_hover(x - map_rect_.x, y - map_rect_.y);
}

void MapView::place_hovered() {
    if (!build_ || !hover_) return;
    const Uint64 started = SDL_GetTicksNS();
    if (build_->demolish) {
        const auto result = assets::demolish(world(), object_lookup(), objects_.object_ids(), hover_->island, hover_->x, hover_->y);
        std::string name = std::to_string(result.id);
        if (texts_) {
            if (const auto text = texts_->entry("ANLAGEN", result.id)) name = *text;
        }
        if (!result.ok) {
            build_message_ = result.reason;
            return;
        }
        log_wait();
        actions_.push_back(assets::Action{assets::Action::Kind::Demolish, 0, hover_->island, hover_->x, hover_->y, 0});
        build_message_ = "demolished: " + name;
        after_change(hover_->island, result.market_city >= 0);
        SDL_Log("Demolished %s on island %d at %d,%d (%.0f ms)", name.c_str(), hover_->island, hover_->x, hover_->y,
                static_cast<double>(SDL_GetTicksNS() - started) / 1e6);
        demolish_check_ = assets::check_demolish(world(), object_lookup(), hover_->island, hover_->x, hover_->y);
        return;
    }
    if (!build_->id) return;
    const auto check = assets::build(world(), object_lookup(), objects_.object_ids(), build_->id, hover_->island, hover_->x,
                                     hover_->y, hover_->rotation);
    if (!check.ok()) {
        build_message_ = assets::refusal_text(check.placement.refusal);
        if (check.placement.refusal == assets::Refusal::Locked) build_message_ += ": needs " + english_classes(check.missing);
        if (check.placement.refusal == assets::Refusal::TooExpensive || check.placement.refusal == assets::Refusal::CivicResearch)
            build_message_ += " " + check.missing;
        return;
    }
    log_wait();
    const bool market = !check.market_territory.empty();
    const auto action = check.founds ? assets::Action::Kind::Found :
                        market ? assets::Action::Kind::Market : assets::Action::Kind::Build;
    const int rotation = !check.bridge.empty() ? check.bridge.front().rotation :
                         check.placement.pier_rotation >= 0 ? check.placement.pier_rotation : hover_->rotation;
    actions_.push_back(assets::Action{action, check.id, hover_->island, hover_->x, hover_->y, rotation});
    ++placed_;
    after_change(hover_->island, market);
    const auto& b = build_menu_[static_cast<std::size_t>(build_->tab)].buttons[static_cast<std::size_t>(build_->button)];
    const auto alternate_name = check.id != build_->id && texts_ ? texts_->entry("ANLAGEN", check.id) : std::nullopt;
    const auto label = check.id == 1342 ? assets::research_name(assets::ResearchTopic::DeepWell) : b.name;
    const std::string name = alternate_name.value_or(label);
    build_message_ = (check.placement.replaced_building ? "upgraded: " : "built: ") + name;
    std::string left;
    const int stock_city = check.city >= 0 ? check.city : check.founds ? static_cast<int>(cities_.size()) - 1 : -1;
    if (const int human = human_player(); human >= 0 && stock_city >= 0) {
        const auto& stock = cities_[static_cast<std::size_t>(stock_city)].stock;
        const auto wares = assets::material_wares(ware_types_);
        left = std::to_string(players_[static_cast<std::size_t>(human)].money) + " gold";
        const char* names[4] = {"tools", "wood", "bricks", "marble"};
        for (std::size_t k = 0; k < 4; ++k) {
            if (wares[k] >= 0 && static_cast<std::size_t>(wares[k]) < stock.size()) {
                left += ", " + std::to_string(stock[static_cast<std::size_t>(wares[k])]) + " " + names[k];
            }
        }
    }
    if (check.founds) {
        build_message_ = "founded: " + cities_.back().name;
        SDL_Log("Founded the city %s on island %d (%zu territory blocks)", cities_.back().name.c_str(), hover_->island,
                cities_.back().territory.size());
    }
    SDL_Log("Built %s (%u) on island %d at %d,%d turned %d (%.0f ms); left: %s", name.c_str(), check.id, hover_->island, hover_->x,
            hover_->y, rotation, static_cast<double>(SDL_GetTicksNS() - started) / 1e6, left.c_str());
    // The ground under the mouse is now taken.
    update_hover_at_mouse();
}

void MapView::update_hover_at_mouse() {
    float mx = 0;
    float my = 0;
    SDL_GetMouseState(&mx, &my);
    SDL_RenderCoordinatesFromWindow(renderer_, mx, my, &mx, &my);
    const auto keep = hover_;
    update_hover(mx - map_rect_.x, my - map_rect_.y);
    if (!hover_ && keep) {
        // No mouse over the map (scripted clicks): check the same place again.
        hover_ = keep;
        if (build_ && !build_->demolish && build_->id) {
            auto check = assets::check_build(world(), object_lookup(), *objects_.object(build_->id), hover_->island, hover_->x,
                                              hover_->y, hover_->rotation);
            set_build_preview(std::move(check));
        }
    }
}

int MapView::human_player() const { return assets::human_player(players_); }

// ---------------------------------------------------------------- game time

void MapView::tick() {
    const Uint64 now = SDL_GetTicksNS();
    const double real = last_tick_ ? static_cast<double>(now - last_tick_) / 1e9 : 0;
    last_tick_ = now;
    scroll_at_edges(real);
    if (!settings_.play || source_ != MapSource::Scenarios || islands_.empty()) return;
    if (pending_play_) {
        const Uint64 started = SDL_GetTicksNS();
        for (int s = 0; s < *pending_play_; ++s) advance_one_second();
        SDL_Log("Played %d seconds of game time (%.0f ms); %lld gold", *pending_play_,
                static_cast<double>(SDL_GetTicksNS() - started) / 1e6,
                human_player() >= 0 ? static_cast<long long>(players_[static_cast<std::size_t>(human_player())].money) : 0LL);
        pending_play_.reset();
        autosave_if_due();
        summarise_cities();
        return;
    }
    if (paused_) return;
    clock_carry_ += std::min(real, 0.25) * speed_;
    bool changed = false;
    while (clock_carry_ >= 1) {
        clock_carry_ -= 1;
        advance_one_second();
        changed = true;
        if (economy_.seconds % 60 == 0 && human_player() >= 0) {
            SDL_Log("Game time %lld:00, %lld gold, %.0f inhabitants", static_cast<long long>(economy_.seconds / 60),
                    static_cast<long long>(players_[static_cast<std::size_t>(human_player())].money), last_step_.inhabitants);
        }
    }
    if (changed) {
        autosave_if_due();
        summarise_cities();
    }
}

void MapView::scroll_at_edges(double seconds) {
    if (!edge_scroll_on_ || seconds <= 0 || dragging_ || minimap_drag_window_ || islands_.empty()) return;
    const Point local{mouse_x_ - map_rect_.x, mouse_y_ - map_rect_.y};
    const float scale = hud_active() ? layout_.scale : 1.0f;
    const auto direction = edge_scroll_vector(local, map_rect_.w, map_rect_.h, 24 * scale);
    if (direction.x == 0 && direction.y == 0) return;
    if (hud_active()) {
        const SDL_FPoint pointer{mouse_x_, mouse_y_};
        if (build_) {
            const auto grid = build_grid();
            const SDL_FRect categories{grid.tabs_left, grid.top, grid.tab_w, grid.tab_h*static_cast<float>(build_menu_.size())};
            if (SDL_PointInRectFloat(&pointer, &categories)) return;
        }
        if (from_world_map(mouse_x_, mouse_y_) || over_option_tabs(pointer) || std::ranges::any_of(status_alerts_, [&](const auto& alert) {
                return SDL_PointInRectFloat(&pointer, &alert);
            })) return;
    }
    const float distance = static_cast<float>(edge_scroll_speed_) * scale * static_cast<float>(std::min(seconds, 0.05));
    camera_.pan(-distance * direction.x, -distance * direction.y);
    camera_.center.x = std::clamp(camera_.center.x, 0.0f, static_cast<float>(world_width_));
    camera_.center.y = std::clamp(camera_.center.y, 0.0f, static_cast<float>(world_height_));
    if (build_ && !road_drag_) update_hover(local.x, local.y);
}

void MapView::advance_one_second() {
    units_before_.resize(units_.size());
    for (std::size_t u = 0; u < units_.size(); ++u) units_before_[u] = assets::Waypoint{units_[u].x, units_[u].y};
    const bool had_plague = last_step_.sick_houses > 0;
    last_step_ = assets::step(economy_, world(), object_lookup());
    if (last_step_.fires_started > 0) speech_.announce(Speech::Notice::Fire);
    if (!had_plague && last_step_.sick_houses > 0) speech_.announce(Speech::Notice::Plague);
    if (last_step_.small_mines_depleted > 0) speech_.announce(Speech::Notice::OreDepleted);
    if (last_step_.research_finished) speech_.announce(Speech::Notice::ResearchComplete);
    if (last_step_.trade_route_warnings > 0) {
        SDL_Log("Trade routes: %d reached three skipped loads", last_step_.trade_route_warnings);
    }
    plant_islands_changed_.insert(last_step_.plant_islands_changed.begin(), last_step_.plant_islands_changed.end());
    ++unlogged_seconds_;
    if (last_step_.launched > 0) {
        build_message_ = units_.back().name + " is ready";
        SDL_Log("Game time %lld s: %d ship(s) launched, the last one \"%s\"", static_cast<long long>(economy_.seconds),
                last_step_.launched, units_.back().name.c_str());
    }
    if (last_step_.arrived > 0 || last_step_.trade_departed || last_step_.launched > 0) {
        objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
    }
    if (last_step_.risen > 0) {
        SDL_Log("Game time %lld s: %d house(s) rose to the next class", static_cast<long long>(economy_.seconds), last_step_.risen);
    }
    if (last_step_.fallen > 0) {
        SDL_Log("Game time %lld s: %d house(s) fell back to the class below", static_cast<long long>(economy_.seconds), last_step_.fallen);
    }
    const bool research_finished = last_step_.research_finished;
    if (research_finished && build_) {
        if (build_->id == 1341 && economy_.research(assets::ResearchTopic::DeepWell).complete) {
            select_build_button(build_->tab, build_->button);
        }
        update_hover_at_mouse();
    }
    const bool fire_event = last_step_.fires_started > 0 || last_step_.fires_extinguished > 0 || last_step_.houses_burned > 0;
    if (fire_event) {
        SDL_Log("Game time %lld s: %d fire(s) started, %d extinguished, %d homes destroyed",
                static_cast<long long>(economy_.seconds), last_step_.fires_started, last_step_.fires_extinguished, last_step_.houses_burned);
    }
    if (last_step_.small_mines_depleted > 0) ore_alert_until_ = economy_.seconds + 15;
    if (last_step_.shallow_ore_depleted > 0) {
        SDL_Log("Game time %lld s: %d shallow ore reserve(s) depleted",
                static_cast<long long>(economy_.seconds), last_step_.shallow_ore_depleted);
    }
    if (last_step_.risen > 0 || last_step_.fallen > 0 || last_step_.houses_burned > 0) after_change(-1);
    else if ((research_finished || fire_event || last_step_.shallow_ore_depleted > 0) && save_path_) save_game(*save_path_);
}

void MapView::log_wait() {
    if (unlogged_seconds_ <= 0) return;
    assets::Action wait;
    wait.kind = assets::Action::Kind::Wait;
    wait.seconds = unlogged_seconds_;
    actions_.push_back(wait);
    unlogged_seconds_ = 0;
}

void MapView::enter_game() {
    set_playing(true);
    paused_ = false;
    speed_ = 1;
    std::string start;
    for (const auto& path : scenario_files_.paths) {
        std::string name = path.filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name.starts_with("single")) {
            start = path.generic_string();
            break;
        }
    }
    enter(MapSource::Scenarios, start);
}

}  // namespace a1503::app
