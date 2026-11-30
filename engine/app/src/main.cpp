// SPDX-License-Identifier: GPL-3.0-or-later
// a1503: entry point and command line.
#include <SDL3/SDL_main.h>

#include "app.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace {

constexpr const char* kUsage =
    "a1503 " A1503_VERSION " - open-source engine for Anno 1503\n"
    "\n"
    "Usage: a1503 [options]\n"
    "  --data DIR          folder of the Anno 1503 installation (default: searched automatically)\n"
    "  --browse [FILE]     start in the graphics viewer, optionally at FILE (e.g. ToolGfx/Startup.tex)\n"
    "  --island [FILE]     start in the island viewer, optionally at FILE (e.g. Nord/N_064x064_0001_0B.scp)\n"
    "  --scenario [FILE]   start in the scenario viewer, optionally at FILE (e.g. S01_01_01.sze)\n"
    "  --top-down          map viewers seen from above instead of isometric\n"
    "  --no-relief         island viewer without terrain heights\n"
    "  --no-objects        island viewer without trees, bushes and rocks\n"
    "  --zoom Z            island viewer zoom (pixels per field), e.g. 40\n"
    "  --time MS           animations (smoke, flags, rivers) stand still at this moment, e.g. 1500\n"
    "  --city NAME         scenario viewer: select this city and look at it, e.g. Hypatia\n"
    "  --build T,B[,R]     map viewers: open the build menu at tab T, button B, turned R (0..3); T -1: demolish\n"
    "  --load FILE         open a savegame (its scenario, then the player's actions)\n"
    "  --save FILE         the savegame to write (F5, and after each action) and read (F9)\n"
    "  --game              play: game time runs in the scenario (as from Singleplayer; --load too)\n"
    "  --play-seconds N    run N seconds of game time at once, then go on (implies --game)\n"
    "  --turn N            map viewers turned by N quarters (clockwise), 0..3\n"
    "  --click X,Y         click the window at X,Y (points) once loaded; may be given several times\n"
    "  --center X,Y        island viewer centre in fields, e.g. 32,20\n"
    "  --screenshot FILE   draw the first frame, save it as BMP and quit\n"
    "  --benchmark N       draw N frames while scrolling the map (no VSync), print the time, quit\n"
    "  --version           print the version\n"
    "  --help              this text\n"
    "\n"
    "The game folder can also be set with the environment variable A1503_DATA.\n"
    "Keys: Esc back/quit, F12 screenshot; graphics viewer: Left/Right texture, Up/Down file;\n"
    "island viewer: drag/WASD move, wheel zoom, PgUp/PgDn island, Tab isometric/top-down,\n"
    "C build menu (T turns the building, X demolishes), F5 save, F9 load, R relief, [ ] height scale, O objects, H shadows, N city names, B borders, I entrances, Ctrl align to roads, M mining survey, F locate fire, Q/E turn,\n"
    "click a city: its stock.\n";

}  // namespace

int main(int argc, char* argv[]) {
    a1503::app::Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        const bool has_value = i + 1 < argc && std::strncmp(argv[i + 1], "--", 2) != 0;
        if (arg == "--help" || arg == "-h") {
            std::fputs(kUsage, stdout);
            return 0;
        }
        if (arg == "--version") {
            std::puts("a1503 " A1503_VERSION);
            return 0;
        }
        if (arg == "--data" && has_value) {
            options.data_folder = argv[++i];
        } else if (arg == "--browse") {
            options.browse = true;
            if (has_value) options.browse_file = argv[++i];
        } else if (arg == "--island") {
            options.island = true;
            if (has_value) options.island_file = argv[++i];
        } else if (arg == "--scenario") {
            options.scenario = true;
            if (has_value) options.scenario_file = argv[++i];
        } else if (arg == "--top-down") {
            options.top_down = true;
        } else if (arg == "--no-relief") {
            options.no_relief = true;
        } else if (arg == "--no-objects") {
            options.no_objects = true;
        } else if (arg == "--zoom" && has_value) {
            options.zoom = std::strtof(argv[++i], nullptr);
        } else if (arg == "--turn" && has_value) {
            options.turn = std::atoi(argv[++i]);
        } else if (arg == "--load" && has_value) {
            options.load = argv[++i];
        } else if (arg == "--save" && has_value) {
            options.save = argv[++i];
        } else if (arg == "--game") {
            options.game = true;
        } else if (arg == "--play-seconds" && has_value) {
            options.play_seconds = std::atoi(argv[++i]);
            options.game = true;
        } else if (arg == "--build" && has_value) {
            std::array<int, 3> b{0, 0, 0};
            if (std::sscanf(argv[++i], "%d,%d,%d", &b[0], &b[1], &b[2]) < 1) {
                std::fprintf(stderr, "--build needs TAB,BUTTON[,TURN]\n");
                return 2;
            }
            options.build = b;
        } else if (arg == "--city" && has_value) {
            options.city = argv[++i];
        } else if (arg == "--click" && has_value) {
            float x = 0;
            float y = 0;
            if (std::sscanf(argv[++i], "%f,%f", &x, &y) != 2) {
                std::fprintf(stderr, "--click needs X,Y\n");
                return 2;
            }
            options.clicks.emplace_back(x, y);
        } else if (arg == "--time" && has_value) {
            options.time_ms = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--center" && has_value) {
            float x = 0;
            float y = 0;
            if (std::sscanf(argv[++i], "%f,%f", &x, &y) != 2) {
                std::fprintf(stderr, "--center needs X,Y\n");
                return 2;
            }
            options.center = std::make_pair(x, y);
        } else if (arg == "--benchmark" && has_value) {
            options.benchmark = std::atoi(argv[++i]);
        } else if (arg == "--screenshot" && has_value) {
            options.screenshot = argv[++i];
        } else if (arg.starts_with("-psn_")) {
            // macOS adds a process serial number when started from the Finder on old systems.
        } else {
            std::fprintf(stderr, "Unknown or incomplete option: %s\n\n%s", argv[i], kUsage);
            return 2;
        }
    }
    return a1503::app::run(options);
}
