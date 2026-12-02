// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

namespace a1503::app {

namespace {
constexpr std::array<std::string_view, Speech::category_count> kSpeechLabels{
    "Catastrophe", "Reward buildings", "Population", "Needs", "Population moods", "Trading partner",
    "Routes", "Ship attack", "Ship notification", "Soldier attack", "Soldier notification"
};
}

SDL_FRect MapView::speech_row(std::size_t index) const {
    const float s = layout_.scale;
    return {layout_.panel.x + 26*s, side_content_top() + (29 + 28*static_cast<float>(index))*s, 205*s, 27*s};
}

void MapView::draw_speech() {
    draw_side_page("Speech", kWhite);
    const SDL_FPoint point{mouse_x_, mouse_y_};
    bool unavailable = false;
    for (std::size_t i = 0; i < kSpeechLabels.size(); ++i) {
        const auto category = static_cast<Speech::Category>(i);
        const auto row = speech_row(i);
        const bool available = speech_.available(category);
        draw_audio_row(row, kSpeechLabels[i], available, available && speech_.enabled(category));
        unavailable |= !available && SDL_PointInRectFloat(&point, &row);
    }
    draw_audio_slider(speech_.volume(), speech_.available());
    const float s = layout_.scale;
    if (unavailable || !speech_.available()) {
        draw_text(renderer_, layout_.panel.x + 26*s, audio_slider().y + audio_slider().h + 6*s, s, kGrey,
                  speech_.available() ? "No events for this category" : "Speech samples unavailable");
    }
}

bool MapView::handle_speech(const SDL_Event& event) {
    if (!hud_active()) return false;
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
        if (!event.key.repeat) close_audio_page();
        return true;
    }
    if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        const SDL_FPoint point{event.wheel.mouse_x, event.wheel.mouse_y};
        return SDL_PointInRectFloat(&point, &layout_.panel) || over_option_tabs(point);
    }
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN) return false;
    mouse_x_ = event.button.x;
    mouse_y_ = event.button.y;
    const SDL_FPoint point{mouse_x_, mouse_y_};
    if (point.y < side_content_top() || !SDL_PointInRectFloat(&point, &layout_.panel)) return false;
    if (event.button.button != SDL_BUTTON_LEFT) return true;
    for (std::size_t i = 0; i < kSpeechLabels.size(); ++i) {
        const auto row = speech_row(i);
        if (SDL_PointInRectFloat(&point, &row)) {
            speech_.toggle(static_cast<Speech::Category>(i));
            preferences_changed();
            break;
        }
    }
    return true;
}

}  // namespace a1503::app
