// SPDX-License-Identifier: GPL-3.0-or-later
// The graphics gallery: every .tex file of the installation in a list, the textures of the chosen
// file as a grid of thumbnails, and one texture enlarged.
#pragma once

#include "draw.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>

namespace a1503::app {

class GraphicsGallery {
public:
    GraphicsGallery(SDL_Renderer* renderer, SDL_Window* window, const std::filesystem::path& game_folder);
    ~GraphicsGallery();
    GraphicsGallery(const GraphicsGallery&) = delete;
    GraphicsGallery& operator=(const GraphicsGallery&) = delete;

    // `start_file` (relative to the game folder) opens that file; otherwise the last one stays open.
    void enter(const std::string& start_file = {});
    Screen handle(const SDL_Event& event);
    void draw();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace a1503::app
