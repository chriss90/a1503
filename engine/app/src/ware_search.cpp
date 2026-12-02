// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>

namespace a1503::app {

namespace {

void erase_last_utf8(std::string& text) {
    if (text.empty()) return;
    auto index = text.size() - 1;
    while (index && (static_cast<unsigned char>(text[index]) & 0xc0) == 0x80) --index;
    text.resize(index);
}

bool contains(SDL_FRect rect, float x, float y) {
    const SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &rect);
}

}  // namespace

SDL_FRect MapView::city_ware_search_control(int control) const {
    const float s = layout_.scale;
    const float left = layout_.panel.x + 12*s;
    const float width = layout_.panel.w - 24*s;
    const float top = side_content_top() + (city_page_ == CityPage::Trade ? 200 : 128)*s;
    if (control == 0) return {left, top, 90*s, 26*s};
    if (control == 2) return {left + width - 20*s, top, 20*s, 26*s};
    return {left + 96*s, top, width - 122*s, 26*s};
}

bool MapView::city_ware_matches(int ware) const {
    const auto first = city_ware_query_.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return true;
    const auto last = city_ware_query_.find_last_not_of(" \t\r\n");
    const auto query = city_ware_query_.substr(first, last - first + 1);
    return SDL_strcasestr(city_ware_name(ware).c_str(), query.c_str()) != nullptr;
}

void MapView::finish_city_ware_search() {
    if (city_ware_searching_) SDL_StopTextInput(window_);
    city_ware_searching_ = false;
    city_ware_query_selected_ = false;
}

void MapView::change_city_ware_query() {
    city_ware_first_ = 0;
    const auto wares = city_wares();
    if (std::ranges::find(wares, city_ware_) == wares.end()) city_ware_ = -1;
    reveal_city_ware();
}

void MapView::append_city_ware_query(std::string_view text) {
    std::string cleaned;
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte == '\n' || byte == '\r' || byte == '\t') cleaned += ' ';
        else if (byte >= 32 && byte != 127) cleaned += static_cast<char>(byte);
    }
    if (cleaned.empty()) return;
    const auto size = city_ware_query_selected_ ? 0 : city_ware_query_.size();
    // Reject the whole text commit rather than splitting a UTF-8 character.
    if (cleaned.size() > 128 - std::min<std::size_t>(128, size)) return;
    if (city_ware_query_selected_) city_ware_query_.clear();
    city_ware_query_selected_ = false;
    city_ware_query_ += cleaned;
    change_city_ware_query();
}

void MapView::draw_city_ware_search() {
    constexpr std::array orders{"Game", "Name", "Stock", "Trading"};
    draw_panel_button(city_ware_search_control(0), "Order: " + std::string(orders[static_cast<std::size_t>(city_ware_sort_)]));
    const auto rect = city_ware_search_control(1);
    draw_panel_button(rect, "", true, city_ware_searching_);
    if (city_ware_searching_ && city_ware_query_selected_) {
        const SDL_FRect selected{rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4};
        SDL_SetRenderDrawColor(renderer_, 108, 88, 42, 255);
        SDL_RenderFillRect(renderer_, &selected);
    }
    const float ts = .9f*layout_.scale;
    std::string label = city_ware_query_;
    if (city_ware_searching_) label += "|";
    else if (label.empty()) label = "Find...";
    while (!label.empty() && text_width(label, ts) > rect.w - 8*layout_.scale) {
        std::size_t bytes = 1;
        while (bytes < label.size() && (static_cast<unsigned char>(label[bytes]) & 0xc0) == 0x80) ++bytes;
        label.erase(0, bytes);
    }
    draw_text(renderer_, rect.x + 4*layout_.scale, rect.y + 8*layout_.scale, ts, kWhite, label);
    draw_panel_button(city_ware_search_control(2), "x", !city_ware_query_.empty());
    if (city_ware_searching_) {
        const SDL_Rect area{static_cast<int>(rect.x), static_cast<int>(rect.y), static_cast<int>(rect.w), static_cast<int>(rect.h)};
        SDL_SetTextInputArea(window_, &area, 0);
    }
}

bool MapView::handle_city_ware_search(const SDL_Event& event) {
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) city_ware_escape_held_ = false;
    if (event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE && city_ware_escape_held_) {
        city_ware_escape_held_ = false;
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && city_ware_escape_held_) return true;
    const bool available = city_panel_visible() && (city_page_ == CityPage::Warehouse || city_page_ == CityPage::Trade);
    if (!available) { finish_city_ware_search(); return false; }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) { finish_city_ware_search(); return false; }
    const auto begin = [&] {
        city_ware_searching_ = SDL_StartTextInput(window_);
        city_ware_query_selected_ = false;
    };
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        mouse_x_ = event.button.x;
        mouse_y_ = event.button.y;
        if (event.button.button == SDL_BUTTON_LEFT) {
            if (contains(city_ware_search_control(1), event.button.x, event.button.y)) { begin(); return true; }
            if (contains(city_ware_search_control(2), event.button.x, event.button.y)) {
                city_ware_query_.clear(); city_ware_query_selected_ = false; change_city_ware_query(); return true;
            }
            if (contains(city_ware_search_control(0), event.button.x, event.button.y)) {
                finish_city_ware_search();
                city_ware_sort_ = (city_ware_sort_ + 1)%4;
                city_ware_first_ = 0; reveal_city_ware(); return true;
            }
        }
        finish_city_ware_search();
        return false;
    }
    if (event.type == SDL_EVENT_TEXT_INPUT && city_ware_searching_) { append_city_ware_query(event.text.text); return true; }
    if (event.type == SDL_EVENT_TEXT_EDITING && city_ware_searching_) return true;
    if (event.type != SDL_EVENT_KEY_DOWN) return false;
    const auto key = event.key.key;
    const bool command = (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    if (command && key == SDLK_F && contains(layout_.panel, mouse_x_, mouse_y_)) {
        if (!event.key.repeat) begin();
        return true;
    }
    if (!city_ware_searching_) {
        if (key == SDLK_ESCAPE && !city_ware_query_.empty() && contains(layout_.panel, mouse_x_, mouse_y_)) {
            city_ware_query_.clear(); change_city_ware_query(); city_ware_escape_held_ = true; return true;
        }
        return false;
    }
    if (key == SDLK_ESCAPE) {
        city_ware_query_.clear(); change_city_ware_query(); finish_city_ware_search(); city_ware_escape_held_ = true; return true;
    }
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_TAB) {
        const auto wares = city_wares();
        if (city_ware_ < 0 && !wares.empty()) city_ware_ = wares.front();
        reveal_city_ware(); finish_city_ware_search(); return true;
    }
    if (command && key == SDLK_A) { city_ware_query_selected_ = true; return true; }
    if (command && (key == SDLK_C || key == SDLK_X)) {
        SDL_SetClipboardText(city_ware_query_.c_str());
        if (key == SDLK_X) { city_ware_query_.clear(); change_city_ware_query(); }
        city_ware_query_selected_ = false; return true;
    }
    if (command && key == SDLK_V) {
        if (char* pasted = SDL_GetClipboardText()) { append_city_ware_query(pasted); SDL_free(pasted); }
        return true;
    }
    if (key == SDLK_BACKSPACE) {
        if (command || city_ware_query_selected_) city_ware_query_.clear();
        else erase_last_utf8(city_ware_query_);
        city_ware_query_selected_ = false; change_city_ware_query(); return true;
    }
    if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_HOME || key == SDLK_END || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)
        handle_city_ware_keys(event);
    // While typing, ordinary game shortcuts belong to the search field.
    return true;
}

}  // namespace a1503::app
