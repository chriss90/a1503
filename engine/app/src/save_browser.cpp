// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"
#include "app.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace a1503::app {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kSaveExtension = ".a1503save";

std::vector<assets::Action> read_save(const fs::path& file, std::string& scenario, assets::EconomyRules* rules = nullptr) {
    const auto bytes = assets::read_file(file);
    return assets::parse_savegame(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), scenario, rules);
}

// Write in the destination directory so publishing the completed file stays on the same volume.
bool publish_save(const fs::path& file, const std::string& contents, bool replace) {
    std::error_code error;
    const auto parent = file.parent_path();
    if (!parent.empty()) fs::create_directories(parent, error);
    if (error) return false;
    const auto stamp = std::to_string(SDL_GetPerformanceCounter());
    fs::path temp;
    for (int attempt = 0; attempt < 10; ++attempt) {
        temp = parent / (".a1503-save-" + stamp + "-" + std::to_string(attempt));
        if (fs::create_directory(temp, error)) break;
        if (error && error != std::errc::file_exists) return false;
        temp.clear();
    }
    if (temp.empty()) return false;
    const auto staged = temp / "save";
    std::ofstream out(staged, std::ios::binary);
    out << contents;
    out.close();
    bool saved = false;
    if (out) {
        if (replace) fs::rename(staged, file, error);
        else fs::create_hard_link(staged, file, error);
        saved = !error;
    }
    fs::remove(staged, error);
    fs::remove(temp, error);
    return saved;
}

void remove_last_character(std::string& text) {
    if (text.empty()) return;
    auto last = text.size() - 1;
    while (last > 0 && (static_cast<unsigned char>(text[last]) & 0xc0) == 0x80) --last;
    text.resize(last);
}

std::string path_text(const fs::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

}  // namespace

fs::path MapView::default_save_path() const {
    const Files& list = scenario_files_;
    const std::string name = list.paths.empty() ? "game" : list.paths[list.current].stem().string();
    return user_data_folder() / "saves" / (name + std::string(kSaveExtension));
}

bool MapView::scenario_available(const std::string& name) const {
    const auto found = std::ranges::find_if(scenario_files_.paths, [&](const fs::path& path) {
        return path.generic_string() == name;
    });
    if (found == scenario_files_.paths.end()) return false;
    std::error_code error;
    return fs::is_regular_file(scenario_files_.root / *found, error);
}

bool MapView::save_game(const fs::path& file) {
    return write_save(file, true);
}

bool MapView::write_save(const fs::path& file, bool replace) {
    if (source_ != MapSource::Scenarios || scenario_files_.paths.empty() || !error_.empty()) return false;
    log_wait();
    const auto data = assets::format_savegame(scenario_files_.paths[scenario_files_.current].generic_string(),
                                              assets::compact_savegame(actions_), economy_.economy_rules);
    if (!publish_save(file, data, replace)) {
        build_message_ = "Cannot save " + path_text(file.filename());
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot save %s", path_text(file).c_str());
        return false;
    }
    SDL_Log("Saved %zu actions to %s", actions_.size(), path_text(file).c_str());
    return true;
}

bool MapView::load_game(const fs::path& file) {
    try {
        std::string scenario;
        assets::EconomyRules rules;
        auto actions = read_save(file, scenario, &rules);
        if (!scenario_available(scenario)) throw std::runtime_error("scenario " + scenario + " not found");
        enter(MapSource::Scenarios, scenario);
        if (!actions_.empty() || economy_.seconds > 0) open_current();
        if (!error_.empty()) throw std::runtime_error(error_);
        close_save_browser();
        unlocked_.clear();
        economy_.economy_rules = rules;
        const auto done = assets::replay(world(), object_lookup(), objects_.object_ids(), actions, &economy_, &last_step_);
        actions_ = std::move(actions);
        research_page_ = 0;
        if (build_ && !build_->demolish && (build_->id == 1341 || build_->id == 1342)) {
            select_build_button(build_->tab, build_->button);
        }
        after_change(-1, true, false);
        build_message_ = "Loaded " + std::to_string(done) + " of " + std::to_string(actions_.size()) + " actions";
        SDL_Log("Loaded %s: %zu of %zu actions done", path_text(file).c_str(), done, actions_.size());
        return true;
    } catch (const std::exception& error) {
        build_message_ = std::string("Cannot load: ") + error.what();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", build_message_.c_str());
        return false;
    }
}

void MapView::refresh_saves() {
    auto& browser = *save_browser_;
    const auto folder = default_save_path().parent_path();
    browser.entries.clear();
    browser.first = 0;
    browser.selected = -1;
    browser.message.clear();
    for (const auto& directory : {folder, folder / "manual"}) {
        std::error_code error;
        for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
            std::error_code info_error;
            if (it->path().extension() != kSaveExtension || !it->is_regular_file(info_error)) continue;
            SaveEntry entry;
            entry.file = it->path();
            entry.modified = it->last_write_time(info_error);
            try {
                std::string scenario;
                assets::EconomyRules rules{};
                const auto actions = read_save(entry.file, scenario, &rules);
                const auto seconds = assets::savegame_seconds(actions);
                char clock[32];
                std::snprintf(clock, sizeof clock, "%lld:%02lld", static_cast<long long>(seconds / 60),
                              static_cast<long long>(seconds % 60));
                entry.loadable = scenario_available(scenario);
                entry.detail = fs::path(scenario).stem().string() +
                    (entry.loadable ? "   " + std::string(clock) + "   v" + std::to_string(static_cast<int>(rules)) : "   Missing scenario");
            } catch (const std::exception&) {
                entry.detail = "Unreadable or unsupported save";
            }
            browser.entries.push_back(std::move(entry));
        }
        if (error && error != std::errc::no_such_file_or_directory) browser.message = "Cannot read the save folder";
    }
    std::ranges::sort(browser.entries, [](const SaveEntry& a, const SaveEntry& b) {
        return a.modified == b.modified ? a.file < b.file : a.modified > b.modified;
    });
    const auto first_loadable = std::ranges::find(browser.entries, true, &SaveEntry::loadable);
    if (first_loadable != browser.entries.end()) {
        browser.selected = static_cast<int>(first_loadable - browser.entries.begin());
        browser.first = std::max(0, browser.selected - save_layout().rows + 1);
    } else if (!browser.entries.empty()) {
        browser.selected = 0;
    }
}

void MapView::close_save_browser() {
    if (save_browser_ && save_browser_->name) SDL_StopTextInput(window_);
    save_browser_.reset();
}

void MapView::store_named_save() {
    auto& browser = *save_browser_;
    auto name = *browser.name;
    const auto first = name.find_first_not_of(" .");
    if (first == std::string::npos) {
        browser.message = "Enter a name for this save";
        return;
    }
    name = name.substr(first, name.find_last_not_of(" .") - first + 1);
    name += kSaveExtension;
    const auto file = default_save_path().parent_path() / "manual" / fs::path(std::u8string(name.begin(), name.end()));
    std::error_code error;
    if (fs::exists(file, error)) {
        browser.message = "That name is already in use";
        return;
    }
    if (!write_save(file, false)) {
        browser.message = "Could not create this save";
        return;
    }
    SDL_StopTextInput(window_);
    browser.name.reset();
    refresh_saves();
    const auto found = std::ranges::find(browser.entries, file, &SaveEntry::file);
    if (found != browser.entries.end()) {
        browser.selected = static_cast<int>(found - browser.entries.begin());
        browser.first = std::max(0, browser.selected - save_layout().rows + 1);
    }
    browser.message = "Game saved";
}

MapView::SaveLayout MapView::save_layout() const {
    const auto& p = layout_.panel;
    const float s = layout_.scale;
    const float x = p.x + 12 * s, w = p.w - 24 * s;
    const float top = side_content_top() + 6 * s;
    const float bottom = p.y + p.h - 55 * s;
    const float list_top = top + 67 * s, row = 36 * s;
    return {{x, top, 62 * s, 26 * s}, {x + 68 * s, top, w - 68 * s, 26 * s},
            {x, bottom, 35 * s, 26 * s}, {x + 39 * s, bottom, 35 * s, 26 * s},
            {x + 80 * s, bottom, w - 80 * s, 26 * s},
            list_top, row, std::max(0, static_cast<int>((bottom - 4 * s - list_top) / row))};
}

void MapView::draw_save_browser() {
    const auto& browser = *save_browser_;
    const auto g = save_layout();
    const float s = layout_.scale;
    const auto count = static_cast<int>(browser.entries.size());
    const int first = std::clamp(browser.first, 0, std::max(0, count - g.rows));
    const SDL_FPoint mouse{mouse_x_, mouse_y_};
    draw_side_page("VIEWINFOPIONIERMAIN_BK", "Saved games", kWhite);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    const auto button = [&](SDL_FRect r, const std::string& label, bool enabled = true) {
        SDL_SetRenderDrawColor(renderer_, 45, 36, 24, enabled && SDL_PointInRectFloat(&mouse, &r) ? 235 : 190);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 200, 165, 90, 120);
        SDL_RenderRect(renderer_, &r);
        draw_text(renderer_, r.x + (r.w - text_width(label, s)) / 2, r.y + (r.h - kGlyph * s) / 2,
                  s, enabled ? kWhite : kGrey, label);
    };
    button(g.back, browser.name ? "Cancel" : "Back");
    button(g.create, browser.name ? "Save" : "New save");
    const float width = g.load.x + g.load.w - g.prev.x;
    const float heading = g.back.y + g.back.h + 8 * s;
    if (browser.name) {
        const auto label = browser.name->empty() ? std::string("Type a save name") : *browser.name + "_";
        draw_text(renderer_, g.back.x, heading, s, kGold, fit_text(label, width, s));
    } else if (count == 0) {
        draw_text(renderer_, g.back.x, heading, s, kGrey, "No saved games");
    } else {
        const auto label = std::to_string(count) + (count == 1 ? " saved game" : " saved games");
        draw_text(renderer_, g.back.x, heading, s, kGold, label);
    }
    if (!browser.message.empty()) {
        draw_text(renderer_, g.back.x, heading + 15 * s, s, kGold, fit_text(browser.message, width, s));
    }
    for (int i = first; i < std::min(count, first + g.rows); ++i) {
        const auto& entry = browser.entries[static_cast<std::size_t>(i)];
        const SDL_FRect row{g.back.x, g.list_top + static_cast<float>(i - first) * g.row_height, width, g.row_height - 2 * s};
        const bool selected = i == browser.selected;
        SDL_SetRenderDrawColor(renderer_, 58, 44, 26, selected || SDL_PointInRectFloat(&mouse, &row) ? 240 : 195);
        SDL_RenderFillRect(renderer_, &row);
        if (selected) {
            SDL_SetRenderDrawColor(renderer_, 200, 165, 90, 255);
            SDL_RenderRect(renderer_, &row);
        }
        draw_text(renderer_, row.x + 6 * s, row.y + 4 * s, s, selected ? kGold : kWhite,
                  fit_text(path_text(entry.file.stem()), row.w - 12 * s, s));
        draw_text(renderer_, row.x + 6 * s, row.y + 19 * s, 0.9f * s, entry.loadable ? kGrey : kRed,
                  fit_text(entry.detail, row.w - 12 * s, 0.9f * s));
    }
    button(g.prev, "<", !browser.name && first > 0);
    button(g.next, ">", !browser.name && first + g.rows < count);
    button(g.load, "Load selected", !browser.name && browser.selected >= 0 &&
           browser.entries[static_cast<std::size_t>(browser.selected)].loadable);
}

bool MapView::handle_save_browser(const SDL_Event& event) {
    auto& browser = *save_browser_;
    const auto g = save_layout();
    const int count = static_cast<int>(browser.entries.size());
    const int max_first = std::max(0, count - g.rows);
    browser.first = std::clamp(browser.first, 0, max_first);
    const auto scroll = [&](int delta) { browser.first = std::clamp(browser.first + delta, 0, max_first); };
    const auto cancel = [&] {
        if (browser.name) {
            SDL_StopTextInput(window_);
            browser.name.reset();
            browser.message.clear();
        } else {
            close_save_browser();
        }
    };
    const auto load = [&] {
        if (browser.selected < 0) return;
        const auto& entry = browser.entries[static_cast<std::size_t>(browser.selected)];
        if (!entry.loadable) return;
        const auto file = entry.file;  // loading can close the browser
        if (load_game(file)) settings_.play = true;
        else if (save_browser_) save_browser_->message = "Could not load this save";
    };
    if (event.type == SDL_EVENT_TEXT_INPUT && browser.name) {
        constexpr std::string_view forbidden = "<>:\"/\\|?*";
        auto length = SDL_utf8strlen(browser.name->c_str());
        for (const char* next = event.text.text; *next && length < 28;) {
            const char* start = next;
            const auto ch = SDL_StepUTF8(&next, nullptr);
            if (ch < 32 || ch == 127 || (ch < 128 && forbidden.find(static_cast<char>(ch)) != std::string_view::npos)) continue;
            browser.name->append(start, next);
            ++length;
        }
        browser.message.clear();
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN) {
        const auto key = event.key.key;
        if (key == SDLK_ESCAPE) {
            if (!event.key.repeat) cancel();
            return true;
        }
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            if (!event.key.repeat) {
                if (browser.name) store_named_save();
                else load();
            }
            return true;
        }
        if (browser.name) {
            if (key == SDLK_BACKSPACE) remove_last_character(*browser.name);
            return true;
        }
        if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN) {
            if (count != 0) {
                const int change = key == SDLK_UP ? -1 : key == SDLK_DOWN ? 1 :
                    key == SDLK_PAGEUP ? -g.rows : g.rows;
                browser.selected = std::clamp(browser.selected + change, 0, count - 1);
                if (browser.selected < browser.first) browser.first = browser.selected;
                if (browser.selected >= browser.first + g.rows) browser.first = std::min(max_first, browser.selected - g.rows + 1);
            }
            return true;
        }
    }
    if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        const SDL_FPoint p{event.wheel.mouse_x, event.wheel.mouse_y};
        if (SDL_PointInRectFloat(&p, &layout_.panel)) {
            if (!browser.name) scroll(-event.wheel.integer_y);
            return true;
        }
    }
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN) return false;
    mouse_x_ = event.button.x;
    mouse_y_ = event.button.y;
    const SDL_FPoint p{mouse_x_, mouse_y_};
    if (p.y < g.back.y || !SDL_PointInRectFloat(&p, &layout_.panel)) return browser.name.has_value();
    if (event.button.button != SDL_BUTTON_LEFT) return true;
    if (SDL_PointInRectFloat(&p, &g.back)) {
        cancel();
    } else if (SDL_PointInRectFloat(&p, &g.create)) {
        if (browser.name) store_named_save();
        else if (SDL_StartTextInput(window_)) browser.name.emplace();
    } else if (!browser.name) {
        if (SDL_PointInRectFloat(&p, &g.load)) load();
        else if (SDL_PointInRectFloat(&p, &g.prev)) scroll(-g.rows);
        else if (SDL_PointInRectFloat(&p, &g.next)) scroll(g.rows);
        else if (p.y >= g.list_top && p.y < g.list_top + static_cast<float>(g.rows) * g.row_height &&
                 p.x >= g.back.x && p.x < g.load.x + g.load.w) {
            const int selected = browser.first + static_cast<int>((p.y - g.list_top) / g.row_height);
            if (selected < count) browser.selected = selected;
        }
    }
    return true;
}

}  // namespace a1503::app
