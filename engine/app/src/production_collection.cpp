// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>

namespace a1503::app {

std::optional<std::tuple<int, int, int>> MapView::production_collection_depot(const assets::IslandObject& site, int line) const {
    if (!owns_city(selected_city_) || line < 0 || line > 1) return std::nullopt;
    const int island = cities_[static_cast<std::size_t>(selected_city_)].island;
    std::optional<std::tuple<int, int, int>> result;
    for (const auto& [depot, cart] : economy_.collection_carts) {
        if (std::get<0>(depot) != island || cart.delivery_second <= economy_.seconds ||
            cart.producer != std::tuple{site.x, site.y, static_cast<int>(site.id), line != 0}) continue;
        if (!result || cart.delivery_second < economy_.collection_carts.at(*result).delivery_second) result = depot;
    }
    return result;
}

std::string MapView::production_collection_text(const assets::IslandObject& site, int line) const {
    if (line < 0 || line > 1) return {};
    const auto state = site.collection_state[static_cast<std::size_t>(line)];
    if (state == assets::CollectionState::CartEnRoute) {
        if (const auto depot = production_collection_depot(site, line))
            return "Collection ETA " + std::to_string(economy_.collection_carts.at(*depot).delivery_second - economy_.seconds) + " s";
    }
    return assets::collection_state_name(state);
}

SDL_FRect MapView::production_collection_button(int line) const {
    const auto card = production_detail_card(line);
    const float s = layout_.scale;
    return {card.x + 5*s, card.y + 79*s, card.w - 10*s, 16*s};
}

bool MapView::toggle_production_collection(int line) {
    if (line < 0 || line > 1) return false;
    if (production_collection_line_ == line) { production_collection_line_ = -1; return true; }
    const auto* site = selected_production_site();
    if (!site) return false;
    const auto depot = production_collection_depot(*site, line);
    if (!depot) return false;
    const auto& route = economy_.collection_carts.at(*depot).route;
    if (route.size() < 2) return false;
    const int index = std::get<0>(*depot);
    if (index < 0 || static_cast<std::size_t>(index) >= islands_.size()) return false;
    const auto& island = islands_[static_cast<std::size_t>(index)];
    int x0 = route.front().x, x1 = x0, y0 = route.front().y, y1 = y0;
    for (const auto& stop : route) {
        x0 = std::min(x0, stop.x); x1 = std::max(x1, stop.x);
        y0 = std::min(y0, stop.y); y1 = std::max(y1, stop.y);
    }
    production_collection_line_ = line;
    camera_.center = {static_cast<float>(island.x) + static_cast<float>(x0 + x1 + 1)/2,
                      static_cast<float>(island.y) + static_cast<float>(y0 + y1 + 1)/2};
    update_hover_at_mouse();
    return true;
}

void MapView::draw_production_collection(float lift) {
    if (!hud_active() || !city_panel_visible() || city_page_ != CityPage::Production ||
        !production_details_ || production_resource_line_ >= 0 || production_collection_line_ < 0) return;
    const auto* site = selected_production_site();
    if (!site) return;
    const auto depot = production_collection_depot(*site, production_collection_line_);
    if (!depot) return;
    const auto& route = economy_.collection_carts.at(*depot).route;
    if (route.size() < 2) return;
    const int index = std::get<0>(*depot);
    if (index < 0 || static_cast<std::size_t>(index) >= islands_.size()) return;
    const auto& island = islands_[static_cast<std::size_t>(index)];
    std::vector<SDL_FPoint> points;
    points.reserve(route.size());
    for (const auto& stop : route) {
        const auto point = camera_.to_screen(static_cast<float>(island.x + stop.x) + 0.5f,
                                            static_cast<float>(island.y + stop.y) + 0.5f,
                                            camera_.isometric ? static_cast<float>(stop.height)*lift : 0);
        points.push_back({point.x, point.y});
    }
    SDL_SetRenderDrawColor(renderer_, kGold.r, kGold.g, kGold.b, 230);
    SDL_RenderLines(renderer_, points.data(), static_cast<int>(points.size()));
    const float radius = 3*layout_.scale;
    for (const auto& point : {points.front(), points.back()}) {
        const SDL_FRect marker{point.x - radius, point.y - radius, radius*2, radius*2};
        SDL_RenderFillRect(renderer_, &marker);
    }
}

}  // namespace a1503::app
