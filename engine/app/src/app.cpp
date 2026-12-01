// SPDX-License-Identifier: GPL-3.0-or-later
// a1503's first milestone: finds the game data, opens a window, shows the original main menu
// background with the menu texts of the installation, and a gallery of every texture of the game.
#include "app.hpp"

#include "draw.hpp"
#include "gallery.hpp"
#include "game_folder.hpp"
#include "map_view.hpp"
#include "a1503/assets/gfx_file.hpp"
#include "a1503/assets/text_file.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace a1503::app {

namespace fs = std::filesystem;
using assets::GfxFile;

fs::path user_data_folder() {
    char* pref = SDL_GetPrefPath(nullptr, "a1503");
    if (!pref) return {};
    fs::path path = pref;
    SDL_free(pref);
    if (path.filename().empty()) path = path.parent_path();
    return path;
}

namespace {

// ---------------------------------------------------------------- user data folder and log

std::FILE* g_log = nullptr;

void log_output(void*, int, SDL_LogPriority priority, const char* message) {
    const char* level = priority >= SDL_LOG_PRIORITY_ERROR ? "ERROR: " : priority >= SDL_LOG_PRIORITY_WARN ? "WARN: " : "";
    std::fprintf(stderr, "%s%s\n", level, message);
    if (g_log) {
        std::fprintf(g_log, "%s%s\n", level, message);
        std::fflush(g_log);
    }
}

void open_log(const fs::path& folder) {
    if (folder.empty()) return;
    std::error_code ec;
    const auto log = folder / "a1503.log";
    if (fs::exists(log, ec)) fs::rename(log, folder / "a1503.previous.log", ec);
    g_log = std::fopen(log.string().c_str(), "w");
    SDL_SetLogOutputFunction(log_output, nullptr);
}

std::optional<fs::path> read_saved_folder(const fs::path& user_folder) {
    std::ifstream in(user_folder / "data_folder.txt");
    std::string line;
    if (in && std::getline(in, line) && !line.empty()) return fs::path(line);
    return std::nullopt;
}

void save_folder(const fs::path& user_folder, const fs::path& game_folder) {
    if (user_folder.empty()) return;
    std::ofstream(user_folder / "data_folder.txt") << game_folder.string() << '\n';
}

// Asks for the game folder with the system's folder dialog. Blocks until the player chose.
std::optional<fs::path> ask_for_folder() {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "a1503",
        "a1503 needs the files of your own Anno 1503 (for example the Ubisoft "
        "\"Anno 1503 History Edition\").\n\nPlease choose the game's folder: the one with "
        "Anno1503.exe and the subfolder ToolGfx.",
        nullptr);
    struct State {
        std::atomic<bool> done{false};
        std::optional<fs::path> folder;
    } state;
    SDL_ShowOpenFolderDialog(
        [](void* userdata, const char* const* files, int) {
            auto* s = static_cast<State*>(userdata);
            if (files && files[0]) s->folder = fs::path(files[0]);
            s->done = true;
        },
        &state, nullptr, nullptr, false);
    // Wait for the dialog's answer. Quit events are ignored here: the callback must not outlive
    // `state`, and the dialog itself offers Cancel.
    while (!state.done) {
        SDL_Event event;
        SDL_WaitEventTimeout(&event, 50);
    }
    return state.folder;
}

bool save_screenshot(SDL_Renderer* renderer, const fs::path& file) {
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    if (!surface) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "screenshot: %s", SDL_GetError());
        return false;
    }
    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
    const bool ok = SDL_SaveBMP(surface, file.string().c_str());
    SDL_DestroySurface(surface);
    if (ok) {
        SDL_Log("Screenshot saved: %s", file.string().c_str());
    } else {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "screenshot %s: %s", file.string().c_str(), SDL_GetError());
    }
    return ok;
}

// ---------------------------------------------------------------- main menu

class MainMenu {
public:
    static constexpr int kWidth = 800;
    static constexpr int kHeight = 600;

    MainMenu(SDL_Renderer* renderer, const fs::path& game_folder, const assets::TextFile& texts)
        : renderer_(renderer), game_folder_(game_folder) {
        try {
            const auto startup = GfxFile::load(game_folder / "ToolGfx" / "Startup.tex");
            if (const auto index = startup.find_by_size(kWidth, kHeight)) {
                background_ = make_texture(renderer, startup.decode_rgba(*index));
            }
        } catch (const std::exception& error) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "main menu background: %s", error.what());
        }
        // [STARTUP:SPLASH]: "Profile: %s", Singleplayer, Multiplayer, Credits, Options, Quit
        const char* section = "STARTUP:SPLASH";
        items_ = {
            {texts.line(section, 1, "Singleplayer"), Action::Game},
            {texts.line(section, 2, "Multiplayer"), Action::NotYet},
            {texts.line(section, 3, "Credits"), Action::NotYet},
            {texts.line(section, 4, "Options"), Action::NotYet},
            {"Island viewer", Action::Island},
            {"Scenario viewer", Action::Scenario},
            {"Graphics gallery", Action::Viewer},
            {texts.line(section, 5, "Quit"), Action::Quit},
        };
        status_ = "Data: " + shorten_left(game_folder_.string(), 54);
    }

    void enter() {
        SDL_SetRenderLogicalPresentation(renderer_, kWidth, kHeight, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }

    Screen handle(const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            if (const auto hit = item_at(event.motion.x, event.motion.y)) selected_ = *hit;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event.button.button == SDL_BUTTON_LEFT) {
                if (const auto hit = item_at(event.button.x, event.button.y)) {
                    selected_ = *hit;
                    return activate();
                }
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            switch (event.key.key) {
            case SDLK_ESCAPE: return Screen::Quit;
            case SDLK_UP: selected_ = (selected_ + items_.size() - 1) % items_.size(); break;
            case SDLK_DOWN: selected_ = (selected_ + 1) % items_.size(); break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE: return activate();
            default: break;
            }
            break;
        default: break;
        }
        return Screen::Menu;
    }

    void draw() {
        SDL_SetRenderDrawColor(renderer_, 20, 18, 16, 255);
        SDL_RenderClear(renderer_);
        if (background_) SDL_RenderTexture(renderer_, background_.get(), nullptr, nullptr);

        for (std::size_t i = 0; i < items_.size(); ++i) {
            const auto rect = item_rect(i);
            const auto& label = items_[i].label;
            const float x = rect.x + (rect.w - text_width(label, kItemScale)) / 2;
            draw_text(renderer_, x, rect.y + (rect.h - kGlyph * kItemScale) / 2, kItemScale,
                      i == selected_ ? kGold : kWhite, label);
        }

        // The lower box: version, data folder and messages.
        draw_text(renderer_, kInfoBox.x, kInfoBox.y, 2, kGold, "a1503 " A1503_VERSION);
        draw_text(renderer_, kInfoBox.x, kInfoBox.y + 28, 1, kGrey, "Open-source engine for Anno 1503 - milestone 33: houses and the rest of the build menu");
        draw_text(renderer_, kInfoBox.x, kInfoBox.y + 44, 1, kGrey, status_);
        if (!message_.empty()) draw_text(renderer_, kInfoBox.x, kInfoBox.y + 68, 1, kRed, message_);
        draw_text(renderer_, kInfoBox.x, kInfoBox.y + 88, 1, kGrey, "Up/Down + Enter or mouse, Esc quits, F12 screenshot");
    }

private:
    enum class Action { NotYet, Viewer, Island, Scenario, Game, Quit };
    struct Item {
        std::string label;
        Action action;
    };

    static constexpr float kItemScale = 2;
    // The two dark panels of the original's background (800x600 coordinates).
    static constexpr SDL_FRect kMenuBox{392, 118, 264, 198};
    static constexpr SDL_FRect kInfoBox{150, 446, 500, 104};

    SDL_FRect item_rect(std::size_t i) const {
        const float height = kMenuBox.h / static_cast<float>(items_.size());
        return SDL_FRect{kMenuBox.x, kMenuBox.y + height * static_cast<float>(i), kMenuBox.w, height};
    }

    std::optional<std::size_t> item_at(float x, float y) const {
        for (std::size_t i = 0; i < items_.size(); ++i) {
            const auto rect = item_rect(i);
            if (x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h) return i;
        }
        return std::nullopt;
    }

    Screen activate() {
        const auto& item = items_[selected_];
        switch (item.action) {
        case Action::Viewer: return Screen::Viewer;
        case Action::Island: return Screen::Island;
        case Action::Scenario: return Screen::Scenario;
        case Action::Game: return Screen::Game;
        case Action::Quit: return Screen::Quit;
        case Action::NotYet: message_ = item.label + ": not implemented yet in a1503"; break;
        }
        return Screen::Menu;
    }

    SDL_Renderer* renderer_;
    fs::path game_folder_;
    TexturePtr background_;
    std::vector<Item> items_;
    std::size_t selected_ = 0;
    std::string status_;
    std::string message_;
};

fs::path screenshot_path(const fs::path& user_folder) {
    const std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
    return user_folder / "screenshots" / ("a1503-" + std::string(stamp) + ".bmp");
}

}  // namespace

int run(const Options& options) {
    SDL_SetAppMetadata("a1503", A1503_VERSION, "org.a1503.a1503");
    const fs::path user_folder = user_data_folder();
    open_log(user_folder);
    SDL_Log("a1503 %s started", A1503_VERSION);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_Init: %s", SDL_GetError());
        return 1;
    }

    // ---- find the game data
    FolderSearch search;
    search.command_line = options.data_folder;
    const char* env = SDL_getenv(kDataEnvVar);
    if (env && *env) search.environment = fs::path(env);
    search.saved = read_saved_folder(user_folder);
    if (const char* base = SDL_GetBasePath()) search.executable_dir = base;
    if (char* cwd = SDL_GetCurrentDirectory()) {
        search.working_dir = cwd;
        SDL_free(cwd);
    }

    auto game_folder = find_game_folder(search);
    if (!game_folder && !options.data_folder && !options.screenshot) {
        if (auto chosen = ask_for_folder()) {
            if (is_game_folder(*chosen)) {
                game_folder = *chosen;
            } else if (is_game_folder(*chosen / "Anno 1503 - History Edition")) {
                game_folder = *chosen / "Anno 1503 - History Edition";
            }
        }
    }
    if (!game_folder) {
        const std::string message = options.data_folder
            ? "No Anno 1503 data in " + options.data_folder->string() + " (ToolGfx/Startup.tex is missing)."
            : std::string("No Anno 1503 installation found. Start a1503 with --data <folder> or set ") + kDataEnvVar + ".";
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "a1503", message.c_str(), nullptr);
        SDL_Quit();
        return 1;
    }
    SDL_Log("Game data: %s", game_folder->string().c_str());
    if (!options.data_folder) save_folder(user_folder, *game_folder);

    assets::TextFile texts;
    try {
        texts = assets::TextFile::load(texts_file(*game_folder));
        SDL_Log("Texts: %s (%zu sections)", texts_file(*game_folder).string().c_str(), texts.section_count());
    } catch (const std::exception& error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "texts: %s", error.what());
    }

    // ---- window
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("a1503", 1024, 768, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 640, 480);
    SDL_SetRenderVSync(renderer, options.benchmark > 0 ? 0 : 1);
    SDL_Log("Renderer: %s", SDL_GetRendererName(renderer));
    load_fonts(renderer, *game_folder);

    int exit_code = 0;
    {
        MainMenu menu(renderer, *game_folder, texts);
        GraphicsGallery viewer(renderer, window, *game_folder);
        MapView maps(renderer, window, *game_folder);
        MapViewSettings island_settings;
        island_settings.isometric = !options.top_down;
        island_settings.relief = !options.no_relief;
        island_settings.objects = !options.no_objects;
        island_settings.zoom = options.zoom;
        island_settings.time_ms = options.time_ms;
        island_settings.city = options.city;
        island_settings.build = options.build;
        island_settings.save = options.save ? options.save : options.load;
        island_settings.rotation = options.turn;
        island_settings.play = options.game || options.load.has_value();
        island_settings.play_seconds = options.play_seconds;
        if (options.center) island_settings.center = Point{options.center->first, options.center->second};
        maps.configure(island_settings);

        auto enter = [&](Screen target) {
            switch (target) {
            case Screen::Menu: menu.enter(); break;
            case Screen::Viewer: viewer.enter(); break;
            case Screen::Island: maps.enter(MapSource::Islands); break;
            case Screen::Scenario:
                maps.set_playing(false);
                maps.enter(MapSource::Scenarios);
                break;
            case Screen::Game: maps.enter_game(); break;
            case Screen::Quit: break;
            }
        };
        Screen screen = Screen::Menu;
        if (options.load) {
            // load_game opens the savegame's scenario itself (with --zoom and --center).
            screen = Screen::Scenario;
            if (!maps.load_game(*options.load)) maps.enter(MapSource::Scenarios);
        } else if (options.scenario) {
            screen = Screen::Scenario;
            maps.enter(MapSource::Scenarios, options.scenario_file);
        } else if (options.game) {
            screen = Screen::Scenario;
            maps.enter_game();
        } else if (options.island) {
            screen = Screen::Island;
            maps.enter(MapSource::Islands, options.island_file);
        } else if (options.browse) {
            screen = Screen::Viewer;
            viewer.enter(options.browse_file);
        } else {
            menu.enter();
        }
        // --click: a press and a release at each point, handled like the user's.
        for (const auto& [x, y] : options.clicks) {
            for (const Uint32 type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                SDL_Event click{};
                click.type = type;
                click.button.windowID = SDL_GetWindowID(window);
                click.button.button = SDL_BUTTON_LEFT;
                click.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                click.button.clicks = 1;
                click.button.x = x;
                click.button.y = y;
                SDL_PushEvent(&click);
            }
        }

        bool running = true;
        bool take_screenshot = false;
        int frames = 0;
        const Uint64 benchmark_start = SDL_GetTicksNS();
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT) {
                    running = false;
                    break;
                }
                SDL_ConvertEventToRenderCoordinates(renderer, &event);
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F12) {
                    take_screenshot = true;
                    continue;
                }
                Screen next = screen;
                switch (screen) {
                case Screen::Menu: next = menu.handle(event); break;
                case Screen::Viewer: next = viewer.handle(event); break;
                case Screen::Island:
                case Screen::Scenario:
                case Screen::Game: next = maps.handle(event); break;
                case Screen::Quit: break;
                }
                if (next == Screen::Quit) {
                    running = false;
                    break;
                }
                if (next != screen) {
                    screen = next;
                    enter(screen);
                    if (screen == Screen::Game) screen = Screen::Scenario;  // a game is drawn by the map view
                }
            }
            if (!running) break;

            maps.update_audio(options.benchmark == 0 && !options.screenshot &&
                              (screen == Screen::Scenario || screen == Screen::Game));
            switch (screen) {
            case Screen::Menu: menu.draw(); break;
            case Screen::Viewer: viewer.draw(); break;
            case Screen::Island:
            case Screen::Scenario:
            case Screen::Game: maps.draw(); break;
            case Screen::Quit: break;
            }

            if (options.benchmark > 0 && ++frames >= options.benchmark) {
                const double ms = static_cast<double>(SDL_GetTicksNS() - benchmark_start) / 1e6 / frames;
                SDL_Log("Benchmark: %d frames, %.2f ms per frame (%.0f per second)", frames, ms, 1000.0 / ms);
                running = false;
            } else if (options.benchmark > 0 && (screen == Screen::Island || screen == Screen::Scenario)) {
                if (!SDL_getenv("A1503_NOPAN")) maps.pan(frames % 2 ? 1.0f : -1.0f, 0);  // scroll: every frame recomputes
            }
            if (options.screenshot) {
                exit_code = save_screenshot(renderer, *options.screenshot) ? 0 : 1;
                running = false;
            } else if (take_screenshot) {
                take_screenshot = false;
                save_screenshot(renderer, screenshot_path(user_folder));
            }
            const Uint64 present_start = SDL_GetTicksNS();
            SDL_RenderPresent(renderer);
            static int profile_frames = 0;
            if (SDL_getenv("A1503_PROFILE") && ++profile_frames % 60 == 0) {
                SDL_Log("profile: present %.2f ms", static_cast<double>(SDL_GetTicksNS() - present_start) / 1e6);
            }
        }
    }

    unload_fonts();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    SDL_Log("a1503 ended, exit code %d", exit_code);
    if (g_log) std::fclose(g_log);
    return exit_code;
}

}  // namespace a1503::app
