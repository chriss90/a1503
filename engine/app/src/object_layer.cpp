// SPDX-License-Identifier: GPL-3.0-or-later
#include "object_layer.hpp"
#include "a1503/assets/ships.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <set>
#include <utility>

namespace a1503::app {

namespace {

constexpr int kAtlasWidth = 4096;
constexpr int kGutter = 2;  // transparent pixels between sprites, so filtering does not bleed

// Sprite keys: bit 63 clear: an Anlagen object (shadow, set, file, id, sprite); set: a figure (id,
// player, sprite). An animation's frames are consecutive sprites, so key + frame.
constexpr int kNoColour = 15;  // keep the sprite's own colours

std::uint64_t make_key(std::size_t file, std::uint16_t id, std::size_t set, bool shadow, std::size_t index,
                       int colour = kNoColour) {
    return (static_cast<std::uint64_t>(colour & 0xF) << 45) | (static_cast<std::uint64_t>(shadow) << 44) |
           (static_cast<std::uint64_t>(set & 0xF) << 40) |
           (static_cast<std::uint64_t>(file & 0xFF) << 32) | (static_cast<std::uint64_t>(id) << 16) | (index & 0xFFFF);
}

constexpr float kShadowOpacity = 0.45f;  // our choice; BSH_ALPHA only says where the shadow is

// A start time for an animation, so that neighbouring flags and smoke do not move in step.
std::uint32_t phase_for(int x, int y, std::size_t set) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u ^
                      static_cast<std::uint32_t>(set) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ (h >> 15);
}

constexpr std::uint64_t kFigureBit = 1ull << 63;

// Sprite `index` of a figure's animation for `action`, in the colour `colour` (index into kPlayerColours).
std::uint64_t make_figure_key(std::uint16_t figure, int colour, int action, std::size_t index) {
    return kFigureBit | (static_cast<std::uint64_t>(action & 0xFF) << 40) | (static_cast<std::uint64_t>(colour & 0xFF) << 32) |
           (static_cast<std::uint64_t>(figure) << 16) | (index & 0xFFFF);
}

const assets::FigureAnimation* exact_animation(const assets::FigureInfo& figure, int action) {
    for (const auto& a : figure.animations) {
        if (a.action == action) return &a;
    }
    return nullptr;
}

std::uint32_t mix(std::uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

// Figures mark the parts in their owner's colour with pure green, which is replaced keeping its brightness.
void recolour(assets::RgbaImage& image, int colour_index) {
    if (colour_index == kNoColour) return;
    const auto& colour = assets::kPlayerColours[static_cast<std::size_t>(colour_index) % assets::kPlayerColours.size()];
    for (auto& p : image.pixels) {
        if (p.a == 0 || p.g < 60 || p.g < 2 * std::max(p.r, p.b)) continue;
        const int light = p.g;
        p.r = static_cast<std::uint8_t>(colour.r * light / 255);
        p.g = static_cast<std::uint8_t>(colour.g * light / 255);
        p.b = static_cast<std::uint8_t>(colour.b * light / 255);
    }
}

int colour_of(const std::vector<assets::Player>& players, int number) {
    if (number < 0) return kNoColour;
    for (const auto& p : players) {
        if (p.number == number) return p.colour_or_default();
    }
    return number % static_cast<int>(assets::kPlayerColours.size());
}

}  // namespace

bool ObjectLayer::load(const std::filesystem::path& anlagen, const std::filesystem::path& fallback) {
    files_.clear();
    try {
        files_.push_back(assets::AnlagenFile::open(anlagen));
        SDL_Log("%s: %zu objects, %zu palettes", anlagen.filename().string().c_str(), files_[0].objects().size(),
                files_[0].palettes().size());
    } catch (const std::exception& error) {
        error_ = anlagen.filename().string() + ": " + error.what();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error_.c_str());
        return false;
    }
    std::error_code ec;
    if (!fallback.empty() && std::filesystem::exists(fallback, ec)) {
        try {
            files_.push_back(assets::AnlagenFile::open(fallback));
            SDL_Log("%s: %zu objects (for ids missing in %s)", fallback.filename().string().c_str(),
                    files_[1].objects().size(), anlagen.filename().string().c_str());
        } catch (const std::exception& error) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s: %s", fallback.filename().string().c_str(), error.what());
        }
    }
    return true;
}

bool ObjectLayer::load_figures(const std::filesystem::path& figuren) {
    try {
        figuren_ = assets::FigurenFile::open(figuren);
        SDL_Log("%s: %zu figures", figuren.filename().string().c_str(), figuren_->figures().size());
        return true;
    } catch (const std::exception& error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s: %s", figuren.filename().string().c_str(), error.what());
        return false;
    }
}

float ObjectLayer::relative_speed(std::uint32_t figure, std::uint32_t of) const {
    return figuren_ ? figuren_->relative_speed(figure, of) : 0;
}

std::vector<assets::ShipType> ObjectLayer::ship_types() const {
    return figuren_ ? assets::load_ship_types(*figuren_) : std::vector<assets::ShipType>{};
}

std::pair<std::size_t, const assets::AnlageInfo*> ObjectLayer::lookup(std::uint16_t id) const {
    for (std::size_t i = 0; i < files_.size(); ++i) {
        if (const auto* info = files_[i].find(id)) return {i, info};
    }
    return {0, nullptr};
}

void ObjectLayer::set_islands(const std::vector<assets::Island>& islands, const std::vector<assets::Unit>& units,
                              const std::vector<assets::City>& cities, const std::vector<assets::Player>& players,
                              int view_rotation) {
    Camera view;
    view.rotation = view_rotation & 3;
    placed_.clear();
    max_lift_ = 0;
    unknown_ = 0;
    units_ = 0;
    flags_ = 0;
    ownerless_ = 0;
    // Which palettes carry the player colour, per file.
    std::vector<std::map<std::uint32_t, bool>> player_palette(files_.size());
    const auto is_player = [&](std::size_t file, std::uint32_t palette) {
        auto [it, added] = player_palette[file].try_emplace(palette, false);
        if (added) it->second = assets::is_player_palette(files_[file].palette(palette));
        return it->second;
    };
    // The colour of the player whose city owns the field, or kNoColour.
    const auto owner_colour = [&](int island, int fx, int fy) {
        for (const auto& city : cities) {
            if (city.island == island && city.owns(fx, fy)) return colour_of(players, city.player);
        }
        return kNoColour;
    };
    std::set<std::tuple<int, int, int>> stationed;
    for (const auto& city : cities) {
        for (const auto& b : city.buildings) {
            if (!b.crew.empty()) stationed.emplace(city.island, b.x, b.y);
        }
    }
    // Atlases already made stay when they hold every sprite still needed (after building something
    // whose sprites are there); otherwise they are made again when drawn.
    keep_levels_ = true;
    if (files_.empty()) return;
    for (std::size_t island_index = 0; island_index < islands.size(); ++island_index) {
        const auto& island = islands[island_index];
        // Objects larger than one field are stored several times with the same record (up to 24
        // times for 6x6); each is drawn once.
        std::set<std::uint64_t> seen;
        for (const auto* list : {&island.objects, &island.buildings}) {
            for (const auto& object : *list) {
                const auto [file, info] = lookup(object.id);
                if (!info) {
                    ++unknown_;
                    continue;
                }
                if (info->size_x > 1 || info->size_y > 1) {
                    const std::uint64_t key = (static_cast<std::uint64_t>(object.id) << 40) |
                                              (static_cast<std::uint64_t>(object.rotation) << 32) |
                                              (static_cast<std::uint64_t>(object.x) << 16) | static_cast<std::uint64_t>(object.y);
                    if (!seen.insert(key).second) continue;
                }
                // The hot point stands in the middle of the object's fields. An odd rotation lays the object
                // across: its width and depth swap (the rule under which the game's buildings do not overlap,
                // see construction.hpp).
                const bool across = (object.rotation & 1) != 0;
                const float cx = static_cast<float>(island.x + object.x) + static_cast<float>(across ? info->size_y : info->size_x) / 2;
                const float cy = static_cast<float>(island.y + object.y) + static_cast<float>(across ? info->size_x : info->size_y) / 2;
                // All graphic sets; animations on top (type 9) after the others.
                for (const bool overlays : {false, true}) {
                    for (std::size_t s = 0; s < info->sets.size(); ++s) {
                        const auto& set = info->sets[s];
                        if ((set.type == assets::kSetOverlay) != overlays) continue;
                        const std::size_t count = set.sprites[0].size();
                        if (count == 0) continue;  // markers without graphics (grass ground, ...)
                        const int stage = set.type == assets::kSetPlant ? assets::growth_stage(set.frames, object.counter) : 0;
                        const auto index = assets::sprite_index(count, set.frames, (object.rotation + view.rotation) & 3, stage);
                        const bool animated = set.animated() && count % static_cast<std::size_t>(set.frames) == 0;
                        // The offset is given for rotation 0 and turns with the object.
                        float dx = set.offset_x;
                        float dy = set.offset_y;
                        // Each step of the object's rotation turns (dx, dy) into (dy, -dx), as the
                        // arms of wall corners turn (see the README).
                        for (int r = 0; r < (object.rotation & 3); ++r) dy = -std::exchange(dx, dy);
                        int colour = kNoColour;
                        if (is_player(file, set.palette)) {
                            colour = owner_colour(static_cast<int>(island_index), object.x, object.y);
                            ++flags_;
                            if (colour == kNoColour) ++ownerless_;
                        }
                        Placed p;
                        p.wx = cx + dx;
                        p.wy = cy + dy;
                        p.height = static_cast<float>(object.height);
                        p.lift = set.lift;
                        p.depth = view.depth(cx, cy);
                        p.key = make_key(file, object.id, s, false, index, colour);
                        p.island = static_cast<int>(island_index);
                        if (animated) {
                            p.frames = static_cast<std::uint16_t>(set.frames);
                            p.frame_ms = static_cast<std::uint16_t>(set.frame_ms);
                            if (list == &island.buildings) {
                                p.animation = assets::building_animation(set, info->production_seconds > 0 &&
                                                                        !info->ware.empty() && info->ware != "UNUSED");
                                if (p.animation != assets::BuildingAnimation::Always) {
                                    p.building = static_cast<int>(&object - list->data());
                                    p.crew = stationed.contains({p.island, object.x, object.y});
                                }
                            }
                            p.phase_ms = phase_for(island.x + object.x, island.y + object.y, s);
                        }
                        placed_.push_back(p);
                        if (set.shadows[0].size() == count) {
                            p.shadow = true;
                            p.lift = 0;
                            p.key = make_key(file, object.id, s, true, index);
                            placed_.push_back(p);
                        }
                    }
                }
            }
        }
    }
    // Ships and soldiers in their direction (sprites direction after direction, presumed): standing
    // (action 0, looped), and every few seconds one of their fidgets (actions 1-3: scratching,
    // swaying, ...) played once. The timing is ours; the game's is not known.
    steps_.clear();
    if (figuren_) {
        for (std::size_t u = 0; u < units.size(); ++u) {
            const auto& unit = units[u];
            if (!unit.route.empty()) continue;  // sailing: draw_unit
            const auto* figure = figuren_->find(unit.figure);
            const auto* standing = figure ? figure->animation(0) : nullptr;
            if (!standing || standing->directions() <= 0 || standing->frames <= 0) {
                ++unknown_;
                continue;
            }
            const int colour = colour_of(players, unit.player);
            const auto first_step = static_cast<std::uint32_t>(steps_.size());
            std::uint32_t time = 0;
            const auto play = [&](const assets::FigureAnimation& a, std::uint32_t for_ms) {
                const int directions = a.directions();
                if (directions <= 0 || a.frames <= 0) return;
                // A quarter turn of the view turns a figure by a quarter of its directions.
                const int turned = unit.direction + view.rotation * directions / 4;
                const auto base = static_cast<std::size_t>((turned % directions) * a.frames);
                const auto frame_ms = static_cast<std::uint32_t>(std::max(a.milliseconds, 20));
                // At least once through; a still picture just for `for_ms`.
                const std::uint32_t total = std::max(for_ms, frame_ms * static_cast<std::uint32_t>(a.frames));
                for (std::uint32_t t = 0, f = 0; t < total; t += frame_ms, f = (f + 1) % static_cast<std::uint32_t>(a.frames)) {
                    if (a.frames == 1) {
                        steps_.push_back(Step{make_figure_key(unit.figure, colour, a.action, base), time + total});
                        break;
                    }
                    steps_.push_back(Step{make_figure_key(unit.figure, colour, a.action, base + f), time + t + frame_ms});
                }
                time += total;
            };
            std::vector<const assets::FigureAnimation*> fidgets;
            for (int action = 1; action <= 3; ++action) {
                if (const auto* a = exact_animation(*figure, action)) fidgets.push_back(a);
            }
            const std::uint32_t seed = mix(static_cast<std::uint32_t>(u) * 2654435761u ^ unit.figure);
            if (fidgets.empty() && standing->frames == 1) {
                play(*standing, 1000);  // a still picture (ships)
            } else {
                for (int round = 0; round < 2; ++round) {
                    play(*standing, 3000 + mix(seed + static_cast<std::uint32_t>(round)) % 6000);
                    if (!fidgets.empty()) play(*fidgets[mix(seed ^ static_cast<std::uint32_t>(round + 7)) % fidgets.size()], 0);
                }
            }
            const auto index = static_cast<std::size_t>(
                ((unit.direction + view.rotation * standing->directions() / 4) % standing->directions()) * standing->frames);
            float height = 0;
            int island_index = -1;
            for (std::size_t i = 0; i < islands.size(); ++i) {
                const auto& island = islands[i];
                const int fx = static_cast<int>(unit.x) - island.x;
                const int fy = static_cast<int>(unit.y) - island.y;
                if (fx >= 0 && fy >= 0 && fx < island.width && fy < island.height) {
                    island_index = static_cast<int>(i);
                    // Ships float on the water; soldiers stand on the ground.
                    if (unit.kind == assets::UnitKind::Soldier) height = island.height_at(fx, fy);
                    break;
                }
            }
            Placed p;
            p.wx = unit.x;
            p.wy = unit.y;
            p.height = height;
            p.depth = view.depth(unit.x, unit.y);
            p.key = make_figure_key(unit.figure, colour, 0, index);
            p.island = island_index;
            p.first_step = first_step;
            p.step_count = static_cast<std::uint32_t>(steps_.size()) - first_step;
            p.period_ms = time;
            p.phase_ms = mix(seed + 99) % std::max<std::uint32_t>(time, 1);
            if (p.step_count <= 1) p.step_count = 0;  // one picture: the key is enough
            placed_.push_back(p);
            ++units_;
        }
    }
    // Back to front in the isometric view, across all islands.
    std::stable_sort(placed_.begin(), placed_.end(), [](const Placed& a, const Placed& b) { return a.depth < b.depth; });
    for (const auto& p : placed_) max_lift_ = std::max(max_lift_, p.lift);
    // Keep each atlas that has all the sprites now needed; the others are made again when drawn.
    for (auto& level : levels_) {
        if (!keep_levels_ || !level.built || level.pages.empty() || !index_frames(level, true)) level = Level{};
    }
    keep_levels_ = false;
}

assets::RgbaImage ObjectLayer::picture(std::uint16_t id, int rotation, int width, int height) const {
    const auto [file, info] = lookup(id);
    if (!info) return {};
    for (const auto& set : info->sets) {
        if (set.type == assets::kSetOverlay || set.sprites[0].empty()) continue;
        const int stage = set.type == assets::kSetPlant ? set.frames - 1 : 0;
        const auto index = assets::sprite_index(set.sprites[0].size(), set.frames, rotation, stage);
        for (int zoom = 0; zoom < assets::kAnlagenZoomLevels; ++zoom) {
            const auto& sprites = set.sprites[static_cast<std::size_t>(zoom)];
            if (index >= sprites.size()) continue;
            if ((sprites[index].width > width || sprites[index].height > height) && zoom + 1 < assets::kAnlagenZoomLevels) continue;
            try {
                return files_[file].decode(set, zoom, index);
            } catch (const std::exception& error) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "picture of %u: %s", id, error.what());
                return {};
            }
        }
    }
    return {};
}

// Each placed object's frames in a level's atlas.
bool ObjectLayer::index_frames(Level& level, bool all_needed) {
    level.first_frame.resize(placed_.size());
    level.frame_entries.clear();
    for (std::size_t i = 0; i < placed_.size(); ++i) {
        level.first_frame[i] = static_cast<std::uint32_t>(level.frame_entries.size());
        const Placed& p = placed_[i];
        const auto count = p.step_count ? p.step_count : p.frames;
        for (std::uint32_t f = 0; f < count; ++f) {
            const auto key = p.step_count ? steps_[p.first_step + f].key : p.key + f;
            const auto it = level.entries.find(key);
            if (it == level.entries.end() && all_needed) return false;
            level.frame_entries.push_back(it == level.entries.end() ? nullptr : &it->second);
        }
    }
    return true;
}

void ObjectLayer::build_level(int level) {
    const Uint64 started = SDL_GetTicksNS();
    Level& out = levels_[static_cast<std::size_t>(level)];
    out.built = true;
    std::set<std::uint64_t> keys;
    for (const auto& p : placed_) {
        if (p.step_count) {
            for (std::uint32_t s = 0; s < p.step_count; ++s) keys.insert(steps_[p.first_step + s].key);
        } else {
            for (std::uint64_t f = 0; f < p.frames; ++f) keys.insert(p.key + f);
        }
    }

    struct Item {
        std::uint64_t key;
        assets::RgbaImage image;
        int hot_x, hot_y;
        int x = 0, y = 0;
    };
    std::vector<Item> items;
    for (const auto key : keys) {
        const std::size_t index = key & 0xFFFF;
        const auto id = static_cast<std::uint16_t>((key >> 16) & 0xFFFF);
        try {
            if (key & kFigureBit) {
                const auto* figure = figuren_ ? figuren_->find(id) : nullptr;
                const int action = static_cast<int>((key >> 40) & 0xFF);
                const auto* animation = figure ? (action ? exact_animation(*figure, action) : figure->animation(0)) : nullptr;
                if (!animation || index >= animation->sprites[static_cast<std::size_t>(level)].size()) continue;
                const auto& sprite = animation->sprites[static_cast<std::size_t>(level)][index];
                auto image = figuren_->decode(*figure, *animation, level, index);
                recolour(image, static_cast<int>((key >> 32) & 0xFF));
                items.push_back(Item{key, std::move(image), sprite.hot_x, sprite.hot_y});
            } else {
                const std::size_t file = (key >> 32) & 0xFF;
                const std::size_t set_index = (key >> 40) & 0xF;
                const bool shadow = (key >> 44) & 1;
                const int colour = static_cast<int>((key >> 45) & 0xF);
                const auto* info = files_[file].find(id);
                if (!info || set_index >= info->sets.size()) continue;
                const auto& set = info->sets[set_index];
                const auto& sprites = (shadow ? set.shadows : set.sprites)[static_cast<std::size_t>(level)];
                if (index >= sprites.size()) continue;
                assets::RgbaImage image;
                if (colour != kNoColour && !shadow) {
                    const auto& c = assets::kPlayerColours[static_cast<std::size_t>(colour) % assets::kPlayerColours.size()];
                    const auto palette = assets::with_player_colour(files_[file].palette(set.palette), c.r, c.g, c.b);
                    image = assets::decode_sprite(sprites[index], files_[file].read_sprite(level, sprites[index]), palette);
                } else {
                    image = files_[file].decode(set, level, index, shadow);
                }
                items.push_back(Item{key, std::move(image), sprites[index].hot_x, sprites[index].hot_y});
            }
        } catch (const std::exception& error) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s %u sprite %zu: %s", (key & kFigureBit) ? "figure" : "object", id,
                        index, error.what());
        }
    }
    if (items.empty()) return;

    // Shelf packing, tallest first, on pages as tall as the renderer allows.
    int max_size = static_cast<int>(
        SDL_GetNumberProperty(SDL_GetRendererProperties(renderer_), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0));
    if (max_size <= 0) max_size = 8192;
    std::vector<Item*> order;
    for (auto& item : items) order.push_back(&item);
    std::sort(order.begin(), order.end(), [](const Item* a, const Item* b) { return a->image.height > b->image.height; });
    std::vector<int> page_heights{0};
    std::vector<int> item_page(items.size(), -1);  // -1: larger than a page, left out
    int x = kGutter;
    int y = kGutter;
    int row_height = 0;
    for (Item* item : order) {
        if (item->image.width + 2 * kGutter > kAtlasWidth || item->image.height + 2 * kGutter > max_size) continue;
        if (x + item->image.width + kGutter > kAtlasWidth) {
            x = kGutter;
            y += row_height + kGutter;
            row_height = 0;
        }
        if (y + item->image.height + kGutter > max_size) {
            page_heights.back() = y;
            page_heights.push_back(0);
            x = kGutter;
            y = kGutter;
            row_height = 0;
        }
        item->x = x;
        item->y = y;
        item_page[static_cast<std::size_t>(item - items.data())] = static_cast<int>(page_heights.size()) - 1;
        x += item->image.width + kGutter;
        row_height = std::max(row_height, item->image.height);
    }
    page_heights.back() = y + row_height + kGutter;

    std::vector<assets::RgbaImage> atlases(page_heights.size());
    for (std::size_t page = 0; page < atlases.size(); ++page) {
        atlases[page].width = kAtlasWidth;
        atlases[page].height = page_heights[page];
        atlases[page].pixels.assign(static_cast<std::size_t>(kAtlasWidth) * static_cast<std::size_t>(page_heights[page]),
                                    assets::Rgba{});
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
        const Item& item = items[i];
        const int page = item_page[i];
        if (page < 0) continue;
        assets::RgbaImage& atlas = atlases[static_cast<std::size_t>(page)];
        for (int sy = 0; sy < item.image.height; ++sy) {
            for (int sx = 0; sx < item.image.width; ++sx) {
                assets::Rgba c = item.image.pixels[static_cast<std::size_t>(sy * item.image.width + sx)];
                // Premultiplied alpha: no dark fringes when the sprite is scaled with linear filtering.
                c.r = static_cast<std::uint8_t>(c.r * c.a / 255);
                c.g = static_cast<std::uint8_t>(c.g * c.a / 255);
                c.b = static_cast<std::uint8_t>(c.b * c.a / 255);
                atlas.pixels[static_cast<std::size_t>((item.y + sy) * atlas.width + item.x + sx)] = c;
            }
        }
        const float aw = static_cast<float>(atlas.width);
        const float ah = static_cast<float>(atlas.height);
        out.entries[item.key] = AtlasEntry{static_cast<float>(item.x) / aw, static_cast<float>(item.y) / ah,
                                           static_cast<float>(item.x + item.image.width) / aw,
                                           static_cast<float>(item.y + item.image.height) / ah,
                                           static_cast<float>(item.image.width), static_cast<float>(item.image.height),
                                           static_cast<float>(item.hot_x), static_cast<float>(item.hot_y), page};
        out.max_above = std::max(out.max_above, static_cast<float>(item.hot_y));
        out.max_below = std::max(out.max_below, static_cast<float>(item.image.height - item.hot_y));
    }
    index_frames(out);
    int total_height = 0;
    for (const auto& atlas : atlases) {
        auto texture = make_texture(renderer_, atlas, SDL_SCALEMODE_LINEAR);
        if (!texture) {
            error_ = "cannot create a " + std::to_string(atlas.width) + "x" + std::to_string(atlas.height) + " sprite atlas";
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error_.c_str());
            out.pages.clear();
            return;
        }
        SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        out.pages.push_back(std::move(texture));
        total_height += atlas.height;
    }
    SDL_Log("Object sprites zoom %d: %zu sprites on %zu atlas page(s) %d wide, %d high in all (%.0f ms)", level,
            items.size(), atlases.size(), kAtlasWidth, total_height, static_cast<double>(SDL_GetTicksNS() - started) / 1e6);
}

void ObjectLayer::set_ambient(const std::vector<assets::Island>& islands, const std::vector<assets::City>& cities, int changed) {
    if (!figuren_) return;
    if (ambient_.size() != islands.size()) {
        ambient_.resize(islands.size());
        changed = -1;
    }
    const assets::ObjectLookup lookup = [&](std::uint16_t id) { return object(id); };
    for (std::size_t index = 0; index < islands.size(); ++index) {
        if (changed >= 0 && index != static_cast<std::size_t>(changed)) continue;
        const auto& island = islands[index];
        ambient_[index] = {island.x, island.y, assets::plan_ambient(island, lookup, cities, static_cast<int>(index))};
    }
}

void ObjectLayer::draw_unit(const Camera& camera, const assets::Unit& unit, float x, float y, int action,
                            const std::vector<assets::Player>& players, float lift, std::uint64_t animation_ms, bool submerged) {
    if (!figuren_) return;
    const auto* figure = figuren_->find(unit.figure);
    const auto* animation = figure ? (action ? exact_animation(*figure, action) : nullptr) : nullptr;
    if (!animation && figure) animation = figure->animation(0);
    if (!animation || animation->directions() <= 0 || animation->frames <= 0) return;
    const float field = 2 * camera.zoom;
    const int level = field >= 0.75f * assets::kAnlagenFieldWidth ? 0 : field >= 0.375f * assets::kAnlagenFieldWidth ? 1 : 2;
    const float scale = field / static_cast<float>(assets::kAnlagenFieldWidth >> level);
    const int directions = animation->directions();
    const int turned = (unit.direction + camera.rotation * directions / 4) % directions;
    const auto frame = (animation_ms / static_cast<std::uint64_t>(std::max(1, animation->milliseconds))) %
                       static_cast<std::uint64_t>(animation->frames);
    const auto index = static_cast<std::size_t>(turned * animation->frames) + static_cast<std::size_t>(frame);
    const int colour = colour_of(players, unit.player);
    const std::uint64_t key = make_figure_key(unit.figure, colour, animation->action, index) ^ (static_cast<std::uint64_t>(level) << 60);
    auto it = unit_sprites_.find(key);
    if (it == unit_sprites_.end()) {
        UnitSprite sprite;
        const auto& sprites = animation->sprites[static_cast<std::size_t>(level)];
        if (index < sprites.size()) {
            try {
                auto image = figuren_->decode(*figure, *animation, level, index);
                recolour(image, colour);
                sprite.texture = make_texture(renderer_, image, SDL_SCALEMODE_LINEAR);
                sprite.width = static_cast<float>(image.width);
                sprite.height = static_cast<float>(image.height);
                sprite.hot_x = static_cast<float>(sprites[index].hot_x);
                sprite.hot_y = static_cast<float>(sprites[index].hot_y);
            } catch (const std::exception& error) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "figure %u: %s", unit.figure, error.what());
            }
        }
        it = unit_sprites_.emplace(key, std::move(sprite)).first;
    }
    if (!it->second.texture) return;
    const auto& sp = it->second;
    const Point anchor = camera.to_screen(x, y, lift);
    const SDL_FRect dst{anchor.x - sp.hot_x * scale, anchor.y - sp.hot_y * scale, sp.width * scale, sp.height * scale};
    if (!submerged) {
        SDL_RenderTexture(renderer_, sp.texture.get(), nullptr, &dst);
        return;
    }
    // The sea stays visible through the whale. Moving bands change the opacity across its
    // body, with the original sprite's alpha also masking the effect at its outline.
    constexpr int strips = 8;
    std::array<SDL_Vertex, (strips + 1) * 2> vertices;
    std::array<int, strips * 6> indices;
    const float phase = static_cast<float>(animation_ms % 1900) / 1900 * 6.2831853f;
    for (int i = 0; i <= strips; ++i) {
        const auto row = static_cast<std::size_t>(i * 2);
        const float v = static_cast<float>(i) / strips;
        const float py = dst.y + dst.h * v;
        for (std::size_t side = 0; side < 2; ++side) {
            const float u = static_cast<float>(side);
            const float wave = std::sin(phase + 10 * v + 3 * u);
            vertices[row + side] = {{dst.x + dst.w * u, py},
                                    {0.64f, 0.83f, 0.96f, 0.60f + 0.13f * wave}, {u, v}};
        }
        if (i == strips) break;
        const auto at = static_cast<std::size_t>(i * 6);
        const int base = i * 2;
        const std::array<int, 6> quad{base, base + 1, base + 3, base, base + 3, base + 2};
        std::copy(quad.begin(), quad.end(), indices.begin() + static_cast<std::ptrdiff_t>(at));
    }
    SDL_RenderGeometry(renderer_, sp.texture.get(), vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

std::size_t ObjectLayer::draw_ambient_routes(const Camera& camera, float lift, std::optional<assets::AmbientKind> filter) {
    std::size_t shown = 0;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    std::vector<SDL_FPoint> points;
    for (const auto& region : ambient_) {
        for (const auto& actor : region.actors) {
            if (filter && actor.kind != *filter) continue;
            const auto render = [&](const std::vector<assets::AmbientTile>& route, Uint8 opacity) {
                if (route.size() < 2) return false;
                points.clear();
                float left = camera.width + 1, top = camera.height + 1, right = -1, bottom = -1;
                for (const auto& tile : route) {
                    const auto p = camera.to_screen(static_cast<float>(region.x + tile.x) + 0.5f,
                                                     static_cast<float>(region.y + tile.y) + 0.5f,
                                                     static_cast<float>(tile.height) * lift);
                    points.push_back({p.x, p.y});
                    left = std::min(left, p.x);
                    right = std::max(right, p.x);
                    top = std::min(top, p.y);
                    bottom = std::max(bottom, p.y);
                }
                if (left > camera.width || top > camera.height || right < 0 || bottom < 0) return false;
                switch (actor.kind) {
                case assets::AmbientKind::Walker: SDL_SetRenderDrawColor(renderer_, 255, 202, 106, opacity); break;
                case assets::AmbientKind::Wildlife: SDL_SetRenderDrawColor(renderer_, 168, 255, 117, opacity); break;
                case assets::AmbientKind::Whale: SDL_SetRenderDrawColor(renderer_, 109, 224, 255, opacity); break;
                }
                SDL_RenderLines(renderer_, points.data(), static_cast<int>(points.size()));
                const auto p = points.back();
                const SDL_FRect endpoint{p.x - 2, p.y - 2, 4, 4};
                SDL_RenderFillRect(renderer_, &endpoint);
                return true;
            };
            bool on_screen = render(actor.route, 220);
            for (const auto& route : actor.alternate_routes) on_screen = render(route, 145) || on_screen;
            if (on_screen) ++shown;
        }
    }
    return shown;
}

void ObjectLayer::draw(const Camera& camera, float lift_per_height, int island,
                       std::optional<std::uint64_t> ambient_time, std::span<const assets::Island> simulation) {
    drawn_ = 0;
    if ((placed_.empty() && !ambient_time) || files_.empty()) return;
    struct MovingFigure {
        float depth;
        assets::AmbientPose pose;
        std::uint16_t figure;
        std::uint64_t animation_ms;
        bool submerged;
    };
    std::vector<MovingFigure> moving;
    if (ambient_time && island == kAll) {
        for (const auto& region : ambient_) {
            for (const auto& actor : region.actors) {
                auto pose = assets::ambient_pose(actor, *ambient_time);
                pose.x += static_cast<float>(region.x);
                pose.y += static_cast<float>(region.y);
                const auto p = camera.to_screen(pose.x, pose.y, pose.height * lift_per_height);
                const float margin = 3 * camera.zoom;
                if (p.x < -margin || p.y < -margin || p.x > camera.width + margin || p.y > camera.height + margin) continue;
                moving.push_back({camera.depth(pose.x, pose.y), pose, actor.figure, *ambient_time + actor.phase_ms,
                                  actor.kind == assets::AmbientKind::Whale && waterways_on_});
            }
        }
        std::stable_sort(moving.begin(), moving.end(), [](const MovingFigure& a, const MovingFigure& b) { return a.depth < b.depth; });
    }
    const auto draw_moving = [&](const MovingFigure& actor) {
        const auto& pose = actor.pose;
        assets::Unit unit;
        unit.figure = actor.figure;
        unit.player = -1;
        unit.direction = assets::ship_direction(static_cast<float>(pose.dx), static_cast<float>(pose.dy)) / 2;
        draw_unit(camera, unit, pose.x, pose.y, pose.action, {}, pose.height * lift_per_height, actor.animation_ms, actor.submerged);
    };
    // The sprite level whose field width is nearest above the screen's (sharper when shrunk).
    const float field = 2 * camera.zoom;
    level_ = field >= 0.75f * assets::kAnlagenFieldWidth ? 0 : field >= 0.375f * assets::kAnlagenFieldWidth ? 1 : 2;
    Level& level = levels_[static_cast<std::size_t>(level_)];
    if (!level.built) build_level(level_);
    if (level.pages.empty()) {
        for (const auto& actor : moving) draw_moving(actor);
        return;
    }
    const float scale = field / static_cast<float>(assets::kAnlagenFieldWidth >> level_);
    const std::uint64_t now = ambient_time.value_or(time_ms_.value_or(island >= 0 ? 0 : SDL_GetTicks()));

    shadow_vertices_.resize(level.pages.size());
    shadow_indices_.resize(level.pages.size());
    for (auto& v : shadow_vertices_) v.clear();
    for (auto& v : shadow_indices_) v.clear();
    vertices_.clear();
    indices_.clear();
    int batch_page = -1;
    // Objects are drawn back to front; a batch ends where the atlas page changes.
    const auto flush = [&] {
        if (!vertices_.empty() && batch_page >= 0) {
            SDL_RenderGeometry(renderer_, level.pages[static_cast<std::size_t>(batch_page)].get(), vertices_.data(),
                               static_cast<int>(vertices_.size()), indices_.data(), static_cast<int>(indices_.size()));
        }
        vertices_.clear();
        indices_.clear();
    };
    const SDL_FColor white{1, 1, 1, 1};
    const SDL_FColor shade{1, 1, 1, kShadowOpacity};
    // Only a band of depth (wx + wy) can reach the screen, and placed_ is sorted by depth: a field
    // deeper by 1 lies zoom / 2 pixels lower; sprites reach max_above / max_below beyond their hot
    // point and stand up to the highest HEIGHT plus the highest lift above the ground. The slack
    // covers sets whose offset moves them away from their object's depth.
    std::size_t first = 0;
    std::size_t last = placed_.size();
    if (camera.isometric && camera.zoom > 0) {
        constexpr float kSlack = 8;  // fields
        const float per_depth = camera.zoom * 0.5f;
        const float centre = camera.depth(camera.center.x, camera.center.y);
        const float lift_px = (255 * lift_per_height + max_lift_) * camera.zoom;
        const float d0 = centre - (camera.height / 2 + level.max_below * scale) / per_depth - kSlack;
        const float d1 = centre + (camera.height / 2 + level.max_above * scale + lift_px) / per_depth + kSlack;
        const auto by_depth = [](const Placed& p, float d) { return p.depth < d; };
        first = static_cast<std::size_t>(std::lower_bound(placed_.begin(), placed_.end(), d0, by_depth) - placed_.begin());
        last = static_cast<std::size_t>(std::lower_bound(placed_.begin(), placed_.end(), d1, by_depth) - placed_.begin());
    }
    // Shadows lie on the ground, under every object: they go first, in their own batches.
    quads_.clear();
    for (std::size_t i = first; i < last; ++i) {
        const Placed& p = placed_[i];
        if (island >= 0 && p.island != island) continue;
        if (island == kAtSea && p.island >= 0) continue;
        if (p.shadow && !shadows_on_) continue;
        bool freeze_frame = false;
        if (p.building >= 0 && p.island >= 0 && static_cast<std::size_t>(p.island) < simulation.size()) {
            using assets::BuildingAnimation;
            using assets::ProductionState;
            const auto& buildings = simulation[static_cast<std::size_t>(p.island)].buildings;
            if (static_cast<std::size_t>(p.building) >= buildings.size()) continue;
            const auto& b = buildings[static_cast<std::size_t>(p.building)];
            const auto& policy = b.production;
            const bool works = !policy.paused &&
                ((policy.primary && b.production_state[0] != ProductionState::Waiting) ||
                 (policy.secondary && b.production_state[1] == ProductionState::Working));
            if (p.animation == BuildingAnimation::CrewFlag && !p.crew) continue;
            if (p.animation == BuildingAnimation::WorkOverlay && (!works || island >= 0)) continue;
            freeze_frame = p.animation == BuildingAnimation::Machinery && (!works || island >= 0);
        }
        std::uint32_t frame = 0;
        if (p.step_count) {
            // The step whose end lies after this moment of the period.
            const auto t = static_cast<std::uint32_t>((now + p.phase_ms) % std::max<std::uint32_t>(p.period_ms, 1));
            const auto begin = steps_.begin() + p.first_step;
            const auto it = std::upper_bound(begin, begin + p.step_count, t, [](std::uint32_t v, const Step& s) { return v < s.end_ms; });
            frame = static_cast<std::uint32_t>(std::min<std::ptrdiff_t>(it - begin, p.step_count - 1));
        } else if (!freeze_frame && p.frames > 1 && p.frame_ms > 0) {
            frame = static_cast<std::uint32_t>(((now + p.phase_ms) / p.frame_ms) % p.frames);
        }
        const AtlasEntry* entry = level.frame_entries[level.first_frame[i] + frame];
        if (!entry) continue;
        const AtlasEntry& e = *entry;
        const Point anchor = camera.to_screen(p.wx, p.wy, p.height * lift_per_height + p.lift);
        const float x0 = anchor.x - e.hot_x * scale;
        const float y0 = anchor.y - e.hot_y * scale;
        const float x1 = x0 + e.width * scale;
        const float y1 = y0 + e.height * scale;
        if (x1 < 0 || y1 < 0 || x0 > camera.width || y0 > camera.height) continue;
        auto& vertices = p.shadow ? shadow_vertices_[static_cast<std::size_t>(e.page)] : vertices_;
        auto& indices = p.shadow ? shadow_indices_[static_cast<std::size_t>(e.page)] : indices_;
        if (!p.shadow) {
            quads_.push_back(Quad{entry, x0, y0, x1, y1, p.depth});
            continue;
        }
        const auto base = static_cast<int>(vertices.size());
        vertices.push_back(SDL_Vertex{{x0, y0}, shade, {e.u0, e.v0}});
        vertices.push_back(SDL_Vertex{{x1, y0}, shade, {e.u1, e.v0}});
        vertices.push_back(SDL_Vertex{{x1, y1}, shade, {e.u1, e.v1}});
        vertices.push_back(SDL_Vertex{{x0, y1}, shade, {e.u0, e.v1}});
        for (const int k : {0, 1, 2, 0, 2, 3}) indices.push_back(base + k);
    }
    for (std::size_t page = 0; page < level.pages.size(); ++page) {
        if (shadow_vertices_[page].empty()) continue;
        SDL_RenderGeometry(renderer_, level.pages[page].get(), shadow_vertices_[page].data(),
                           static_cast<int>(shadow_vertices_[page].size()), shadow_indices_[page].data(),
                           static_cast<int>(shadow_indices_[page].size()));
    }
    auto walker = moving.begin();
    for (const auto& q : quads_) {
        while (walker != moving.end() && walker->depth < q.depth) {
            flush();
            draw_moving(*walker++);
        }
        const AtlasEntry& e = *q.entry;
        if (e.page != batch_page) {
            flush();
            batch_page = e.page;
        }
        const auto base = static_cast<int>(vertices_.size());
        vertices_.push_back(SDL_Vertex{{q.x0, q.y0}, white, {e.u0, e.v0}});
        vertices_.push_back(SDL_Vertex{{q.x1, q.y0}, white, {e.u1, e.v0}});
        vertices_.push_back(SDL_Vertex{{q.x1, q.y1}, white, {e.u1, e.v1}});
        vertices_.push_back(SDL_Vertex{{q.x0, q.y1}, white, {e.u0, e.v1}});
        for (const int k : {0, 1, 2, 0, 2, 3}) indices_.push_back(base + k);
        ++drawn_;
    }
    flush();
    for (; walker != moving.end(); ++walker) draw_moving(*walker);
}

}  // namespace a1503::app
