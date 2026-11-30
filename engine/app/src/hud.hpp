// SPDX-License-Identifier: GPL-3.0-or-later
// The frame of the game's screen, from ToolGfx/Fenster.tex (names from Fenster.inc): the status bar
// at the top (STATUSBAR), the bottom bar (BOTTOM_BAR_TILEABLE), and the side bar at the right
// (SIDE_BAR_TILEABLE) with the world map's frame (WELTKARTE, a parchment with a transparent
// diamond for the map) above a stone panel (MAINUNTERGRUND). Made for 1024x768: other windows
// draw it scaled by the smaller of their width / 1024 and height / 768, the map takes the rest.
#pragma once

#include "draw.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace a1503::app {


class Hud {
public:
    struct Layout {
        float scale = 1;
        SDL_FRect map;         // where the map is drawn
        SDL_FRect status;      // top bar
        SDL_FRect bottom;      // bottom bar
        SDL_FRect side;        // side bar
        SDL_FRect panel;       // the stone panel below the world map
        SDL_FRect map_frame;   // parchment extends over the main map at the left
        std::array<SDL_FPoint, 4> diamond;  // the world map: top, right, bottom, left corner
    };

    // Places on the frame that do something when clicked.
    enum class Button {
        None,
        MapZoomIn,     // "+" and "-" at the world map's top right: the world map's scale
        MapZoomOut,
        ViewZoomIn,    // the magnifier's "+" and "-": the map's zoom
        ViewZoomOut,
        RotateLeft,    // the world map's arrows (turning the view: not yet)
        RotateRight,
        PictureLeft,   // the building panel's arrows: turn its picture
        PictureRight,
        PanelClose,    // the building panel's cross
    };

    explicit Hud(SDL_Renderer* renderer) : renderer_(renderer) {}

    // Loads Fenster.tex: false (and a log line) if it cannot.
    bool load(const std::filesystem::path& game_folder);
    bool loaded() const { return !textures_.empty(); }

    Layout layout(float width, float height) const;
    // Bars and the side bar's stone, under the world map.
    void draw_frame(const Layout& layout) const;
    // The world map's frame, over the map drawn into its diamond.
    void draw_map_frame(const Layout& layout) const;
    // The icon of ware `index` in Texte.dat's order (raw materials, needs, building materials,
    // weapons: WARENICONS_ROHSTOFF, _BEDARF, _BAUMATERIAL, _WAFFEN follow each other).
    bool draw_ware_icon(std::size_t index, SDL_FRect where) const;
    // The build menu's icon of button `button` of the tab whose icon sheet is `sheet` (e.g.
    // THUMBNAILHANDWERK), in state 0 (normal), 1 (highlighted) or 2 (grey); nullptr if none.
    SDL_Texture* build_icon(const std::string& sheet, std::size_t button, int state) const;

    // The building panel (INFOUNTERGRUND, 220x466) on the side bar, and a rectangle given in the
    // panel's own pixels on the screen: the name box, the picture, the cost boxes, ...
    SDL_FRect building_panel(const Layout& layout) const;
    SDL_FRect on_building_panel(const Layout& layout, SDL_FRect in_panel) const;
    void draw_building_panel(const Layout& layout) const;
    // The button at (x, y), if any; the building panel's only while it is open.
    Button button_at(const Layout& layout, float x, float y, bool building_panel_open) const;

    // In INFOUNTERGRUND's pixels (measured on it).
    static constexpr SDL_FRect kNameBox{16, 13, 188, 22};
    static constexpr SDL_FRect kPictureBox{42, 53, 136, 146};
    static constexpr SDL_FRect kCostBoxes[5] = {
        {16, 260, 84, 22}, {120, 260, 84, 22}, {16, 290, 84, 22}, {120, 290, 84, 22}, {16, 320, 188, 22}};  // tools, wood, bricks, marble, gold
    static constexpr SDL_FRect kUpkeepBox{16, 380, 188, 22};

    // A texture by its name in Fenster.inc, with its size; nullptr if missing.
    SDL_Texture* texture(const std::string& name, float* width = nullptr, float* height = nullptr) const;

private:
    struct Entry {
        TexturePtr texture;
        float width = 0;
        float height = 0;
    };
    SDL_Renderer* renderer_;
    std::map<std::string, Entry> textures_;
    std::vector<const Entry*> ware_icons_;
    std::map<std::string, std::vector<std::array<const Entry*, 3>>> build_icons_;
};

}  // namespace a1503::app
