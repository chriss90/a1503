// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>
#include <cmath>

namespace a1503::app {

SDL_FRect MapView::audio_slider() const {
    const float s = layout_.scale;
    return {layout_.panel.x + 23*s, side_content_top() + (audio_page_ == AudioPage::Speech ? 357 : 288)*s,
            207*s, 37*s};
}

void MapView::close_audio_page() {
    audio_slider_drag_ = false;
    audio_page_ = AudioPage::None;
}

void MapView::draw_audio_slider(float volume, bool enabled) {
    const float s = layout_.scale;
    const auto r = audio_slider();
    const SDL_FRect minus{r.x, r.y, 24*s, r.h};
    const SDL_FRect plus{r.x + 183*s, r.y, 24*s, r.h};
    const SDL_FRect track{r.x + 24*s, r.y, 159*s, r.h};
    const SDL_FPoint pointer{mouse_x_, mouse_y_};
    const bool minus_on = enabled && SDL_PointInRectFloat(&pointer, &minus);
    const bool plus_on = enabled && SDL_PointInRectFloat(&pointer, &plus);
    const SDL_FRect thumb{r.x + (8 + 171*volume)*s, r.y, 18*s, r.h};
    if (hud_.draw_icon("OPTION_SLIDER#4", track)) {
        hud_.draw_icon(minus_on ? "OPTION_SLIDER#1" : "OPTION_SLIDER#0", minus);
        hud_.draw_icon(plus_on ? "OPTION_SLIDER#3" : "OPTION_SLIDER#2", plus);
        hud_.draw_icon(audio_slider_drag_ ? "SLIDER_KNUPPEL#hover" : "SLIDER_KNUPPEL", thumb);
    } else {
        draw_panel_button(track, std::to_string(std::lround(100*volume)) + "%", enabled);
        draw_panel_button(minus, "-", enabled);
        draw_panel_button(plus, "+", enabled);
    }
}

bool MapView::handle_audio_slider(const SDL_Event& event) {
    if (audio_page_ == AudioPage::None || !hud_active()) return false;
    const bool speech = audio_page_ == AudioPage::Speech;
    const auto set = [&](float volume) {
        if (speech) speech_.set_volume(volume);
        else music_.set_volume(volume);
        preferences_changed();
    };
    const auto r = audio_slider();
    const float s = layout_.scale;
    const auto seek = [&](float x) { set((x - r.x - 17*s)/(171*s)); };
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT && audio_slider_drag_) {
        audio_slider_drag_ = false;
        return true;
    }
    if (event.type == SDL_EVENT_MOUSE_MOTION && audio_slider_drag_) {
        mouse_x_ = event.motion.x;
        mouse_y_ = event.motion.y;
        seek(mouse_x_);
        return true;
    }
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN || event.button.button != SDL_BUTTON_LEFT) return false;
    const SDL_FPoint point{event.button.x, event.button.y};
    if (!SDL_PointInRectFloat(&point, &r)) return false;
    mouse_x_ = point.x;
    mouse_y_ = point.y;
    if (speech ? !speech_.available() : !music_.available()) return true;
    const float volume = speech ? speech_.volume() : music_.volume();
    if (point.x < r.x + 20*s) set(volume - 0.1f);
    else if (point.x >= r.x + 189*s) set(volume + 0.1f);
    else {
        audio_slider_drag_ = true;
        seek(point.x);
    }
    return true;
}

void MapView::draw_audio_row(SDL_FRect row, std::string_view title, bool enabled, bool checked, bool selected) {
    const float s = layout_.scale;
    const float text_width_limit = row.w - 27*s;
    std::string label{title};
    // The font snaps to native size above a seven-pixel cap height. Keep the compact list uniform.
    float size = s < 0.78f ? std::min(1.71f*s, 0.98f) : 1.71f*s;
    while (size > s && text_width(label, size) > text_width_limit) size *= 0.94f;
    const SDL_FPoint point{mouse_x_, mouse_y_};
    bool has_hover_sprite = false;
    if (audio_page_ == AudioPage::Speech || !hud_.texture("OPTION_BACKGROUND_LIST")) {
        const bool hover = enabled && SDL_PointInRectFloat(&point, &row);
        has_hover_sprite = hover && hud_.draw_icon("DIPLISTE_UNTERGRUND#1", row);
        if (!has_hover_sprite && !hud_.draw_icon("DIPLISTE_UNTERGRUND#0", row)) {
            draw_panel_button(row, {}, enabled, selected);
        }
    }
    if (!has_hover_sprite && enabled && (selected || SDL_PointInRectFloat(&point, &row))) {
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 220, 174, 76, selected ? 52 : 30);
        SDL_RenderFillRect(renderer_, &row);
    }
    label = fit_text(std::move(label), text_width_limit, size);
    draw_text(renderer_, row.x + 5*s, row.y + (row.h - kGlyph*size)/2, size, enabled ? kWhite : kGrey, label);
    if (!hud_.draw_icon(checked ? "OPTION_HACKERL#1" : "OPTION_HACKERL#0",
                        {row.x + row.w - 18*s, row.y + 2*s, 19*s, 18*s})) {
        draw_text(renderer_, row.x + row.w - 16*s, row.y + 7*s, s, enabled ? kGold : kGrey, checked ? "+" : "-");
    }
}

SDL_FRect MapView::music_play_button() const {
    const float s = layout_.scale;
    return {layout_.panel.x + 170*s, side_content_top() + 341*s, 51*s, 55*s};
}

MapView::SideList MapView::music_list() const {
    const auto& p = layout_.panel;
    const float s = layout_.scale;
    const float y = side_content_top() + 29*s;
    SideList list{};
    list.rows = 6;
    list.row_height = 28*s;
    list.area = {p.x + 29*s, y, 202*s, 6*list.row_height};
    list.previous = {p.x + 89*s, y - 22*s, 87*s, 20*s};
    list.next = {p.x + 90*s, y + list.area.h + 4*s, 84*s, 25*s};
    return list;
}

void MapView::open_music() {
    audio_page_ = AudioPage::Music;
    const int first = music_.normal_begin();
    const int count = music_.track_count();
    music_selection_ = -1;
    const int rows = music_list().rows;
    music_first_ = std::clamp(music_.selected() - rows/2, first, std::max(first, count - rows));
}

void MapView::draw_music() {
    draw_side_page("Music", kWhite);
    const auto list = music_list();
    const int end = std::min(music_first_ + list.rows, music_.track_count());
    const bool available = music_.available();
    const bool can_play = available && playing_scenario();
    const SDL_FPoint point{mouse_x_, mouse_y_};
    const auto scroller = [&](SDL_FRect r, const char* label, int base, bool enabled) {
        const bool hover = enabled && SDL_PointInRectFloat(&point, &r);
        if (!hud_.draw_icon("OPTION_SCROLLER#" + std::to_string(base + (hover ? 1 : 0)), r)) {
            draw_panel_button(r, label, enabled);
        }
    };
    scroller(list.previous, "^", 0, music_first_ > music_.normal_begin());
    scroller(list.next, "v", 2, end < music_.track_count());
    for (int i = music_first_; i < end; ++i) {
        const auto& a = list.area;
        draw_audio_row({a.x, a.y + (i - music_first_)*list.row_height, a.w, list.row_height},
                       music_.title(i), available, music_.in_playlist(i), i == music_selection_);
    }
    draw_audio_slider(music_.volume(), available);
    const auto play = music_play_button();
    const bool hover = can_play && SDL_PointInRectFloat(&point, &play);
    const int preview = music_selection_ >= 0 ? music_selection_ : music_first_;
    if (!hud_.draw_icon(hover ? "OPTION_MUSIKICONS#1" : "OPTION_MUSIKICONS#0", play)) {
        draw_panel_button(play, "Play", can_play);
    }
    const float s = layout_.scale;
    if (hover) draw_text(renderer_, play.x - 21*s, play.y + play.h, s, kWhite,
                         music_.previewing(preview) ? "Pause song" : "Play song");
    if (!available) draw_text(renderer_, list.area.x + 5*s, list.area.y + 8*s, s, kGrey,
                              music_.track_count() == 0 ? "No local music found" : "Audio unavailable");
}

bool MapView::handle_music(const SDL_Event& event) {
    if (!hud_active()) return false;
    const auto list = music_list();
    const int count = music_.track_count();
    const int first = music_.normal_begin();
    const auto scroll = [&](int delta) {
        music_first_ = std::clamp(music_first_ + delta, first, std::max(first, count - list.rows));
    };
    if (event.type == SDL_EVENT_KEY_DOWN) {
        if (event.key.key == SDLK_ESCAPE) {
            if (!event.key.repeat) close_audio_page();
            return true;
        }
        if (event.key.key == SDLK_PAGEUP || event.key.key == SDLK_PAGEDOWN) {
            scroll(event.key.key == SDLK_PAGEUP ? -list.rows : list.rows);
            return true;
        }
    }
    if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        const SDL_FPoint point{event.wheel.mouse_x, event.wheel.mouse_y};
        if (SDL_PointInRectFloat(&point, &layout_.panel) || over_option_tabs(point)) {
            scroll(-event.wheel.integer_y);
            return true;
        }
    }
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN) return false;
    mouse_x_ = event.button.x;
    mouse_y_ = event.button.y;
    const SDL_FPoint point{mouse_x_, mouse_y_};
    if (point.y < side_content_top() || !SDL_PointInRectFloat(&point, &layout_.panel)) return false;
    if (event.button.button != SDL_BUTTON_LEFT || !music_.available()) return true;
    const auto hit = [&](const SDL_FRect& button) { return SDL_PointInRectFloat(&point, &button); };
    if (hit(list.previous) || hit(list.next)) {
        scroll(hit(list.previous) ? -list.rows : list.rows);
    } else if (playing_scenario() && hit(music_play_button())) {
        const int song = music_selection_ >= 0 ? music_selection_ : music_first_;
        if (music_.previewing(song)) music_.pause_preview();
        else music_.select(song);
    } else if (hit(list.area)) {
        const int row = music_first_ + static_cast<int>((point.y - list.area.y)/list.row_height);
        if (row < count) {
            if (point.x >= list.area.x + list.area.w - 23*layout_.scale) {
                music_.toggle_track(row);
                preferences_changed();
            }
            else music_selection_ = row;
        }
    }
    return true;
}

}  // namespace a1503::app
