// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>

namespace a1503::app {

MapView::CityWareStamp MapView::city_ware_view_stamp() const {
    return {selected_city_, city_page_, city_ware_filter_, city_ware_sort_, city_ware_query_};
}

const std::string& MapView::city_ware_name(int ware) const {
    static const std::string unknown;
    if (ware < 0 || static_cast<std::size_t>(ware) >= ware_types_.size()) return unknown;
    const auto index = static_cast<std::size_t>(ware);
    return index < ware_names_.size() ? ware_names_[index] : ware_types_[index];
}

std::vector<int> MapView::city_wares() const {
    std::vector<int> result;
    const auto* city = selected_city_ >= 0 && static_cast<std::size_t>(selected_city_) < cities_.size() ?
        &cities_[static_cast<std::size_t>(selected_city_)] : nullptr;
    const bool own = owns_city(selected_city_);
    const auto trading = [&](int ware) {
        if (!city) return false;
        if (own) return city->buying.contains(ware) || city->selling.contains(ware);
        const auto offers = [&](const auto& entries) {
            return std::ranges::any_of(entries, [&](const auto& entry) { return entry.ware == ware; });
        };
        return offers(city->buys) || offers(city->sells);
    };
    const auto stock = [&](int ware) {
        return city && static_cast<std::size_t>(ware) < city->stock.size() ? city->stock[static_cast<std::size_t>(ware)] : 0;
    };
    for (std::size_t i = 0; i < ware_types_.size(); ++i) {
        if (ware_types_[i] == "UNUSED") continue;
        const int ware = static_cast<int>(i);
        if (!city_ware_matches(ware)) continue;
        if (city && city_page_ == CityPage::Warehouse) {
            if (city_ware_filter_ == CityWareFilter::Stock && stock(ware) <= 0) continue;
            if (city_ware_filter_ == CityWareFilter::Trade && !trading(ware)) continue;
        }
        result.push_back(ware);
    }
    if (city_ware_sort_ > 0) std::stable_sort(result.begin(), result.end(), [&](int a, int b) {
        if (city_ware_sort_ == 2 && stock(a) != stock(b)) return stock(a) > stock(b);
        if (city_ware_sort_ == 3 && trading(a) != trading(b)) return trading(a);
        const int comparison = SDL_strcasecmp(city_ware_name(a).c_str(), city_ware_name(b).c_str());
        return comparison ? comparison < 0 : a < b;
    });
    return result;
}

SDL_FRect MapView::city_ware_chain_button(bool consumers) const {
    const float s = layout_.scale;
    const float width = (layout_.panel.w - 30*s)/2;
    const float top = side_content_top() + (city_page_ == CityPage::Trade ? 165 : 94)*s;
    return {layout_.panel.x + 12*s + (consumers ? width + 6*s : 0), top, width, 26*s};
}

bool MapView::open_production_chain(int ware, bool consumers) {
    if (!owns_city(selected_city_) || ware < 0 || static_cast<std::size_t>(ware) >= ware_types_.size() ||
        ware_types_[static_cast<std::size_t>(ware)] == "UNUSED") return false;
    finish_city_ware_search();
    if (!city_ware_matches(ware)) city_ware_query_.clear();
    city_ware_filter_ = CityWareFilter::All;
    city_ware_first_ = 0;
    city_ware_ = ware;
    city_ware_drawn_stamp_.reset();
    city_page_ = CityPage::Production;
    production_ware_filter_ = ware;
    production_consumers_ = consumers;
    production_details_ = false;
    production_resource_line_ = -1;
    production_collection_line_ = -1;
    production_filter_ = 0;
    production_problems_only_ = false;
    production_first_ = 0;
    production_cursor_.reset();
    return true;
}

void MapView::reveal_city_ware() {
    const auto wares = city_wares();
    const auto found = std::ranges::find(wares, city_ware_);
    const auto list = city_ware_list();
    const int last = std::max(0, static_cast<int>(wares.size()) - list.rows);
    city_ware_first_ = std::clamp(city_ware_first_, 0, last);
    if (found == wares.end() || list.rows == 0) return;
    const int row = static_cast<int>(found - wares.begin());
    if (row < city_ware_first_) city_ware_first_ = row;
    else if (row >= city_ware_first_ + list.rows) city_ware_first_ = std::min(last, row - list.rows + 1);
}

bool MapView::open_city_ware(int ware, bool trade, bool keep_query) {
    if (selected_city_ < 0 || static_cast<std::size_t>(selected_city_) >= cities_.size() || ware < 0 ||
        static_cast<std::size_t>(ware) >= ware_types_.size() || ware_types_[static_cast<std::size_t>(ware)] == "UNUSED") return false;
    finish_city_ware_search();
    if (!keep_query) city_ware_query_.clear();
    city_ware_drawn_stamp_.reset();
    city_page_ = trade ? CityPage::Trade : CityPage::Warehouse;
    city_ware_filter_ = CityWareFilter::All;
    city_ware_ = ware;
    reveal_city_ware();
    return true;
}

bool MapView::handle_city_ware_keys(const SDL_Event& event) {
    const auto key = event.key.key;
    const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    if (!enter && key != SDLK_UP && key != SDLK_DOWN && key != SDLK_HOME && key != SDLK_END &&
        key != SDLK_PAGEUP && key != SDLK_PAGEDOWN) return false;
    const auto wares = city_wares();
    const auto list = city_ware_list();
    if (wares.empty() || !list.rows) return true;
    const auto found = std::ranges::find(wares, city_ware_);
    if (enter) {
        if (!event.key.repeat && found != wares.end()) open_city_ware(city_ware_, city_page_ != CityPage::Trade, true);
        return true;
    }
    const int count = static_cast<int>(wares.size());
    int selected = found == wares.end() ? 0 : static_cast<int>(found - wares.begin());
    const int delta = key == SDLK_UP ? -1 : key == SDLK_DOWN ? 1 : key == SDLK_PAGEUP ? -list.rows : list.rows;
    if (key == SDLK_HOME) selected = 0;
    else if (key == SDLK_END) selected = count - 1;
    else if (found != wares.end()) selected = std::clamp(selected + delta, 0, count - 1);
    city_ware_ = wares[static_cast<std::size_t>(selected)];
    reveal_city_ware();
    return true;
}

}  // namespace a1503::app
