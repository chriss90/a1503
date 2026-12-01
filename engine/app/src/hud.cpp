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
constexpr float kMapFrameHeight = 181;
constexpr float kBottomHeight = 35;
// The opening in WELTKARTE continues into a separate sprite left of the sidebar.
constexpr std::array<SDL_FPoint, 4> kDiamond = {{{117.5f, 11}, {244, 75}, {117.5f, 138}, {-24, 67}}};

const char* const kOptionalFrame[] = {"WELTKARTE", "SIDE_BAR_TILEABLE", "BOTTOM_BAR_TILEABLE", "BOTTOM_BAR_END",
                                     "VIEWINFOPIONIERMAIN_BK", "OPTION_BK_SAVELIST", "PLANKEGROSS",
                                     "OPTION_EINGABEPLANKE", "LISTENUNTERGRUND", "OPTION_BACKGROUND", "OPTION_BACKGROUND_LIST"};

// Screen-space hit regions in the map frame and building panel.
struct Area {
    Hud::Button button;
    SDL_FRect rect;
    int icon = -1;
};
constexpr Area kMapFrameButtons[] = {
    {Hud::Button::MapZoomOut, {202, 19, 21, 20}, 2}, {Hud::Button::MapZoomIn, {178, 6, 21, 20}, 0},
    {Hud::Button::ViewZoomOut, {43, 149, 23, 23}, 6}, {Hud::Button::ViewZoomIn, {14, 134, 23, 23}, 4},
    {Hud::Button::RotateLeft, {184, 137, 19, 31}, 8}, {Hud::Button::RotateRight, {206, 137, 19, 31}, 10},
};
constexpr Area kPanelButtons[] = {
    {Hud::Button::PictureLeft, {8, 146, 22, 32}},
    {Hud::Button::PictureRight, {190, 146, 22, 32}},
    {Hud::Button::PanelClose, {180, 424, 28, 28}},
};

SDL_FRect map_control_rect(const Hud::Layout& l, const Area& a) {
    const float sx = l.map_frame.w / kSideWidth;
    return {l.map_frame.x + a.rect.x * sx, a.rect.y * l.scale, a.rect.w * sx, a.rect.h * l.scale};
}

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
    {"THUMBNAILZIERDE", 21, {}},
};

}  // namespace

bool Hud::load(const std::filesystem::path& game_folder) {
    textures_.clear();
    ware_icons_.clear();
    build_icons_.clear();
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
        if (const auto it = by_name.find("INFOUNTERGRUND"); it != by_name.end()) add(it->first, it->second);
        for (const char* name : kOptionalFrame) {
            if (const auto it = by_name.find(name); it != by_name.end()) add(name, it->second);
        }

        if (const auto map = by_name.find("WELTKARTE"); map != by_name.end()) {
            // The archive stores the rolled edge as a separate narrow sprite after the map bed.
            const auto tip = map->second + 1;
            if (tip < gfx.textures().size() && gfx.textures()[tip].header.width == 34) add("WELTKARTE#tip", tip);
        }

        for (const char* key : {"OPTION_LADEN", "OPTION_SPEICHERN", "OPTION_EXIT", "OPTION_LOESCHEN", "OPTION_BILANZ",
                                "OPTION_GAMESETTINGS", "OPTION_HELPPLAYER", "ADDON_SPIELERSTATISTIK",
                                "SLIDER_KNUPPEL"}) {
            if (const auto it = by_name.find(key); it != by_name.end()) {
                add(key, it->second);
                add(std::string(key) + "#hover", it->second + 1);
            }
        }

        // Local icon sheets supply the pictograms and their active states.
        for (const auto& [name, count] : {std::pair<const char*, int>{"MAINTAB", 8}, {"KARTEPLUS", 12}, {"KARTE_NORDUNG", 4}, {"VIEWBAUTAB", 16},
                                         {"ABRISSICON", 2}, {"NO_KLICK", 2}, {"OPTION_TABS", 10}, {"OPTION_SCROLLER", 4},
                                         {"OPTION_MUSIKICONS", 2}, {"OPTION_HACKERL", 2}, {"OPTION_SLIDER", 5}, {"DIPLISTE_UNTERGRUND", 2}}) {
            const auto it = by_name.find(name);
            for (int k = 0; it != by_name.end() && k < count; ++k) add(std::string(name) + "#" + std::to_string(k), it->second + static_cast<std::size_t>(k));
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
    if (!textures_.contains("INFOUNTERGRUND")) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Fenster.tex has no INFOUNTERGRUND");
        textures_.clear();
        ware_icons_.clear();
        build_icons_.clear();
        return false;
    }
    // The local add-on sheet holds dedicated icons for these counters.
    const auto folder = game_folder / "ToolGfx";
    for (const char* stem : {"statusbaraddon", "statusbaraddon8", "statusbar", "statusbar8"}) {
        try {
            const auto names = assets::load_inc(folder / (std::string(stem) + ".inc"));
            if (names.empty()) continue;
            const auto sheet = assets::GfxFile::load(folder / (std::string(stem) + ".tex"));
            for (const auto& entry : names) {
                if (entry.name == "STATUSBAR_ICON") {
                    for (const auto& [key, frame] : {std::pair<const char*, unsigned>{"STATUSBAR_FIRE", 0},
                                                     {"STATUSBAR_ILLNESS", 10}, {"STATUSBAR_ORE", 22}}) {
                        if (textures_.contains(key)) continue;
                        const auto& refs = sheet.textures();
                        const auto it = std::ranges::find(refs, entry.texture_id + frame, &assets::TextureRef::id);
                        if (it != refs.end()) add_texture(sheet, key, static_cast<std::size_t>(it - refs.begin()));
                    }
                    continue;
                }
                int count = 1;
                if (entry.name == "STATUSBAR_BAUMAT") count = 4;
                else if (entry.name == "STATUSBAR_ROSHTOFFE") count = 12;
                else if (entry.name != "STATUSBAR_GELDSYMBOL" && entry.name != "STATUSBAR_EINWOHNER" &&
                         entry.name != "STATUSBAR_FRAGEZEICHEN" && entry.name != "STATUSBAR_BALKEN" &&
                         entry.name != "FUELLER03") continue;
                for (int i = 0; i < count; ++i) {
                    const std::string key = count > 1 ? entry.name + "#" + std::to_string(i) : entry.name;
                    if (textures_.contains(key)) continue;
                    const auto id = entry.texture_id + static_cast<std::uint32_t>(i);
                    const auto& refs = sheet.textures();
                    const auto it = std::ranges::find(refs, id, &assets::TextureRef::id);
                    if (it != refs.end()) add_texture(sheet, key, static_cast<std::size_t>(it - refs.begin()));
                }
            }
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

Hud::Layout Hud::layout(float width, float height, float pixel_density) const {
    Layout l;
    // Keep the frame at its normal size in large windows, accounting for HiDPI.
    l.scale = std::clamp(std::min(width / kDesignWidth, height / kDesignHeight), 0.5f, std::max(0.5f, pixel_density));
    const float s = l.scale;
    const float side_x = width - kSideWidth * s;
    l.side = SDL_FRect{side_x, 0, kSideWidth * s, height};
    l.bottom = SDL_FRect{0, height - kBottomHeight * s, side_x, kBottomHeight * s};
    l.map = SDL_FRect{0, 0, side_x, l.bottom.y};
    l.panel = SDL_FRect{side_x, kMapFrameHeight * s, kSideWidth * s, height - kMapFrameHeight * s};
    l.map_frame = SDL_FRect{side_x, 0, kSideWidth * s, kMapFrameHeight * s};
    for (std::size_t i = 0; i < 4; ++i) {
        l.diamond[i] = SDL_FPoint{l.map_frame.x + kDiamond[i].x * l.map_frame.w / kSideWidth, kDiamond[i].y * s};
    }
    return l;
}

void Hud::draw_frame(const Layout& l) const {
    const auto surface = [&](const SDL_FRect& area, SDL_Color colour, const char* key) {
        SDL_SetRenderDrawColor(renderer_, colour.r, colour.g, colour.b, 255);
        SDL_RenderFillRect(renderer_, &area);
        if (SDL_Texture* material = texture(key)) {
            SDL_RenderTextureTiled(renderer_, material, nullptr, l.scale, &area);
        }
    };
    surface(l.side, {113, 109, 94, 255}, "SIDE_BAR_TILEABLE");
    surface(l.bottom, {131, 129, 117, 255}, "BOTTOM_BAR_TILEABLE");
    float w = 0, h = 0;
    if (SDL_Texture* filler = texture("FUELLER03", &w, &h)) {
        const float spare = l.side.h - 773*l.scale;
        if (spare > 0) {
            const float visible = std::min(h, spare / l.scale);
            const SDL_FRect src{0, 0, w, visible};
            const SDL_FRect dst{l.side.x, l.side.h - visible*l.scale, l.side.w, visible*l.scale};
            SDL_RenderTexture(renderer_, filler, &src, &dst);
        }
    }
    if (SDL_Texture* cap = texture("BOTTOM_BAR_END")) {
        const SDL_FRect edge{l.bottom.x + l.bottom.w - 2*l.scale, l.bottom.y, 2*l.scale, l.bottom.h};
        SDL_RenderTexture(renderer_, cap, nullptr, &edge);
    }

    const auto& d = l.diamond;
    const SDL_FColor parchment{0.65f, 0.57f, 0.40f, 1};
    const SDL_Vertex fill[]{{d[0], parchment, {}}, {d[1], parchment, {}}, {d[2], parchment, {}}, {d[3], parchment, {}}};
    constexpr int quad[]{0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer_, nullptr, fill, 4, quad, 6);
    if (SDL_Texture* compass = texture("KARTE_NORDUNG#0")) {
        // Keep the compass inside the same diamond as the map.
        const SDL_FColor white{1, 1, 1, 1};
        const SDL_Vertex plate[]{{d[0], white, {0.496f, 0.015f}}, {d[1], white, {0.98f, 0.49f}},
                                 {d[2], white, {0.496f, 0.975f}}, {d[3], white, {0.025f, 0.51f}}};
        SDL_RenderGeometry(renderer_, compass, plate, 4, quad, 6);
    }
}

void Hud::draw_map_frame(const Layout& l, SDL_FPoint pointer) const {
    const float s = l.scale;
    SDL_Texture* frame = texture("WELTKARTE");
    if (frame) {
        const SDL_FRect top{0, 0, kSideWidth, kMapFrameHeight};
        SDL_RenderTexture(renderer_, frame, &top, &l.map_frame);
        float w = 0, h = 0;
        if (SDL_Texture* tip = texture("WELTKARTE#tip", &w, &h)) {
            const SDL_FRect dst{l.side.x - w*s, 49*s, w*s, h*s};
            SDL_RenderTexture(renderer_, tip, nullptr, &dst);
        }
    } else {
        const std::array<SDL_FPoint, 5> outline{l.diamond[0], l.diamond[1], l.diamond[2], l.diamond[3], l.diamond[0]};
        SDL_SetRenderDrawColor(renderer_, 192, 155, 94, 255);
        SDL_RenderLines(renderer_, outline.data(), static_cast<int>(outline.size()));
    }
    for (const auto& a : kMapFrameButtons) {
        const auto r = map_control_rect(l, a);
        const bool hovered = SDL_PointInRectFloat(&pointer, &r);
        if (frame && !hovered) continue;  // the normal-state controls are part of WELTKARTE
        if (draw_icon("KARTEPLUS#" + std::to_string(a.icon + (hovered ? 1 : 0)), r)) continue;
        const char* label = "-";
        switch (a.button) {
        case Button::MapZoomIn: case Button::ViewZoomIn: label = "+"; break;
        case Button::RotateLeft: label = "<"; break;
        case Button::RotateRight: label = ">"; break;
        default: break;
        }
        draw_text(renderer_, r.x + (r.w - text_width(label, s)) / 2, r.y + (r.h - kGlyph*s) / 2,
                  s, SDL_Color{235, 222, 181, 255}, label);
    }
}

void Hud::draw_panel_background(const Layout& l, const char* key, float offset) const {
    float w = 0, h = 0;
    SDL_Texture* material = texture(key, &w, &h);
    if (!material) return;
    const float s = l.scale;
    const float top = l.panel.y + 63*s + offset*l.scale;
    const float visible = std::min(h, (l.side.h - top) / s);
    if (visible <= 0) return;
    const SDL_FRect src{0, 0, w, visible};
    const SDL_FRect dst{l.panel.x, top, l.panel.w, visible*s};
    SDL_RenderTexture(renderer_, material, &src, &dst);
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
    for (const auto& a : kMapFrameButtons) {
        if (inside(map_control_rect(l, a), x, y)) return a.button;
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

bool Hud::draw_icon(const std::string& name, SDL_FRect where) const {
    float w = 0, h = 0;
    SDL_Texture* icon = texture(name, &w, &h);
    if (!icon || w <= 0 || h <= 0) return false;
    const float scale = std::min(where.w / w, where.h / h);
    const SDL_FRect fitted{where.x + (where.w - w * scale) / 2, where.y + (where.h - h * scale) / 2,
                           w * scale, h * scale};
    return SDL_RenderTexture(renderer_, icon, nullptr, &fitted);
}

bool Hud::draw_ware_icon(std::size_t index, SDL_FRect where) const {
    if (index >= ware_icons_.size() || !ware_icons_[index]) return false;
    return SDL_RenderTexture(renderer_, ware_icons_[index]->texture.get(), nullptr, &where);
}

}  // namespace a1503::app
