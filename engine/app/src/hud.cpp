// SPDX-License-Identifier: GPL-3.0-or-later
#include "hud.hpp"

#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/inc_file.hpp"

#include <algorithm>
#include <cmath>

namespace a1503::app {

namespace {

constexpr float kDesignWidth = 1024;
constexpr float kDesignHeight = 768;
constexpr float kSideWidth = 245;
constexpr float kMapFrameHeight = 248;
constexpr float kMapFrameOverlap = 20;
constexpr float kStatusHeight = 43;
constexpr float kBottomHeight = 35;
// The transparent diamond in WELTKARTE (measured on its pixels): top, right, bottom, left.
constexpr std::array<SDL_FPoint, 4> kDiamond = {{{117.5f, 11}, {244, 75}, {117.5f, 138}, {0, 75}}};

const char* const kNames[] = {"WELTKARTE",     "MAINUNTERGRUND",      "SIDE_BAR_TOP",   "SIDE_BAR_TILEABLE",
                              "STATUSBAR",     "BOTTOM_BAR_END",      "BOTTOM_BAR_TILEABLE", "INFOUNTERGRUND"};

// Buttons in the pixels of WELTKARTE (the golden signs found on it) and of INFOUNTERGRUND.
struct Area {
    Hud::Button button;
    SDL_FRect rect;
};
constexpr Area kMapFrameButtons[] = {
    {Hud::Button::MapZoomIn, {178, 6, 22, 20}},     {Hud::Button::MapZoomOut, {202, 20, 22, 18}},
    {Hud::Button::ViewZoomIn, {14, 134, 24, 20}},   {Hud::Button::ViewZoomOut, {44, 154, 24, 18}},
    {Hud::Button::RotateLeft, {186, 140, 18, 30}},  {Hud::Button::RotateRight, {206, 140, 18, 30}},
};
constexpr Area kPanelButtons[] = {
    {Hud::Button::PictureLeft, {8, 146, 22, 32}},
    {Hud::Button::PictureRight, {190, 146, 22, 32}},
    {Hud::Button::PanelClose, {180, 424, 28, 28}},
};

bool inside(SDL_FRect r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
// Ware icons: the named texture and the ones after it, as many as Texte.dat names wares of the group.
const std::pair<const char*, int> kWareIcons[] = {
    {"WARENICONS_ROHSTOFF", 21}, {"WARENICONS_BEDARF", 14}, {"WARENICONS_BAUMATERIAL", 4}, {"WARENICONS_WAFFEN", 8}};

// The build menu's icon sheets (Data/Fenster.dat: 50x50, "Segments: 3, n": n rows of three
// states - normal, highlighted, grey - one after another in Fenster.tex). Some rows are blank
// bricks (seen on the icons); the others belong to the tab's buttons in order (checked by eye on
// all 147: farms, workshops, mines, ...). The farms' 32nd (a fountain) and the military's 11th (a
// cannon on a mound) have no button.
struct Sheet {
    const char* name;
    int rows;
    std::vector<int> unused;
};
const Sheet kBuildSheets[] = {
    {"THUMBNAILDIVERSES", 29, {}},
    {"THUMBNAILWEG", 12, {2, 3, 7, 9, 10, 11}},
    {"THUMBNAILLANDWIRTSCHAFT", 32, {31}},
    {"THUMBNAILHANDWERK", 26, {1, 2, 3, 10, 11, 15, 19, 23}},
    {"THUMBNAILSEEFAHRT", 10, {3, 6, 7}},
    {"THUMBNAILBERGBAU", 18, {3, 7, 10, 11, 14, 15}},
    {"THUMBNAILMILITAR", 20, {3, 10, 11, 19}},
};

}  // namespace

bool Hud::load(const std::filesystem::path& game_folder) {
    textures_.clear();
    ware_icons_.clear();
    const auto add_texture = [&](const assets::GfxFile& gfx, const std::string& key, std::size_t index) -> const Entry* {
        if (index >= gfx.textures().size()) return nullptr;
        const auto image = gfx.decode_rgba(index);
        Entry entry;
        entry.texture = make_texture(renderer_, image, SDL_SCALEMODE_LINEAR);
        entry.width = static_cast<float>(image.width);
        entry.height = static_cast<float>(image.height);
        if (!entry.texture) return nullptr;
        return &(textures_[key] = std::move(entry));
    };
    try {
        const auto gfx = assets::GfxFile::load(game_folder / "ToolGfx" / "Fenster.tex");
        const auto inc = assets::load_inc(game_folder / "ToolGfx" / "Fenster.inc");
        // Index of a texture by its id.
        std::map<std::uint32_t, std::size_t> by_id;
        for (std::size_t i = 0; i < gfx.textures().size(); ++i) by_id[gfx.textures()[i].id] = i;
        std::map<std::string, std::size_t> by_name;
        for (const auto& entry : inc) {
            if (const auto it = by_id.find(entry.texture_id); it != by_id.end()) by_name.try_emplace(entry.name, it->second);
        }
        const auto add = [&](const std::string& key, std::size_t index) { return add_texture(gfx, key, index); };
        for (const char* name : kNames) {
            if (const auto it = by_name.find(name); it != by_name.end()) add(name, it->second);
        }
        // The side panel's pieces (optional), several pictures as NAME#k: MAINTAB the four tabs
        // (build, player, info, options) grey then coloured; VIEWBAUTAB the build menu's eight
        // categories, each grey then coloured; NO_KLICK the "?" of a building not to be had yet.
        for (const auto& [name, count] : {std::pair<const char*, int>{"MAINTAB", 8}, {"VIEWBAUTAB", 16}, {"NO_KLICK", 2}}) {
            const auto it = by_name.find(name);
            for (int k = 0; it != by_name.end() && k < count; ++k) add(std::string(name) + "#" + std::to_string(k), it->second + static_cast<std::size_t>(k));
        }
        for (const char* name : {"PLANKEGROSS", "VIEWINFOPIONIERMAIN_BK", "SPIELER_BILANZ_BK", "OPTION_BACKGROUND", "VIEWINFOSCHIFFMAIN_BK"}) {
            if (const auto it = by_name.find(name); it != by_name.end()) add(name, it->second);
        }
        // The build menu's icons (optional): the tab's icon is the first of its sheet, then each
        // button's three states.
        for (const auto& sheet : kBuildSheets) {
            const auto it = by_name.find(sheet.name);
            if (it == by_name.end()) continue;
            add(sheet.name, it->second);
            auto& icons = build_icons_[sheet.name];
            for (int row = 0; row < sheet.rows; ++row) {
                if (std::find(sheet.unused.begin(), sheet.unused.end(), row) != sheet.unused.end()) continue;
                std::array<const Entry*, 3> states{};
                for (int k = 0; k < 3; ++k) {
                    const auto index = it->second + static_cast<std::size_t>(row * 3 + k);
                    states[static_cast<std::size_t>(k)] = add(std::string(sheet.name) + "#" + std::to_string(row * 3 + k), index);
                }
                icons.push_back(states);
            }
        }
        for (const auto& [name, count] : kWareIcons) {
            const auto it = by_name.find(name);
            for (int k = 0; k < count; ++k) {
                const Entry* icon = it == by_name.end() ? nullptr : add(std::string(name) + "#" + std::to_string(k), it->second + static_cast<std::size_t>(k));
                ware_icons_.push_back(icon);
            }
        }
    } catch (const std::exception& error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "game screen frame (Fenster.tex): %s", error.what());
        textures_.clear();
        ware_icons_.clear();
        build_icons_.clear();
        return false;
    }
    for (const char* name : kNames) {
        if (!textures_.count(name)) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Fenster.tex has no %s", name);
            textures_.clear();
            ware_icons_.clear();
            build_icons_.clear();
            return false;
        }
    }
    // The base sheet is empty in some installations. Use the available sheet and its own index.
    const auto status_folder = game_folder / "ToolGfx";
    for (const std::string stem : {"statusbaraddon", "statusbar", "statusbaraddon8", "statusbar8"}) {
        try {
            const auto names = assets::load_inc(status_folder / (stem + ".inc"));
            if (names.empty()) continue;
            const auto gfx = assets::GfxFile::load(status_folder / (stem + ".tex"));
            for (const char* key : {"STATUSBAR_GELDSYMBOL", "STATUSBAR_EINWOHNER"}) {
                if (textures_.contains(key)) continue;
                const auto entry = std::ranges::find_if(names, [&](const auto& name) { return name.name == key; });
                if (entry == names.end()) continue;
                const auto& textures = gfx.textures();
                const auto texture = std::ranges::find_if(textures, [&](const auto& image) { return image.id == entry->texture_id; });
                if (texture != textures.end()) add_texture(gfx, key, static_cast<std::size_t>(texture - textures.begin()));
            }
            if (textures_.contains("STATUSBAR_GELDSYMBOL") && textures_.contains("STATUSBAR_EINWOHNER")) break;
        } catch (const std::exception& error) {
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION, "status bar icons: %s", error.what());
        }
    }
    SDL_Log("Game screen frame: %zu textures", textures_.size());
    return true;
}

SDL_Texture* Hud::texture(const std::string& name, float* width, float* height) const {
    const auto it = textures_.find(name);
    if (it == textures_.end()) return nullptr;
    if (width) *width = it->second.width;
    if (height) *height = it->second.height;
    return it->second.texture.get();
}

Hud::Layout Hud::layout(float width, float height) const {
    Layout l;
    // As large as the window allows, like the game at 1024x768 (not below half).
    l.scale = std::max(0.5f, std::min(width / kDesignWidth, height / kDesignHeight));
    const float s = l.scale;
    const float side_x = width - kSideWidth * s;
    l.side = SDL_FRect{side_x, 0, kSideWidth * s, height};
    l.status = SDL_FRect{0, 0, side_x, kStatusHeight * s};
    l.bottom = SDL_FRect{0, height - kBottomHeight * s, side_x, kBottomHeight * s};
    l.map = SDL_FRect{0, l.status.h, side_x, height - l.status.h - l.bottom.h};
    l.panel = SDL_FRect{side_x, kMapFrameHeight * s, kSideWidth * s, height - kMapFrameHeight * s};
    l.map_frame = SDL_FRect{side_x - kMapFrameOverlap * s, 0, (kSideWidth + kMapFrameOverlap) * s, kMapFrameHeight * s};
    for (std::size_t i = 0; i < 4; ++i) {
        l.diamond[i] = SDL_FPoint{l.map_frame.x + kDiamond[i].x * l.map_frame.w / kSideWidth, kDiamond[i].y * s};
    }
    return l;
}

void Hud::draw_frame(const Layout& l) const {
    const float s = l.scale;
    const auto tile = [&](const char* name, SDL_FRect area, bool across) {
        float w = 0;
        float h = 0;
        SDL_Texture* t = texture(name, &w, &h);
        if (!t) return;
        SDL_SetRenderClipRect(renderer_, nullptr);
        // Repeat the picture along the area, cut at its end.
        const float step = (across ? w : h) * s;
        const float length = across ? area.w : area.h;
        for (float at = 0; at < length; at += step) {
            const float part = std::min(step, length - at) / s;
            const SDL_FRect src{0, 0, across ? part : w, across ? h : part};
            const SDL_FRect dst{across ? area.x + at : area.x, across ? area.y : area.y + at, src.w * s, src.h * s};
            SDL_RenderTexture(renderer_, t, &src, &dst);
        }
    };
    tile("SIDE_BAR_TILEABLE", l.side, false);
    tile("STATUSBAR", l.status, true);
    tile("BOTTOM_BAR_TILEABLE", l.bottom, true);
    float w = 0;
    float h = 0;
    if (SDL_Texture* panel = texture("MAINUNTERGRUND", &w, &h)) {
        const SDL_FRect dst{l.panel.x, l.panel.y, w * s, h * s};
        SDL_RenderTexture(renderer_, panel, nullptr, &dst);
    }
    // Under the world map's parchment: the dark of the sea where the map does not reach.
    const SDL_FColor sea{0.08f, 0.16f, 0.27f, 1};
    SDL_Vertex v[4];
    for (int i = 0; i < 4; ++i) v[i] = SDL_Vertex{l.diamond[static_cast<std::size_t>(i)], sea, {0, 0}};
    const int quad[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer_, nullptr, v, 4, quad, 6);
}

void Hud::draw_map_frame(const Layout& l) const {
    if (SDL_Texture* frame = texture("WELTKARTE")) {
        const auto& r = l.map_frame;
        const float seam = l.side.x;
        const SDL_FColor white{1, 1, 1, 1};
        const auto vertex = [&](float x, float y) {
            return SDL_Vertex{{x, y}, white, {(x - r.x) / r.w, y / r.h}};
        };
        const int quad[] = {0, 1, 2, 0, 2, 3};
        const SDL_Vertex panel[] = {vertex(seam, 0), vertex(r.x + r.w, 0),
                                    vertex(r.x + r.w, r.h), vertex(seam, r.h)};
        SDL_RenderGeometry(renderer_, frame, panel, 4, quad, 6);
        // Only the parchment around the left point overlaps the main view.
        const SDL_Vertex tip[] = {vertex(r.x, 63 * l.scale), vertex(seam, 53 * l.scale),
                                  vertex(seam, 99 * l.scale), vertex(r.x, 89 * l.scale)};
        SDL_RenderGeometry(renderer_, frame, tip, 4, quad, 6);
    }
}

SDL_FRect Hud::building_panel(const Layout& l) const {
    return SDL_FRect{l.panel.x + 12 * l.scale, l.panel.y + 63 * l.scale, 220 * l.scale, 466 * l.scale};
}

SDL_FRect Hud::on_building_panel(const Layout& l, SDL_FRect r) const {
    const SDL_FRect p = building_panel(l);
    return SDL_FRect{p.x + r.x * l.scale, p.y + r.y * l.scale, r.w * l.scale, r.h * l.scale};
}

void Hud::draw_building_panel(const Layout& l) const {
    if (SDL_Texture* t = texture("INFOUNTERGRUND")) {
        const SDL_FRect dst = building_panel(l);
        SDL_RenderTexture(renderer_, t, nullptr, &dst);
    }
}

Hud::Button Hud::button_at(const Layout& l, float x, float y, bool building_panel_open) const {
    const float fx = (x - l.map_frame.x) * kSideWidth / l.map_frame.w;
    const float fy = y / l.scale;
    for (const auto& a : kMapFrameButtons) {
        if (inside(a.rect, fx, fy)) return a.button;
    }
    if (building_panel_open) {
        const SDL_FRect p = building_panel(l);
        for (const auto& a : kPanelButtons) {
            if (inside(a.rect, (x - p.x) / l.scale, (y - p.y) / l.scale)) return a.button;
        }
    }
    return Button::None;
}

SDL_Texture* Hud::build_icon(const std::string& sheet, std::size_t button, int state) const {
    const auto it = build_icons_.find(sheet);
    if (it == build_icons_.end() || button >= it->second.size()) return nullptr;
    const Entry* entry = it->second[button][static_cast<std::size_t>(std::clamp(state, 0, 2))];
    return entry ? entry->texture.get() : nullptr;
}

bool Hud::draw_ware_icon(std::size_t index, SDL_FRect where) const {
    if (index >= ware_icons_.size() || !ware_icons_[index]) return false;
    return SDL_RenderTexture(renderer_, ware_icons_[index]->texture.get(), nullptr, &where);
}

}  // namespace a1503::app
