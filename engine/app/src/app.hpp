// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace o1503::app {

struct Options {
    std::optional<std::filesystem::path> data_folder;  // --data
    bool browse = false;                                // --browse: start in the graphics viewer
    std::string browse_file;                            // --browse FILE (relative to the game folder)
    bool island = false;                                // --island: start in the island viewer
    std::string island_file;                            // --island FILE (e.g. Nord/N_064x064_0001_0B.scp)
    bool scenario = false;                              // --scenario: start in the scenario viewer
    std::string scenario_file;                          // --scenario FILE (e.g. S01_01_01.sze)
    bool top_down = false;                              // --top-down: island viewer without isometry
    bool no_relief = false;                             // --no-relief: island viewer without heights
    bool no_objects = false;                            // --no-objects: island viewer without trees etc.
    std::optional<float> zoom;                          // --zoom Z: island viewer zoom
    std::optional<std::uint64_t> time_ms;               // --time MS: animations show this moment
    std::optional<std::string> city;                    // --city NAME: select a city of the scenario
    std::optional<std::array<int, 3>> build;            // --build TAB,BUTTON[,TURN]: open the build menu
    std::optional<std::filesystem::path> load;          // --load FILE: open a savegame
    std::optional<std::filesystem::path> save;          // --save FILE: savegame for F5/F9, kept after each action
    bool game = false;                                  // --game: game time runs (as from Singleplayer)
    std::optional<int> play_seconds;                    // --play-seconds N: run N seconds of game time at once
    int turn = 0;                                       // --turn N: quarter turns of the map view
    std::vector<std::pair<float, float>> clicks;        // --click X,Y (window points), after loading
    std::optional<std::pair<float, float>> center;      // --center X,Y: island viewer centre (fields)
    std::optional<std::filesystem::path> screenshot;    // --screenshot: draw one frame, save it, quit
    int benchmark = 0;                                  // --benchmark N: N frames while scrolling, then quit
};

// Runs the program. Returns the process exit code.
int run(const Options& options);
std::filesystem::path user_data_folder();

}  // namespace o1503::app
