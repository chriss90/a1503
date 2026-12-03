// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include "a1503/assets/ships.hpp"

#include <algorithm>
#include <numeric>

namespace a1503::app {

namespace {

bool contains(SDL_FRect rect, float x, float y) {
    const SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &rect);
}

}  // namespace

bool MapView::ship_cargo_visible() const {
    return hud_active() && !build_ && side_tab_ == SideTab::Info && !trade_route_editor_ &&
           selected_unit_ >= 0 && static_cast<std::size_t>(selected_unit_) < units_.size();
}

int MapView::ship_cargo_dock() {
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    return unit.trade && unit.trade->in_transit > 0 ? -1 : assets::docked_city(world(), object_lookup(), selected_unit_);
}

SDL_FRect MapView::ship_cargo_tab(bool warehouse) const {
    const auto& panel = layout_.panel;
    const float s = layout_.scale, w = (panel.w - 28 * s) / 2;
    return {panel.x + 12 * s + (warehouse ? w + 4 * s : 0), side_content_top() + (owns_selected_ship() ? 42 : 6) * s,
            w, 26 * s};
}

MapView::SideList MapView::ship_cargo_list() const {
    return side_list(ship_cargo_tab(false).y + 110 * layout_.scale, 32 * layout_.scale);
}

void MapView::scroll_ship_cargo_rows(int delta) {
    auto& first = ship_cargo_.first();
    const int next = std::clamp(first + delta, 0, std::max(0, ship_cargo_.count - ship_cargo_list().rows));
    if (next == first) return;
    first = next;
    ship_cargo_.transfer_rows.clear();
}

bool MapView::scroll_ship_cargo(float x, float y, int steps) {
    if (!ship_cargo_visible() || !contains(layout_.panel, x, y)) return false;
    scroll_ship_cargo_rows(-steps);
    return true;
}

bool MapView::click_ship_trade(float x, float y, bool right) {
    if (!ship_cargo_visible()) return false;
    auto& cargo = ship_cargo_;
    if (!right) {
        if (contains(ship_cargo_tab(false), x, y) || contains(ship_cargo_tab(true), x, y)) {
            const bool warehouse = contains(ship_cargo_tab(true), x, y);
            if ((!warehouse || ship_cargo_dock() >= 0) && warehouse != cargo.warehouse) {
                cargo.warehouse = warehouse;
                cargo.transfer_rows.clear();
            }
            return true;
        }
        const auto list = ship_cargo_list();
        if (contains(list.previous, x, y) || contains(list.next, x, y)) {
            scroll_ship_cargo_rows(contains(list.next, x, y) ? list.rows : -list.rows);
            return true;
        }
    }
    const int dock = ship_cargo_dock();
    if (dock < 0 || dock != cargo.dock) return false;
    for (const auto& [rect, ware] : cargo.transfer_rows) {
        if (!contains(rect, x, y)) continue;
        const auto modifiers = SDL_GetModState();
        const auto& ship = units_[static_cast<std::size_t>(selected_unit_)];
        const int limit = modifiers & SDL_KMOD_CTRL ? 1 : modifiers & SDL_KMOD_SHIFT
            ? assets::ship_capacity(ship) : right ? assets::kHoldTons : 10;
        const int moved = cargo.warehouse ? assets::load(world(), object_lookup(), selected_unit_, ware, limit)
                                          : assets::unload(world(), object_lookup(), selected_unit_, ware, limit);
        if (!moved) {
            build_message_ = cargo.warehouse ? "No stock or free space" : "Nothing to unload";
            return true;
        }
        const auto w = static_cast<std::size_t>(ware);
        const std::string name = w < ware_names_.size() ? ware_names_[w] : "ware";
        build_message_ = (cargo.warehouse ? "Loaded " : "Unloaded ") + std::to_string(moved) + " t " + name;
        log_wait();
        assets::Action action;
        action.kind = cargo.warehouse ? assets::Action::Kind::Load : assets::Action::Kind::Unload;
        action.unit = selected_unit_;
        action.ware = ware;
        action.keep = moved;
        actions_.push_back(action);
        summarise_cities();
        if (save_path_) save_game(*save_path_);
        return true;
    }
    return false;
}

void MapView::draw_ship_page() {
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    const auto owner = std::ranges::find(players_, unit.player, &assets::Player::number);
    const int colour_index = owner == players_.end() ? std::max(0, unit.player) : owner->colour_or_default();
    const auto& colour = assets::kPlayerColours[static_cast<std::size_t>(colour_index) % assets::kPlayerColours.size()];
    draw_side_page(ship_name_edit_ ? ship_name_edit_->text + "|" : unit.name.empty() ? "Ship" : unit.name, {colour.r, colour.g, colour.b, 255});
    auto& cargo = ship_cargo_;
    cargo.transfer_rows.clear();
    if (owns_selected_ship()) {
        if (trade_route_editor_) {
            draw_ship_trade_route(unit);
            return;
        }
        draw_panel_button(ship_route_button(), unit.trade ? "Trade route active" : "Trade route");
        if (ship_orders_available()) {
            const bool sure = overboard_confirm_ == selected_unit_;
            draw_panel_button(ship_overboard_button(), sure ? "Sure?" : "Overboard", !unit.trade && !unit.cargo.empty(), sure);
        }
    }
    const int dock = ship_cargo_dock();
    if (dock != cargo.dock) {
        cargo.first_ware = 0;
        cargo.dock = dock;
    }
    if (dock < 0) cargo.warehouse = false;
    draw_panel_button(ship_cargo_tab(false), "Cargo", true, !cargo.warehouse);
    draw_panel_button(ship_cargo_tab(true), "Warehouse", dock >= 0, cargo.warehouse);

    const float s = layout_.scale;
    const auto list = ship_cargo_list();
    const float top = ship_cargo_tab(false).y;
    const float x = list.area.x, width = list.area.w;
    const auto heading = [&](float y, const std::string& label, SDL_Color ink) {
        draw_text(renderer_, x, top + y * s, 0.95f * s, ink, fit_text(label, width, 0.95f * s));
    };
    if (dock >= 0) {
        heading(35, "At " + cities_[static_cast<std::size_t>(dock)].name, kGold);
    } else if (!unit.route.empty()) {
        const auto& end = unit.route.back();
        heading(35, "Sailing to " + std::to_string(static_cast<int>(end.x)) + ", " + std::to_string(static_cast<int>(end.y)), kWhite);
    } else {
        heading(35, "At anchor", kWhite);
    }
    const int holds = std::max(unit.holds, static_cast<int>(unit.cargo.size()));
    const int tons = std::accumulate(unit.cargo.begin(), unit.cargo.end(), 0, [](int total, const auto& hold) { return total + hold.tons; });
    heading(52, std::to_string(unit.cargo.size()) + " / " + std::to_string(holds) + " holds   " +
            std::to_string(tons) + " / " + std::to_string(assets::ship_capacity(unit)) + " t", kWhite);
    if (dock >= 0) heading(70, cargo.warehouse ? "Load: left 10 t, right 50 t" : "Unload: left 10 t, right 50 t", kWhite);
    else if (unit.trade && unit.trade->in_transit > 0 && unit.route.empty()) heading(70, "Cargo assigned to trade route", kWhite);
    else if (owns_selected_ship() && unit.route.empty()) heading(70, "Right-click water to sail", kWhite);
    else if (!owns_selected_ship() && owner != players_.end()) {
        heading(70, owner->name.empty() ? owner->alias : owner->name, kWhite);
    }
    if (dock >= 0) heading(100, "Ctrl: 1 t | Shift: all", kGrey);
    else if (owns_selected_ship() && !unit.route.empty()) {
        const int seconds = assets::ship_travel_seconds(unit, assets::ship_speed(world(), unit));
        // The lines between the holds and the list are free while sailing.
        const float size = s < 0.78f ? std::min(1.6f*s, 0.98f) : 1.45f*s;
        std::string eta = "ETA " + std::to_string(seconds) + " s";
        if (economy_.economy_rules >= assets::EconomyRules::ShipSpeeds) {
            eta += " | speed " + std::to_string(std::lround(100 * assets::cargo_speed_factor(unit))) + "%";
        }
        if (seconds >= 0) draw_text(renderer_, x, top + 67*s, size, kWhite, fit_text(eta, width, size));
    }
    if (dock < 0 && unit.route.empty() && ship_orders_available()) {
        heading(100, ship_name_edit_ ? "Enter: rename | Esc: cancel" : "Click the name to rename", kGrey);
    }
    if (!build_message_.empty()) {
        heading(86, build_message_, kGold);
    } else if (owns_selected_ship() && std::ranges::none_of(cities_, [&](const assets::City& city) { return city.player == unit.player; })) {
        heading(86, "Build a warehouse at a free shore", kGold);
    }

    std::vector<assets::Unit::Hold> rows;
    if (cargo.warehouse) {
        const auto& city = cities_[static_cast<std::size_t>(dock)];
        for (std::size_t w = 0; w < std::min(city.stock.size(), ware_types_.size()); ++w) {
            if (city.stock[w] > 0 && ware_types_[w] != "UNUSED") rows.push_back({static_cast<int>(w), city.stock[w]});
        }
    } else {
        rows = unit.cargo;
        rows.resize(static_cast<std::size_t>(holds));
    }
    cargo.count = static_cast<int>(rows.size());
    auto& first = cargo.first();
    first = std::clamp(first, 0, std::max(0, cargo.count - list.rows));
    const int end = std::min(first + list.rows, cargo.count);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    for (int i = first; i < end; ++i) {
        const auto& row = rows[static_cast<std::size_t>(i)];
        const float y = list.area.y + static_cast<float>(i - first) * list.row_height;
        const SDL_FRect rect{x, y, width, list.row_height - 2 * s};
        const bool can_transfer = dock >= 0 && row.tons > 0;
        SDL_SetRenderDrawColor(renderer_, 52, 40, 25, can_transfer && contains(rect, mouse_x_, mouse_y_) ? 235 : 190);
        SDL_RenderFillRect(renderer_, &rect);
        const auto w = static_cast<std::size_t>(row.ware);
        if (row.tons > 0 && w < ware_icon_.size() && ware_icon_[w] >= 0) {
            hud_.draw_ware_icon(static_cast<std::size_t>(ware_icon_[w]), {x + 2 * s, y + 2 * s, 26 * s, 26 * s});
        }
        const std::string name = row.tons <= 0 ? "Empty hold" : w < ware_names_.size() ? ware_names_[w] : "Ware " + std::to_string(row.ware);
        const std::string quantity = row.tons > 0 ? std::to_string(row.tons) + " t" : "";
        const float ts = 0.95f * s, quantity_width = text_width(quantity, ts);
        draw_text(renderer_, x + 34 * s, y + 9 * s, ts, row.tons > 0 ? kWhite : kGrey,
                  fit_text(name, width - 46 * s - quantity_width, ts));
        draw_text(renderer_, x + width - 6 * s - quantity_width, y + 9 * s, ts, kWhite, quantity);
        if (can_transfer) cargo.transfer_rows.emplace_back(rect, row.ware);
    }
    if (cargo.count == 0) {
        draw_text(renderer_, x, list.area.y, s, kWhite, cargo.warehouse ? "Warehouse empty" : "No cargo holds");
    } else if (list.rows > 0) {
        draw_panel_button(list.previous, "<", first > 0);
        draw_panel_button(list.next, ">", end < cargo.count);
        const auto range = std::to_string(first + 1) + "-" + std::to_string(end) + " / " + std::to_string(cargo.count);
        draw_text(renderer_, x + (width - text_width(range, s)) / 2, list.previous.y + 8 * s, s, kWhite, range);
    }
}

}  // namespace a1503::app
