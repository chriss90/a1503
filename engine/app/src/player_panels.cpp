// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include "a1503/assets/ships.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <limits>

namespace a1503::app {

namespace {

long long stock_tons(const assets::City& city, const std::vector<std::string>& wares) {
    long long total = 0;
    for (std::size_t i = 0; i < std::min(city.stock.size(), wares.size()); ++i) {
        if (wares[i] != "UNUSED") total += city.stock[i];
    }
    return total;
}

}  // namespace

SDL_FRect MapView::player_page_button(int index) const {
    return city_filter_button(index);
}

SDL_FRect MapView::player_tab(int index) const {
    const float s = layout_.scale;
    const float width = (layout_.panel.w - 32*s)/3;
    return {layout_.panel.x + (12 + index*4)*s + index*width, side_content_top() + 6*s, width, 26*s};
}

MapView::SideList MapView::player_list() const {
    return side_list(side_content_top() + (player_page_ == PlayerPage::Fleet ? 132 : 104)*layout_.scale, 44*layout_.scale);
}

double MapView::city_population(int city) {
    double population = 0;
    for (const auto& group : assets::city_people(economy_, world(), object_lookup(), city)) population += group.inhabitants;
    return population;
}

std::vector<int> MapView::player_entries() {
    std::vector<int> entries;
    const int human = human_player();
    if (human < 0) return entries;
    const int owner = players_[static_cast<std::size_t>(human)].number;
    if (player_page_ == PlayerPage::Cities) {
        for (std::size_t i = 0; i < cities_.size(); ++i) {
            if (cities_[i].player == owner) entries.push_back(static_cast<int>(i));
        }
        if (city_sort_ == 0) {
            std::ranges::stable_sort(entries, [&](int a, int b) { return cities_[static_cast<std::size_t>(a)].name < cities_[static_cast<std::size_t>(b)].name; });
        } else {
            // Compute values once so sorting does not repeat the population survey.
            std::map<int, double> values;
            for (const int index : entries) {
                const auto& city = cities_[static_cast<std::size_t>(index)];
                values[index] = city_sort_ == 1 ? city_population(index)
                    : static_cast<double>(stock_tons(city, ware_types_));
            }
            std::ranges::stable_sort(entries, [&](int a, int b) { return values.at(a) > values.at(b); });
        }
    } else if (player_page_ == PlayerPage::Fleet) {
        for (std::size_t i = 0; i < units_.size(); ++i) {
            const auto& ship = units_[i];
            if (ship.kind != assets::UnitKind::Ship || ship.player != owner || ship.holds <= 0) continue;
            const bool idle = ship.route.empty() && !ship.trade;
            const auto status = fleet_filter_ == 3 ? assets::ship_trade_status(world(), object_lookup(), static_cast<int>(i)) : std::nullopt;
            if ((fleet_filter_ == 1 && !idle) || (fleet_filter_ == 2 && !ship.trade) ||
                (fleet_filter_ == 3 && (!status || !status->attention)) ||
                (fleet_filter_ == 4 && (!ship.trade || (!ship.trade->paused && !ship.trade->pause_requested)))) continue;
            entries.push_back(static_cast<int>(i));
        }
        std::map<int, long long> values;
        for (const int index : entries) {
            const auto& ship = units_[static_cast<std::size_t>(index)];
            if (fleet_sort_ == 1) {
                long long cargo = 0;
                for (const auto& hold : ship.cargo) cargo += hold.tons;
                values[index] = -cargo;
            } else if (fleet_sort_ == 2) {
                const int eta = assets::ship_travel_seconds(ship, assets::ship_speed(world(), ship));
                values[index] = !ship.route.empty() && eta >= 0 ? eta : std::numeric_limits<long long>::max();
            } else if (fleet_sort_ == 3) {
                const auto status = assets::ship_trade_status(world(), object_lookup(), index);
                values[index] = status ? static_cast<int>(status->phase) : ship.route.empty() ? -2 : -1;
            }
        }
        std::ranges::sort(entries, [&](int a, int b) {
            if (fleet_sort_ != 0 && values.at(a) != values.at(b)) return values.at(a) < values.at(b);
            const int name = SDL_strcasecmp(units_[static_cast<std::size_t>(a)].name.c_str(), units_[static_cast<std::size_t>(b)].name.c_str());
            return name ? name < 0 : a < b;
        });
    }
    return entries;
}

void MapView::open_player_entry(int index) {
    if (player_page_ == PlayerPage::Cities) {
        if (!owns_city(index)) return;
    } else {
        const int human = human_player();
        if (player_page_ != PlayerPage::Fleet || human < 0 || index < 0 || static_cast<std::size_t>(index) >= units_.size()) return;
        const auto& ship = units_[static_cast<std::size_t>(index)];
        if (ship.kind != assets::UnitKind::Ship || ship.holds <= 0 || ship.player != players_[static_cast<std::size_t>(human)].number) return;
    }
    close_save_browser();
    trade_route_editor_.reset();
    selected_building_.reset();
    building_picture_.reset();
    house_details_ = false;
    build_message_.clear();
    if (player_page_ == PlayerPage::Cities) {
        if (!owns_city(index)) return;
        selected_unit_ = -1;
        select_city(index);
        const auto& city = cities_[static_cast<std::size_t>(index)];
        camera_.center = {static_cast<float>(city.x) + 0.5f, static_cast<float>(city.y) + 0.5f};
    } else {
        if (index < 0 || static_cast<std::size_t>(index) >= units_.size()) return;
        select_city(-1);
        selected_unit_ = index;
        ship_cargo_ = {};
        const auto& ship = units_[static_cast<std::size_t>(index)];
        camera_.center = {ship.x, ship.y};
    }
    side_tab_ = SideTab::Info;
}

void MapView::draw_player_page() {
    player_drawn_rows_.clear();
    player_drawn_stamp_.reset();
    const int human = human_player();
    const auto* player = human >= 0 ? &players_[static_cast<std::size_t>(human)] : nullptr;
    const std::string name = player ? (player->name.empty() ? player->alias : player->name) : "Player";
    draw_side_page(name, kWhite);
    constexpr std::array pages{"Balance", "Cities", "Fleet"};
    for (int i = 0; i < 3; ++i) draw_panel_button(player_tab(i), pages[static_cast<std::size_t>(i)], true, static_cast<int>(player_page_) == i);
    if (!player) return;
    if (player_page_ == PlayerPage::Balance) {
        draw_player_balance();
        return;
    }
    const float s = layout_.scale;
    if (player_page_ == PlayerPage::Cities) {
        constexpr std::array orders{"Name", "People", "Stock"};
        for (int i = 0; i < 3; ++i) draw_panel_button(player_page_button(i), orders[static_cast<std::size_t>(i)], true, city_sort_ == i);
    } else {
        constexpr std::array filters{"All", "Idle", "Routes"};
        for (int i = 0; i < 3; ++i) draw_panel_button(player_page_button(i), filters[static_cast<std::size_t>(i)], true, fleet_filter_ == i);
        draw_panel_button(fleet_control(0), "Attention", true, fleet_filter_ == 3);
        draw_panel_button(fleet_control(2), "Paused", true, fleet_filter_ == 4);
        constexpr std::array orders{"Name", "Cargo", "ETA", "State"};
        draw_panel_button(fleet_control(1), "Order: " + std::string(orders[static_cast<std::size_t>(fleet_sort_)]));
    }
    const auto entries = player_entries();
    sync_player_selection(entries);
    const auto list = player_list();
    const int count = static_cast<int>(entries.size());
    const auto page = static_cast<std::size_t>(player_page_);
    auto& first = player_first_[page];
    auto& selected = player_selected_[page];
    first = std::clamp(first, 0, std::max(0, count - list.rows));
    selected = count ? std::clamp(selected, 0, count - 1) : -1;
    const auto total = std::to_string(count) + (player_page_ == PlayerPage::Cities ? " cities" : " ships");
    draw_text(renderer_, list.area.x + (player_page_ == PlayerPage::Fleet ? list.area.w/2 + 4*s : 0),
              side_content_top() + (player_page_ == PlayerPage::Fleet ? 112 : 79)*s, s, kGold, total);
    player_drawn_stamp_ = std::tuple{player_page_, city_sort_, fleet_filter_, fleet_sort_};
    for (int row = first; row < std::min(count, first + list.rows); ++row) {
        const int index = entries[static_cast<std::size_t>(row)];
        const SDL_FRect rect{list.area.x, list.area.y + (row - first)*list.row_height, list.area.w, list.row_height - 3*s};
        if (auto* tile = hud_.texture(row == selected ? "DIPLISTE_UNTERGRUND#1" : "DIPLISTE_UNTERGRUND#0")) {
            SDL_RenderTexture(renderer_, tile, nullptr, &rect);
        } else draw_panel_button(rect, "", true, row == selected);
        player_drawn_rows_.emplace_back(rect, index);
        std::string title, detail;
        bool warning = false;
        if (player_page_ == PlayerPage::Cities) {
            const auto& city = cities_[static_cast<std::size_t>(index)];
            title = city.name.empty() ? "City " + std::to_string(city.number) : city.name;
            detail = std::to_string(std::llround(city_population(index))) + " people | " +
                std::to_string(stock_tons(city, ware_types_)) + " t stock";
        } else {
            const auto& ship = units_[static_cast<std::size_t>(index)];
            title = ship.name.empty() ? "Ship " + std::to_string(index + 1) : ship.name;
            const int cargo = std::accumulate(ship.cargo.begin(), ship.cargo.end(), 0,
                [](int sum, const auto& hold) { return sum + hold.tons; });
            detail = std::to_string(cargo) + "/" + std::to_string(assets::ship_capacity(ship)) + " t | ";
            if (const auto status = assets::ship_trade_status(world(), object_lookup(), index)) {
                detail += assets::ship_trade_phase_name(status->phase);
                warning = status->attention;
                if (warning) title = "! " + title;
            } else detail += ship.route.empty() ? "At anchor" : "Sailing";
            if (!ship.route.empty()) {
                const int eta = assets::ship_travel_seconds(ship, assets::ship_speed(world(), ship));
                if (eta >= 0) detail = std::to_string(cargo) + "/" + std::to_string(assets::ship_capacity(ship)) + " t | " +
                    (ship.trade && ship.trade->pause_requested ? "Stop in " : "ETA ") + std::to_string(eta) + " s";
            }
        }
        const float title_size = s < 0.78f ? std::min(1.71f*s, 0.98f) : 1.71f*s;
        const float detail_size = s < 0.78f ? std::min(1.45f*s, 0.98f) : 1.25f*s;
        draw_text(renderer_, rect.x + 5*s, rect.y + 5*s, title_size, warning ? kGold : kWhite, fit_text(title, rect.w - 10*s, title_size));
        draw_text(renderer_, rect.x + 5*s, rect.y + 24*s, detail_size, kGold, fit_text(detail, rect.w - 10*s, detail_size));
    }
    if (!count) draw_wrapped(list.area.x, list.area.y, list.area.w, s, kGrey,
                            player_page_ == PlayerPage::Cities ? "No cities founded" : "No ships match this filter");
    draw_panel_button(list.previous, "<", first > 0);
    draw_panel_button(list.next, ">", first + list.rows < count);
    const auto range = count ? std::to_string(first + 1) + "-" + std::to_string(std::min(count, first + list.rows)) + " / " + std::to_string(count) : "0 / 0";
    draw_text(renderer_, list.area.x + (list.area.w - text_width(range, s))/2, list.previous.y + 8*s, s, kWhite, range);
}

bool MapView::handle_player_panel(const SDL_Event& event) {
    if (!hud_active() || build_ || save_browser_ || audio_page_ != AudioPage::None || side_tab_ != SideTab::Player) return false;
    const auto hit = [](const SDL_FRect& rect, float x, float y) {
        const SDL_FPoint point{x, y};
        return SDL_PointInRectFloat(&point, &rect);
    };
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (!hit(layout_.panel, event.button.x, event.button.y) || event.button.y < side_content_top()) return false;
        mouse_x_ = event.button.x;
        mouse_y_ = event.button.y;
        if (event.button.button != SDL_BUTTON_LEFT && !(event.button.button == SDL_BUTTON_RIGHT &&
            player_page_ == PlayerPage::Fleet && hit(player_list().area, mouse_x_, mouse_y_))) return true;
        for (int i = 0; i < 3; ++i) {
            if (hit(player_tab(i), mouse_x_, mouse_y_)) {
                player_page_ = static_cast<PlayerPage>(i);
                player_drawn_stamp_.reset();
                return true;
            }
        }
        if (player_page_ == PlayerPage::Balance) return true;
        for (int i = 0; i < 3; ++i) {
            if (hit(player_page_button(i), mouse_x_, mouse_y_)) {
                if (player_page_ == PlayerPage::Cities) city_sort_ = i;
                else { fleet_filter_ = i; player_cursor_[static_cast<std::size_t>(player_page_)].reset(); }
                player_drawn_stamp_.reset();
                player_first_[static_cast<std::size_t>(player_page_)] = 0;
                player_selected_[static_cast<std::size_t>(player_page_)] = 0;
                return true;
            }
        }
        if (player_page_ == PlayerPage::Fleet) {
            for (int i = 0; i < 3; ++i) if (hit(fleet_control(i), mouse_x_, mouse_y_)) {
                if (i != 1) {
                    const int filter = i == 0 ? 3 : 4;
                    fleet_filter_ = fleet_filter_ == filter ? 0 : filter;
                    player_cursor_[static_cast<std::size_t>(player_page_)].reset();
                } else fleet_sort_ = (fleet_sort_ + 1)%4;
                player_first_[static_cast<std::size_t>(player_page_)] = 0;
                player_drawn_stamp_.reset();
                return true;
            }
        }
    }
    const auto entries = player_entries();
    sync_player_selection(entries);
    const int count = static_cast<int>(entries.size());
    const auto list = player_list();
    const auto page = static_cast<std::size_t>(player_page_);
    auto& first = player_first_[page];
    auto& selected = player_selected_[page];
    const int last = std::max(0, count - list.rows);
    first = std::clamp(first, 0, last);
    if (event.type == SDL_EVENT_MOUSE_WHEEL && hit(layout_.panel, event.wheel.mouse_x, event.wheel.mouse_y)) {
        first = std::clamp(first - event.wheel.integer_y, 0, last);
        player_drawn_stamp_.reset();
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && player_page_ != PlayerPage::Balance &&
        hit(layout_.panel, mouse_x_, mouse_y_)) {
        const auto key = event.key.key;
        if (key == SDLK_SPACE && player_page_ == PlayerPage::Fleet) {
            if (!event.key.repeat && count && selected >= 0 && selected < count) open_player_route(entries[static_cast<std::size_t>(selected)]);
            return true;
        }
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            if (!event.key.repeat && count && selected >= 0 && selected < count) open_player_entry(entries[static_cast<std::size_t>(selected)]);
            return true;
        }
        if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN || key == SDLK_HOME || key == SDLK_END) {
            if (!count || !list.rows) return true;
            const int delta = key == SDLK_UP ? -1 : key == SDLK_DOWN ? 1 : key == SDLK_PAGEUP ? -list.rows : list.rows;
            selected = key == SDLK_HOME ? 0 : key == SDLK_END ? count - 1 : std::clamp(selected + delta, 0, count - 1);
            player_cursor_[page] = entries[static_cast<std::size_t>(selected)];
            first = std::clamp(first, std::max(0, selected - list.rows + 1), std::min(selected, last));
            player_drawn_stamp_.reset();
            return true;
        }
    }
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN || player_page_ == PlayerPage::Balance) return false;
    const float x = event.button.x, y = event.button.y;
    if (!hit(layout_.panel, x, y) || y < side_content_top()) return false;
    if (hit(list.previous, x, y) || hit(list.next, x, y)) {
        first = std::clamp(first + (hit(list.previous, x, y) ? -list.rows : list.rows), 0, last);
        player_drawn_stamp_.reset();
    } else if (hit(list.area, x, y)) {
        const auto stamp = std::tuple{player_page_, city_sort_, fleet_filter_, fleet_sort_};
        if (player_drawn_stamp_ != stamp) return true;
        for (const auto& [rect, index] : player_drawn_rows_) if (hit(rect, x, y)) {
            player_cursor_[page] = index;
            if (event.button.button == SDL_BUTTON_RIGHT) open_player_route(index);
            else open_player_entry(index);
            break;
        }
    }
    return true;
}

void MapView::open_player_route(int index) {
    open_player_entry(index);
    if (side_tab_ != SideTab::Info || selected_unit_ != index || !owns_selected_ship()) return;
    const auto button = ship_route_row(0);
    click_ship_trade_route(button.x + button.w/2, button.y + button.h/2);
}

SDL_FRect MapView::fleet_control(int index) const {
    const float s = layout_.scale;
    const float width = (layout_.panel.w - 28*s)/2;
    if (index == 2) return {layout_.panel.x + 12*s, side_content_top()+105*s, width, 21*s};
    return {layout_.panel.x + 12*s + index*(width+4*s), side_content_top()+77*s, width, 23*s};
}

void MapView::sync_player_selection(const std::vector<int>& entries) {
    const auto page = static_cast<std::size_t>(player_page_);
    if (player_page_ == PlayerPage::Balance) return;
    auto& cursor = player_cursor_[page];
    auto& selected = player_selected_[page];
    const int before = selected;
    const auto found = cursor ? std::ranges::find(entries, *cursor) : entries.end();
    selected = found != entries.end() ? static_cast<int>(found - entries.begin()) :
        entries.empty() ? -1 : std::clamp(selected, 0, static_cast<int>(entries.size())-1);
    cursor = selected >= 0 ? std::optional{entries[static_cast<std::size_t>(selected)]} : std::nullopt;
    if (selected >= 0 && selected != before) {
        const auto list = player_list();
        const int last = std::max(0, static_cast<int>(entries.size())-list.rows);
        player_first_[page] = std::clamp(player_first_[page], std::max(0, selected-list.rows+1), std::min(selected, last));
    }
}

}  // namespace a1503::app
