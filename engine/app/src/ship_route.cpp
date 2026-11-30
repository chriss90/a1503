// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include "a1503/assets/ships.hpp"

#include <algorithm>

namespace a1503::app {

namespace {

enum TradeRow { Back, Pickup, Dropoff, Ware, Tons, Run };

std::vector<int> trade_wares(const std::vector<std::string>& types) {
    std::vector<int> result;
    for (std::size_t i = 0; i < types.size(); ++i) {
        if (types[i] != "UNUSED") result.push_back(static_cast<int>(i));
    }
    return result;
}

int cycle_choice(const std::vector<int>& choices, int selected, int direction) {
    if (choices.empty()) return -1;
    const auto at = std::ranges::find(choices, selected);
    if (at == choices.end()) return direction < 0 ? choices.back() : choices.front();
    const auto count = static_cast<int>(choices.size());
    const int next = (static_cast<int>(at - choices.begin()) + direction + count) % count;
    return choices[static_cast<std::size_t>(next)];
}

}  // namespace

bool MapView::owns_selected_ship() const {
    if (selected_unit_ < 0 || static_cast<std::size_t>(selected_unit_) >= units_.size()) return false;
    const auto& ship = units_[static_cast<std::size_t>(selected_unit_)];
    const int human = human_player();
    return human >= 0 && ship.kind == assets::UnitKind::Ship && ship.holds > 0 &&
           ship.player == players_[static_cast<std::size_t>(human)].number;
}

SDL_FRect MapView::ship_route_row(int row) const {
    const float s = layout_.scale;
    return SDL_FRect{layout_.panel.x + 14 * s, side_content_top() + (6 + 41 * static_cast<float>(row)) * s,
                     layout_.panel.w - 28 * s, 27 * s};
}

void MapView::draw_ship_trade_route(const assets::Unit& unit) {
    const float s = layout_.scale;
    const auto& order = unit.trade ? unit.trade->order : trade_route_editor_->draft;
    const auto ports = unit.trade ? std::vector<int>{} : assets::trade_ports(world(), object_lookup());
    const auto city_name = [&](int city) -> std::string {
        if (city < 0 || static_cast<std::size_t>(city) >= cities_.size()) return "-";
        const auto& name = cities_[static_cast<std::size_t>(city)].name;
        return name.empty() ? "City " + std::to_string(city + 1) : name;
    };
    const std::string ware = order.ware >= 0 && static_cast<std::size_t>(order.ware) < ware_names_.size()
        ? ware_names_[static_cast<std::size_t>(order.ware)] : "-";
    const auto choice = [&](TradeRow row, const std::string& label, const std::string& value, bool editable) {
        const auto rect = ship_route_row(row);
        draw_text(renderer_, rect.x, rect.y - 10 * s, 0.9f * s, kGold, label);
        if (!unit.trade) {
            draw_panel_button({rect.x, rect.y, 24 * s, rect.h}, "<", editable);
            draw_panel_button({rect.x + rect.w - 24 * s, rect.y, 24 * s, rect.h}, ">", editable);
        }
        const float inset = unit.trade ? 4 * s : 29 * s;
        const float width = rect.w - 2 * inset;
        const auto text = text_width(value, s) <= width ? value
            : shorten_left(value, static_cast<std::size_t>(width / std::max(text_width("W", s), 1.0f)));
        draw_text(renderer_, rect.x + (rect.w - text_width(text, s)) / 2, rect.y + (rect.h - kGlyph * s) / 2,
                  s, kWhite, text);
    };
    draw_panel_button(ship_route_row(Back), "Back to cargo");
    choice(Pickup, "Load at", city_name(order.source), ports.size() >= 2);
    choice(Dropoff, "Unload at", city_name(order.destination), ports.size() >= 2);
    choice(Ware, "Ware", ware, order.ware >= 0);
    choice(Tons, "Maximum per trip", std::to_string(order.tons) + " t", true);
    const auto run = ship_route_row(Run);
    draw_panel_button(run, unit.trade ? "Stop route" : "Start route", unit.trade || (ports.size() >= 2 && order.ware >= 0));
    float y = run.y + run.h + 8 * s;
    if (unit.trade) {
        std::string status;
        if (unit.trade->blocked) status = "Waiting for access to a warehouse.";
        else if (unit.trade->in_transit > 0) status = "Delivering " + std::to_string(unit.trade->in_transit) + " t to " + city_name(order.destination) + ".";
        else if (unit.route.empty()) status = "Waiting for goods or free cargo space.";
        else status = "Sailing to " + city_name(order.source) + ".";
        y = draw_wrapped(run.x, y, run.w, s, kGold, status);
    } else if (ports.size() < 2) {
        y = draw_wrapped(run.x, y, run.w, s, kGrey, "A route needs warehouses in two of your cities.");
    }
    if (!build_message_.empty()) draw_wrapped(run.x, y + 2 * s, run.w, s, kWhite, build_message_);
}

bool MapView::click_ship_trade_route(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || !owns_selected_ship()) return false;
    const SDL_FPoint mouse{x, y};
    const auto hit = [&](TradeRow row) {
        const auto rect = ship_route_row(row);
        return SDL_PointInRectFloat(&mouse, &rect);
    };
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    if (hit(Back)) {
        if (trade_route_editor_) {
            trade_route_editor_.reset();
        } else {
            const auto ports = assets::trade_ports(world(), object_lookup());
            const auto timber = std::ranges::find(ware_types_, "HOLZ");
            const int ware = timber == ware_types_.end() ? cycle_choice(trade_wares(ware_types_), -1, 1)
                : static_cast<int>(timber - ware_types_.begin());
            const assets::ShipTradeOrder draft{ports.empty() ? -1 : ports.front(), ports.size() < 2 ? -1 : ports[1], ware, 20};
            trade_route_editor_ = TradeRouteEditor{selected_unit_, unit.trade ? unit.trade->order : draft};
            build_message_.clear();
        }
        return true;
    }
    if (!trade_route_editor_) return false;
    if (hit(Run)) {
        apply_ship_trade_route();
        return true;
    }
    for (const auto row : {Pickup, Dropoff, Ware, Tons}) {
        if (!hit(row)) continue;
        const auto rect = ship_route_row(row);
        const float arrow = 24 * layout_.scale;
        if (x < rect.x + arrow) cycle_ship_trade_route(row, -1);
        else if (x >= rect.x + rect.w - arrow) cycle_ship_trade_route(row, 1);
        return true;
    }
    return false;
}

bool MapView::scroll_ship_trade_route(float x, float y, int direction) {
    if (!trade_route_editor_ || !hud_active() || build_ || side_tab_ != SideTab::Info) return false;
    const SDL_FPoint mouse{x, y};
    for (const auto row : {Pickup, Dropoff, Ware, Tons}) {
        const auto rect = ship_route_row(row);
        if (!SDL_PointInRectFloat(&mouse, &rect)) continue;
        if (direction != 0) cycle_ship_trade_route(row, direction > 0 ? 1 : -1);
        return true;
    }
    return false;
}

void MapView::cycle_ship_trade_route(int row, int direction) {
    if (!owns_selected_ship() || trade_route_editor_->unit != selected_unit_ ||
        units_[static_cast<std::size_t>(selected_unit_)].trade) return;
    auto& order = trade_route_editor_->draft;
    if (row == Pickup || row == Dropoff) {
        const auto ports = assets::trade_ports(world(), object_lookup());
        if (ports.size() < 2) return;
        int& chosen = row == Pickup ? order.source : order.destination;
        int& other = row == Pickup ? order.destination : order.source;
        const int next = cycle_choice(ports, chosen, direction);
        if (next == other) other = chosen;
        chosen = next;
        if (std::ranges::find(ports, other) == ports.end()) other = cycle_choice(ports, chosen, 1);
    } else if (row == Ware) {
        order.ware = cycle_choice(trade_wares(ware_types_), order.ware, direction);
    } else if (row == Tons) {
        order.tons = std::clamp(order.tons + direction * 10, 10, assets::kHoldTons);
    }
    build_message_.clear();
}

void MapView::apply_ship_trade_route() {
    if (!owns_selected_ship() || trade_route_editor_->unit != selected_unit_) return;
    auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    assets::Action action;
    action.unit = selected_unit_;
    if (unit.trade) {
        trade_route_editor_->draft = unit.trade->order;
        if (!assets::stop_trade_route(world(), selected_unit_)) return;
        action.kind = assets::Action::Kind::StopTradeRoute;
        build_message_ = "Trade route stopped.";
    } else {
        action.trade = trade_route_editor_->draft;
        switch (assets::start_trade_route(world(), object_lookup(), selected_unit_, action.trade)) {
        case assets::TradeRouteResult::InvalidOrder:
            build_message_ = "Choose a ware and two different cities.";
            return;
        case assets::TradeRouteResult::MissingWarehouse:
            build_message_ = "Each city needs your warehouse.";
            return;
        case assets::TradeRouteResult::NoWaterRoute:
            build_message_ = "This ship cannot reach both warehouses by water.";
            return;
        case assets::TradeRouteResult::Started:
            break;
        }
        action.kind = assets::Action::Kind::StartTradeRoute;
        build_message_ = settings_.play ? "" : "Routes run while game time advances.";
    }
    log_wait();
    actions_.push_back(action);
    units_before_.resize(units_.size());
    units_before_[static_cast<std::size_t>(selected_unit_)] = {unit.x, unit.y};
    objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
    if (save_path_) save_game(*save_path_);
}

}  // namespace a1503::app
