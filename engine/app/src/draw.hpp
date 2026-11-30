// SPDX-License-Identifier: GPL-3.0-or-later
// Small drawing helpers shared by the screens.
#pragma once

#include "o1503/assets/gfx_file.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>

namespace o1503::app {

enum class Screen { Menu, Viewer, Island, Scenario, Game, Quit };

struct TextureDeleter {
    void operator()(SDL_Texture* texture) const { SDL_DestroyTexture(texture); }
};
using TexturePtr = std::unique_ptr<SDL_Texture, TextureDeleter>;

TexturePtr make_texture(SDL_Renderer* renderer, const assets::RgbaImage& image,
                        SDL_ScaleMode scale_mode = SDL_SCALEMODE_NEAREST);

inline constexpr float kGlyph = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;

// The game's fonts (ToolGfx/MainSmall, MainMedium and MainLarge.zei), for draw_text. Without them
// (missing files) draw_text uses SDL's built-in 8x8 font. unload_fonts before the renderer goes.
void load_fonts(SDL_Renderer* renderer, const std::filesystem::path& game_folder);
void unload_fonts();
bool fonts_loaded();

// Text (UTF-8) as large as SDL's 8x8 font `scale` times: capitals about 7 * scale pixels high, their
// top at y. In the game's fonts (the size nearest to that, drawn 1:1 when it is close), else in
// SDL's font with ASCII spellings ("ae" for "ä"). (x, y) in render coordinates.
void draw_text(SDL_Renderer* renderer, float x, float y, float scale, SDL_Color color, const std::string& text);
float text_width(const std::string& text, float scale);
std::string fit_text(std::string text, float width, float scale);
std::string shorten_left(const std::string& text, std::size_t max);

// Text scale for screens drawn in window pixels (not in the menu's 800x600).
float ui_scale(SDL_Window* window);

inline constexpr SDL_Color kWhite{235, 230, 215, 255};
inline constexpr SDL_Color kGold{255, 205, 90, 255};
inline constexpr SDL_Color kGrey{170, 165, 150, 255};
inline constexpr SDL_Color kRed{255, 120, 100, 255};

}  // namespace o1503::app
