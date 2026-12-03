// SPDX-License-Identifier: GPL-3.0-or-later
// The objects of the islands (trees, bushes, grass, rocks from GELAENDE; roads and buildings from
// PROD2) with their sprites from Anlagen.dat (every graphic set: the object, its smoke and flags,
// animated, and the shadows of trees), and the ships and soldiers of a scenario with their
// sprites from Figuren.dat, drawn in the isometric view, back to front.
#pragma once

#include "camera.hpp"
#include "draw.hpp"
#include "a1503/assets/ambient.hpp"
#include "a1503/assets/anlagen_file.hpp"
#include "a1503/assets/figuren_file.hpp"
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/scenario_file.hpp"
#include "a1503/assets/shipyards.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace a1503::app {

class ObjectLayer {
public:
    explicit ObjectLayer(SDL_Renderer* renderer) : renderer_(renderer) {}

    // Opens Anlagen.dat (its index only) and, if it exists, a second file whose objects fill in the
    // ids the first lacks (Anlagen.addon: buildings of the add-on). False, with error(), if the first
    // cannot be read.
    bool load(const std::filesystem::path& anlagen, const std::filesystem::path& fallback = {});
    // Opens Figuren.dat (its index only) for ships and soldiers. False if it cannot be read.
    bool load_figures(const std::filesystem::path& figuren);
    // FigurenFile::relative_speed, 0 without figures.
    float relative_speed(std::uint32_t figure, std::uint32_t of) const;
    std::vector<assets::ShipType> ship_types() const;
    // The islands of the map, each at its position (island.x, island.y) in the world, and the units
    // standing on it (soldiers take the height of their island's field). Flags take the colour of the
    // player whose city territory they stand in (`cities` refer to `islands` by index), units the
    // colour of their player.
    // `view_rotation`: the camera's quarter turns. Objects then show the sprite of their rotation plus
    // the view's, figures their direction turned as far, and back to front follows the turned view.
    void set_islands(const std::vector<assets::Island>& islands, const std::vector<assets::Unit>& units = {},
                     const std::vector<assets::City>& cities = {}, const std::vector<assets::Player>& players = {},
                     int view_rotation = 0);
    // `lift_per_height`: how far one HEIGHT unit raises a point, in camera zoom units (0: flat).
    // `island`: only the objects of that island (index into set_islands), all with kAll, or only
    // those on no island (ships at sea) with kAtSea.
    static constexpr int kAll = -1;
    static constexpr int kAtSea = -2;
    // Animations show the frame of `time_ms` (by default the time since SDL started).
    void draw(const Camera& camera, float lift_per_height, int island = kAll,
              std::optional<std::uint64_t> ambient_time = std::nullopt,
              std::span<const assets::Island> simulation = {});
    void set_ambient(const std::vector<assets::Island>& islands, const std::vector<assets::City>& cities, int changed = -1);
    std::size_t draw_ambient_routes(const Camera& camera, float lift, std::optional<assets::AmbientKind> filter);
    // One moving unit at world point (x, y), in its direction plus the view's, and in its
    // player's colour. Lift is in camera zoom units, and time selects a frame of the action.
    void draw_unit(const Camera& camera, const assets::Unit& unit, float x, float y, int action,
                   const std::vector<assets::Player>& players, float lift = 0, std::uint64_t animation_ms = 0, bool submerged = false);
    void set_time(std::optional<std::uint64_t> time_ms) { time_ms_ = time_ms; }
    void set_shadows(bool on) { shadows_on_ = on; }
    bool shadows() const { return shadows_on_; }
    void set_waterways(bool on) { waterways_on_ = on; }
    bool waterways() const { return waterways_on_; }

    const std::string& error() const { return error_; }
    // The object with this id (Anlagen.dat, else Anlagen.addon), or nullptr.
    const assets::AnlageInfo* object(std::uint16_t id) const { return lookup(id).second; }
    // The ids of all objects of all files.
    std::vector<std::uint16_t> object_ids() const {
        std::vector<std::uint16_t> ids;
        for (const auto& file : files_) {
            for (const auto& [id, o] : file.objects()) ids.push_back(static_cast<std::uint16_t>(id));
        }
        return ids;
    }
    // The object as one picture in `rotation` (its first set that is not an animation on top, at the
    // largest zoom that fits into width x height; grown plants full grown). Empty if none.
    assets::RgbaImage picture(std::uint16_t id, int rotation, int width, int height) const;
    std::size_t object_count() const { return placed_.size(); }
    std::size_t unknown_count() const { return unknown_; }  // records whose id no file knows
    std::size_t unit_count() const { return units_; }
    std::size_t flag_count() const { return flags_; }      // objects drawn in a player's colour
    std::size_t ownerless_flags() const { return ownerless_; }  // ... outside every territory
    std::size_t drawn() const { return drawn_; }
    int level() const { return level_; }

private:
    struct AmbientIsland {
        int x, y;
        std::vector<assets::AmbientActor> actors;
    };
    std::vector<AmbientIsland> ambient_;

    struct Placed {
        float wx = 0;   // where the hot point stands, in fields
        float wy = 0;
        float height = 0;  // HEIGHT units
        float lift = 0;    // and above that, in camera zoom units (smoke on a chimney)
        float depth = 0;   // back to front: the object's wx + wy, shared by all its sets
        std::uint64_t key = 0;  // first frame; see make_key / make_figure_key
        int island = 0;
        std::uint16_t frames = 1;  // animation frames: keys key .. key + frames - 1
        std::uint16_t frame_ms = 0;
        std::uint32_t phase_ms = 0;
        bool shadow = false;
        int building = -1;
        bool crew = false;
        assets::BuildingAnimation animation = assets::BuildingAnimation::Always;
        // Figures: a timeline of steps_ (standing, now and then fidgeting), repeated; key unused.
        std::uint32_t first_step = 0;
        std::uint32_t step_count = 0;
        std::uint32_t period_ms = 0;
    };
    // One frame of a figure's timeline, shown until `end_ms` into the period.
    struct Step {
        std::uint64_t key;
        std::uint32_t end_ms;
    };
    struct AtlasEntry {
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        float width = 0, height = 0;
        float hot_x = 0, hot_y = 0;
        int page = 0;
    };
    struct Level {
        bool built = false;
        std::vector<TexturePtr> pages;
        std::map<std::uint64_t, AtlasEntry> entries;
        // Per placed_ object: its first frame in frame_entries (nullptr entries without sprite).
        std::vector<std::uint32_t> first_frame;
        std::vector<const AtlasEntry*> frame_entries;
        float max_above = 0;  // how far a sprite reaches above / below its hot point, in its pixels
        float max_below = 0;
    };
    struct Quad {
        const AtlasEntry* entry;
        float x0, y0, x1, y1;
        float depth;
    };

    void build_level(int level);
    bool index_frames(Level& level, bool all_needed = false);
    bool keep_levels_ = false;  // set_islands: try to keep the atlases (see set_islands)

    SDL_Renderer* renderer_;
    // The object's file (index into files_) and its description, or nullptr.
    std::pair<std::size_t, const assets::AnlageInfo*> lookup(std::uint16_t id) const;

    std::vector<assets::AnlagenFile> files_;
    std::optional<assets::FigurenFile> figuren_;
    std::string error_;
    std::vector<Placed> placed_;
    struct UnitSprite {
        TexturePtr texture;
        float width = 0, height = 0, hot_x = 0, hot_y = 0;
    };
    std::map<std::uint64_t, UnitSprite> unit_sprites_;  // draw_unit's, by figure key and level
    std::vector<Step> steps_;
    std::array<Level, assets::kAnlagenZoomLevels> levels_;
    std::vector<SDL_Vertex> vertices_;
    std::vector<int> indices_;
    std::vector<std::vector<SDL_Vertex>> shadow_vertices_;  // per atlas page
    std::vector<std::vector<int>> shadow_indices_;
    std::vector<Quad> quads_;
    float max_lift_ = 0;  // the highest Placed::lift
    std::optional<std::uint64_t> time_ms_;
    bool shadows_on_ = true;
    bool waterways_on_ = true;
    std::size_t drawn_ = 0;
    std::size_t unknown_ = 0;
    std::size_t units_ = 0;
    std::size_t flags_ = 0;
    std::size_t ownerless_ = 0;
    int level_ = 0;
};

}  // namespace a1503::app
