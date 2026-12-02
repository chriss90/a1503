// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"
#include "app.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace a1503::app {

std::string MapView::preferences() const {
    std::ostringstream out;
    out << "a1503-preferences 1\n" << "music-volume " << music_.volume() << "\n"
        << "speech-volume " << speech_.volume() << "\n"
        << "edge-scroll " << edge_scroll_on_ << "\n"
        << "edge-speed " << edge_scroll_speed_ << "\n"
        << "city-names " << names_on_ << "\n"
        << "city-borders " << borders_on_ << "\n"
        << "shadows " << objects_.shadows() << "\n"
        << "water-effects " << objects_.waterways() << "\n"
        << "active-help " << hud_help_ << "\n";
    for (int i = music_.normal_begin(); i < music_.track_count(); ++i) {
        if (!music_.in_playlist(i)) out << "exclude " << std::quoted(music_.title(i)) << "\n";
    }
    for (std::size_t i = 0; i < Speech::category_count; ++i) {
        if (!speech_.enabled(static_cast<Speech::Category>(i))) out << "mute " << i << "\n";
    }
    return out.str();
}

void MapView::load_preferences() {
    const auto folder = user_data_folder();
    if (folder.empty()) return;
    preferences_file_ = folder / "preferences.cfg";
    std::ifstream input(preferences_file_);
    std::error_code error;
    if (!input && !std::filesystem::exists(preferences_file_, error)) {
        input.clear();
        input.open(folder / "audio.cfg");
    }
    std::string line;
    if (!std::getline(input, line) || (line != "a1503-preferences 1" && line != "a1503-audio 1")) return;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key == "edge-speed") {
            int speed = 0;
            if (row >> speed && (speed == 360 || speed == 720 || speed == 1080)) edge_scroll_speed_ = speed;
        } else if (key == "edge-scroll" || key == "city-names" || key == "city-borders" ||
                   key == "shadows" || key == "water-effects" || key == "active-help") {
            int enabled = 0;
            if (!(row >> enabled) || (enabled != 0 && enabled != 1)) continue;
            const bool on = enabled != 0;
            if (key == "edge-scroll") edge_scroll_on_ = on;
            else if (key == "city-names") names_on_ = on;
            else if (key == "city-borders") borders_on_ = on;
            else if (key == "shadows") objects_.set_shadows(on);
            else if (key == "water-effects") objects_.set_waterways(on);
            else hud_help_ = on;
        } else if (key == "music-volume" || key == "speech-volume") {
            float gain = 0;
            if (!(row >> gain) || !std::isfinite(gain) || gain < 0 || gain > 1) continue;
            if (key == "music-volume") music_.set_volume(gain);
            else speech_.set_volume(gain);
        } else if (key == "exclude") {
            std::string title;
            if (!(row >> std::quoted(title))) continue;
            for (int i = music_.normal_begin(); i < music_.track_count(); ++i) {
                if (music_.title(i) == title && music_.in_playlist(i)) music_.toggle_track(i);
            }
        } else if (key == "mute") {
            std::size_t index = 0;
            if (!(row >> index) || index >= Speech::category_count) continue;
            const auto category = static_cast<Speech::Category>(index);
            if (speech_.enabled(category)) speech_.toggle(category);
        }
    }
}

void MapView::preferences_changed() {
    preferences_dirty_ = true;
    preferences_changed_at_ = SDL_GetTicks();
}

void MapView::store_preferences() {
    if (!preferences_dirty_ || preferences_file_.empty()) return;
    // SDL publishes a complete replacement on all supported platforms.
    const auto contents = preferences();
    const auto path = preferences_file_.u8string();
    const std::string target(path.begin(), path.end());
    const auto temporary = target + "." + std::to_string(SDL_GetTicksNS()) + ".tmp";
    if (!SDL_SaveFile(temporary.c_str(), contents.data(), contents.size()) ||
        !SDL_RenamePath(temporary.c_str(), target.c_str())) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not save preferences: %s", SDL_GetError());
        SDL_RemovePath(temporary.c_str());
        // Retry only after another user change.
    }
    preferences_dirty_ = false;
}

MapView::~MapView() {
    finish_city_ware_search();
    store_preferences();
}

}  // namespace a1503::app
