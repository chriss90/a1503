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
        autosave_period_ = economy_.seconds / 600;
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

bool MapView::quick_load_game() {
    if (save_path_) return load_game(*save_path_);
    if (source_ != MapSource::Scenarios || scenario_files_.paths.empty()) return false;
    const auto quick = default_save_path();
    std::vector<std::pair<fs::file_time_type, fs::path>> candidates;
    const auto append = [&](const fs::path& file) {
        std::error_code error;
        if (!fs::is_regular_file(file, error)) return;
        const auto modified = fs::last_write_time(file, error);
        if (!error) candidates.emplace_back(modified, file);
    };
    append(quick);
    for (int slot = 1; slot <= 3; ++slot) {
        append(quick.parent_path() / "auto" /
            (quick.stem().string() + "-auto-" + std::to_string(slot) + std::string(kSaveExtension)));
    }
    std::ranges::sort(candidates, std::greater<>{});
    const auto scenario = scenario_files_.paths[scenario_files_.current].generic_string();
    for (const auto& [modified, file] : candidates) {
        (void)modified;
        try {
            std::string stored_scenario;
            read_save(file, stored_scenario);
            if (stored_scenario == scenario && load_game(file)) return true;
        } catch (const std::exception&) {
            // A damaged recovery file does not prevent trying an older valid copy.
        }
    }
    build_message_ = "No valid quick or automatic save for this scenario";
    return false;
}

void MapView::autosave_if_due() {
    constexpr std::int64_t interval = 600;
    const auto period = economy_.seconds / interval;
    if (!playing_scenario() || human_player() < 0 || period <= autosave_period_) return;
    autosave_period_ = period;
    const auto user_folder = user_data_folder();
    if (user_folder.empty()) return;
    const auto base = default_save_path();
    const auto slot = std::to_string((period - 1) % 3 + 1);
    const auto file = user_folder / "saves" / "auto" /
        (base.stem().string() + "-auto-" + slot + std::string(kSaveExtension));
    const auto previous_message = build_message_;
    const bool saved = write_save(file, true);
    if (saved) build_message_ = previous_message;
    else build_message_ = "Automatic save failed";
    if (save_browser_ && !save_browser_->name) {
        auto& browser = *save_browser_;
        const auto selected = browser.selected >= 0
            ? browser.entries[static_cast<std::size_t>(browser.selected)].file : fs::path{};
        refresh_saves();
        const auto found = std::ranges::find(browser.entries, selected, &SaveEntry::file);
        if (found != browser.entries.end()) {
            browser.selected = static_cast<int>(found - browser.entries.begin());
            browser.first = std::max(0, browser.selected - save_layout().rows + 1);
        }
        if (!saved) browser.message = "Automatic save failed";
    }
}

void MapView::refresh_saves() {
    auto& browser = *save_browser_;
    const auto folder = default_save_path().parent_path();
    browser.entries.clear();
    browser.pending_delete.reset();
    browser.pending_overwrite.reset();
    browser.first = 0;
    browser.selected = -1;
    browser.message.clear();
    for (const auto& directory : {folder, folder / "manual", folder / "auto"}) {
        std::error_code error;
        for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
            std::error_code info_error;
            if (it->path().extension() != kSaveExtension || !it->is_regular_file(info_error)) continue;
            SaveEntry entry;
            entry.file = it->path();
            entry.modified = it->last_write_time(info_error);
            if (info_error) continue;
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
    finish_city_ware_search();
    city_ware_drawn_stamp_.reset();
    audio_page_ = AudioPage::None;
    settings_page_ = false;
    audio_slider_drag_ = false;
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
    const bool exists = fs::exists(file, error);
    if (error) {
        browser.message = "Cannot inspect the save folder";
        return;
    }
    if (exists) {
        const auto modified = fs::last_write_time(file, error);
        if (error || !fs::is_regular_file(file, error)) {
            browser.message = "This name cannot be used for a save";
            return;
        }
        if (!browser.pending_overwrite || browser.pending_overwrite->file != file ||
            browser.pending_overwrite->modified != modified) {
            SaveEntry entry;
            entry.file = file;
            entry.modified = modified;
            browser.pending_overwrite = std::move(entry);
            browser.message = "Replace this save? Press Enter or Save again. Esc cancels.";
            return;
        }
    } else {
        browser.pending_overwrite.reset();
    }
    if (!write_save(file, exists)) {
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
    const float top = side_content_top();
    const float list_y = top + 31*s;
    const float row = 27.5f*s;
    const float list_h = row*6;
    const float detail = list_y + list_h + 52*s;
    std::array<SDL_FRect, 5> tabs;
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        tabs[i] = {p.x - 18*s, list_y + (46*static_cast<float>(i) - 21)*s, 42*s, 46*s};
    }
    return {tabs, {p.x + 144*s, detail + 57*s, 95*s, 88*s},
            {p.x + 30*s, detail + 61*s, 65*s, 77*s},
            {p.x + 89*s, list_y - 22*s, 87*s, 20*s},
            {p.x + 90*s, list_y + list_h + 7*s, 84*s, 25*s},
            {p.x + 144*s, detail + 57*s, 94*s, 82*s},
            {p.x + 29*s, list_y, 202*s, list_h},
            {p.x + 2*s, detail, 241*s, 48*s},
            row, 6};
}

bool MapView::over_option_tabs(SDL_FPoint point) const {
    if (!hud_active() || build_ || side_tab_ != SideTab::Options) return false;
    return std::ranges::any_of(save_layout().tabs, [&](const SDL_FRect& tab) { return SDL_PointInRectFloat(&point, &tab); });
}

void MapView::draw_option_tabs() {
    const auto tabs = save_layout().tabs;
    const SDL_FPoint point{mouse_x_, mouse_y_};
    const std::array labels{"Options menu", "Load", "Save", "Music", "Speech"};
    const bool scenario = source_ == MapSource::Scenarios;
    const std::array active{!save_browser_ && audio_page_ == AudioPage::None,
                            save_browser_ && audio_page_ == AudioPage::None && !save_browser_->save_mode,
                            save_browser_ && audio_page_ == AudioPage::None && save_browser_->save_mode,
                            audio_page_ == AudioPage::Music, audio_page_ == AudioPage::Speech};
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        const bool hovered = SDL_PointInRectFloat(&point, &tabs[i]);
        const bool enabled = i == 0 || scenario;
        const auto key = "OPTION_TABS#" + std::to_string(i*2 + (active[i] || (enabled && hovered)));
        if (!hud_.draw_icon(key, tabs[i])) draw_panel_button(tabs[i], labels[i], enabled, active[i]);
        if (hovered) {
            const auto label = labels[i];
            const float s = layout_.scale;
            draw_text(renderer_, std::max(0.0f, tabs[i].x - text_width(label, s) - 4*s),
                      tabs[i].y + 16*s, s, kWhite, label);
        }
    }
}

bool MapView::handle_option_tabs(const SDL_Event& event) {
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN) return false;
    const SDL_FPoint point{event.button.x, event.button.y};
    if (!over_option_tabs(point)) return false;
    mouse_x_ = point.x;
    mouse_y_ = point.y;
    if (event.button.button != SDL_BUTTON_LEFT) return true;
    const auto tabs = save_layout().tabs;
    const auto tab = std::ranges::find_if(tabs, [&](const SDL_FRect& r) { return SDL_PointInRectFloat(&point, &r); });
    const auto index = tab - tabs.begin();
    if (index == 0) {
        close_save_browser();
    } else if (source_ == MapSource::Scenarios) {
        audio_slider_drag_ = false;
        settings_page_ = false;
        if (index <= 2) {
            audio_page_ = AudioPage::None;
            if (!save_browser_) {
                save_browser_.emplace();
                refresh_saves();
            } else if (save_browser_->save_mode != (index == 2)) {
                if (save_browser_->name) SDL_StopTextInput(window_);
                save_browser_->name.reset();
                save_browser_->pending_overwrite.reset();
                save_browser_->pending_delete.reset();
                save_browser_->message.clear();
            }
            save_browser_->save_mode = index == 2;
        } else {
            if (save_browser_) {
                if (save_browser_->name) SDL_StopTextInput(window_);
                save_browser_->name.reset();
                save_browser_->pending_overwrite.reset();
                save_browser_->pending_delete.reset();
                save_browser_->message.clear();
            }
            if (index == 3) open_music();
            else audio_page_ = AudioPage::Speech;
        }
    }
    return true;
}

void MapView::draw_save_browser() {
    const auto& browser = *save_browser_;
    const auto g = save_layout();
    const float s = layout_.scale;
    const auto count = static_cast<int>(browser.entries.size());
    const int first = std::clamp(browser.first, 0, std::max(0, count - g.rows));
    const SDL_FPoint mouse{mouse_x_, mouse_y_};
    draw_side_page(browser.save_mode ? "Save" : "Load", kWhite);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    std::string hint;
    const auto icon_button = [&](SDL_FRect r, const std::string& icon, const char* label, bool enabled) {
        const bool hover = enabled && SDL_PointInRectFloat(&mouse, &r);
        if (hover) hint = label;
        const SDL_FRect badge{r.x, r.y, r.w, r.h};
        const auto key = hover ? icon + "#hover" : icon;
        auto* texture = hud_.texture(key);
        if (texture && !enabled) SDL_SetTextureAlphaMod(texture, 125);
        if (!hud_.draw_icon(key, badge)) draw_panel_button(r, label, enabled);
        if (texture && !enabled) SDL_SetTextureAlphaMod(texture, 255);
    };
    const auto scroller = [&](SDL_FRect r, const char* label, int base, bool enabled) {
        const bool hover = enabled && SDL_PointInRectFloat(&mouse, &r);
        if (!hud_.draw_icon("OPTION_SCROLLER#" + std::to_string(base + (hover ? 1 : 0)), r)) {
            draw_panel_button(r, label, enabled);
        }
    };
    scroller(g.prev, "^", 0, !browser.name && first > 0);
    scroller(g.next, "v", 2, !browser.name && first + g.rows < count);
    if (!hud_.texture("OPTION_BK_SAVELIST")) {
        SDL_SetRenderDrawColor(renderer_, 79, 76, 72, 255);
        SDL_RenderFillRect(renderer_, &g.list);
    }
    for (int i = first; i < std::min(count, first + g.rows); ++i) {
        const auto& entry = browser.entries[static_cast<std::size_t>(i)];
        const SDL_FRect row{g.list.x + 2*s, g.list.y + static_cast<float>(i - first) * g.row_height,
                            g.list.w - 4*s, g.row_height};
        const bool selected = i == browser.selected;
        if (selected || SDL_PointInRectFloat(&mouse, &row)) {
            SDL_SetRenderDrawColor(renderer_, 26, 23, 21, selected ? 120 : 70);
            SDL_RenderFillRect(renderer_, &row);
        }
        const float size = 1.16f*s;
        const auto label = fit_text(path_text(entry.file.stem()), row.w - 10*s, size);
        draw_text(renderer_, row.x + 5*s, row.y + 7*s, size, entry.loadable ? kWhite : kRed, label);
    }
    const auto* entry = browser.selected >= 0 ? &browser.entries[static_cast<std::size_t>(browser.selected)] : nullptr;
    if (browser.save_mode) {
        const auto title = browser.name ? *browser.name + "_" : entry ? path_text(entry->file.stem()) : std::string{};
        draw_side_heading(g.selected_heading, title, browser.name ? kGold : kWhite,
                          browser.name ? "OPTION_EINGABEPLANKE" : "PLANKEGROSS");
        icon_button(g.erase, "OPTION_LOESCHEN", "Delete save", entry && !browser.name);
        icon_button(g.create, "OPTION_SPEICHERN", "Save (Enter)", browser.name && !browser.name->empty());
    } else {
        icon_button(g.load, "OPTION_LADEN", "Load", entry && entry->loadable);
    }
    const std::string message = !browser.message.empty() ? browser.message :
        !hint.empty() ? hint : entry && !browser.name ? entry->detail : std::string{};
    if (!message.empty()) {
        const auto r = browser.save_mode ? g.create : g.load;
        draw_wrapped(g.list.x, r.y + r.h + 8*s, g.list.w, s,
                     browser.message.empty() ? kWhite : kGold, message);
    }
}

bool MapView::handle_save_browser(const SDL_Event& event) {
    auto& browser = *save_browser_;
    const auto g = save_layout();
    const int count = static_cast<int>(browser.entries.size());
    const int max_first = std::max(0, count - g.rows);
    browser.first = std::clamp(browser.first, 0, max_first);
    const auto scroll = [&](int delta) { browser.first = std::clamp(browser.first + delta, 0, max_first); };
    const auto cancel_delete = [&] {
        if (!browser.pending_delete) return;
        browser.pending_delete.reset();
        browser.message.clear();
    };
    const auto cancel = [&] {
        if (browser.pending_overwrite) {
            browser.pending_overwrite.reset();
            browser.message = "Replacement cancelled";
        } else if (browser.pending_delete) {
            cancel_delete();
        } else if (browser.name) {
            SDL_StopTextInput(window_);
            browser.name.reset();
            browser.message.clear();
        } else {
            close_save_browser();
        }
    };
    const auto start_naming = [&] {
        cancel_delete();
        browser.save_mode = true;
        browser.message.clear();
        if (SDL_StartTextInput(window_)) browser.name.emplace();
    };
    const auto load = [&] {
        if (browser.selected < 0) return;
        const auto& entry = browser.entries[static_cast<std::size_t>(browser.selected)];
        if (!entry.loadable) return;
        const auto file = entry.file;  // loading can close the browser
        if (load_game(file)) set_playing(true);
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
        browser.pending_overwrite.reset();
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
                else if (browser.save_mode) start_naming();
                else load();
            }
            return true;
        }
        if (browser.name) {
            if (key == SDLK_BACKSPACE) {
                remove_last_character(*browser.name);
                browser.pending_overwrite.reset();
                browser.message.clear();
            }
            return true;
        }
        if (key == SDLK_F6) {
            if (!event.key.repeat) {
                const auto file = browser.selected >= 0
                    ? browser.entries[static_cast<std::size_t>(browser.selected)].file : fs::path{};
                refresh_saves();
                const auto found = std::ranges::find(browser.entries, file, &SaveEntry::file);
                if (found != browser.entries.end()) {
                    browser.selected = static_cast<int>(found - browser.entries.begin());
                    browser.first = std::max(0, browser.selected - g.rows + 1);
                }
            }
            return true;
        }
        if (key == SDLK_HOME || key == SDLK_END) {
            cancel_delete();
            if (count) {
                browser.selected = key == SDLK_HOME ? 0 : count - 1;
                browser.first = key == SDLK_HOME ? 0 : max_first;
            }
            return true;
        }
        if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN) {
            if (count != 0) {
                cancel_delete();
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
        if (SDL_PointInRectFloat(&p, &layout_.panel) || over_option_tabs(p)) {
            if (!browser.name) scroll(-event.wheel.integer_y);
            return true;
        }
    }
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN) return false;
    mouse_x_ = event.button.x;
    mouse_y_ = event.button.y;
    const SDL_FPoint p{mouse_x_, mouse_y_};
    if (p.y < side_content_top() || !SDL_PointInRectFloat(&p, &layout_.panel)) return browser.name.has_value();
    if (event.button.button != SDL_BUTTON_LEFT) return true;
    if (browser.save_mode && SDL_PointInRectFloat(&p, &g.erase) && browser.selected >= 0 && !browser.name) {
        const auto& entry = browser.entries[static_cast<std::size_t>(browser.selected)];
        if (browser.pending_delete == entry.file) {
            if (event.button.clicks > 1) return true;  // Require a separate confirmation click.
            std::error_code error;
            const auto stamp = fs::last_write_time(entry.file, error);
            const bool removed = !error && stamp == entry.modified && fs::remove(entry.file, error);
            refresh_saves();
            browser.message = removed ? "Save deleted" : "Save changed or could not be deleted";
        } else {
            browser.pending_delete = entry.file;
            browser.message = "Click Delete again to confirm";
        }
        return true;
    }
    cancel_delete();
    if (browser.save_mode && browser.name && SDL_PointInRectFloat(&p, &g.create)) {
        store_named_save();
    } else if (browser.save_mode && !browser.name && SDL_PointInRectFloat(&p, &g.selected_heading)) {
        start_naming();
    } else if (!browser.name) {
        if (!browser.save_mode && SDL_PointInRectFloat(&p, &g.load)) load();
        else if (SDL_PointInRectFloat(&p, &g.prev)) scroll(-g.rows);
        else if (SDL_PointInRectFloat(&p, &g.next)) scroll(g.rows);
        else if (SDL_PointInRectFloat(&p, &g.list)) {
            const int selected = browser.first + static_cast<int>((p.y - g.list.y) / g.row_height);
            if (selected < count) {
                browser.selected = selected;
                if (!browser.save_mode && event.button.clicks == 2) load();
            }
        }
    }
    return true;
}

}  // namespace a1503::app
