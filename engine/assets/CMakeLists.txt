# SPDX-License-Identifier: GPL-3.0-or-later
# o1503_assets: reads the original's files. No SDL, no rendering: usable by the game, tools and tests.
add_library(o1503_assets STATIC
    src/chunk_file.cpp
    src/gfx_file.cpp
    src/inc_file.cpp
    src/text_file.cpp
    src/island_file.cpp
    src/terrain.cpp
    src/anlagen_file.cpp
    src/scenario_file.cpp
    src/figuren_file.cpp
    src/font_file.cpp
    src/bgruppen_file.cpp
    src/construction.cpp
    src/game.cpp
    src/economy.cpp
    src/ships.cpp)
target_include_directories(o1503_assets PUBLIC include)
o1503_warnings(o1503_assets)
