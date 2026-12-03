// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"
#include "route_choices.hpp"

#include "a1503/assets/ships.hpp"

#include <algorithm>

namespace a1503::app {

namespace {

enum TradeRow { Back, Pickup, Dropoff, Ware, Tons, Run };

}  // namespace

bool MapView::owns_selected_ship() const {
    if (selected_unit_ < 0 || static_cast<std::size_t>(selected_unit_) >= units_.size()) return false;
    const auto& ship = units_[static_cast<std::size_t>(selected_unit_)];
    const int human = human_player();
    return human >= 0 && ship.kind == assets::UnitKind::Ship && ship.holds > 0 &&
           ship.player == players_[static_cast<std::size_t>(human)].number;
}

void MapView::cycle_owned_ship(int direction) {
    if (!hud_active() || build_ || units_.empty()) return;
    const int human = human_player();
    if (human < 0) return;
    std::vector<int> ships;
    const int owner = players_[static_cast<std::size_t>(human)].number;
    for (std::size_t i = 0; i < units_.size(); ++i) {
        const auto& ship = units_[i];
        if (ship.kind == assets::UnitKind::Ship && ship.player == owner && ship.holds > 0) ships.push_back(static_cast<int>(i));
    }
    const int chosen = cycle_choice(ships, selected_unit_, direction);
    if (chosen < 0) return;
    close_save_browser();
    trade_route_editor_.reset();
    ship_cargo_ = {};
    selected_building_.reset();
    select_city(-1);
    selected_unit_ = chosen;
    side_tab_ = SideTab::Info;
    build_message_.clear();
    const auto& ship = units_[static_cast<std::size_t>(chosen)];
    camera_.center = {ship.x, ship.y};
}

SDL_FRect MapView::ship_route_row(int row) const {
    const float s = layout_.scale;
    return SDL_FRect{layout_.panel.x + 14 * s, side_content_top() + (6 + 41 * static_cast<float>(row)) * s,
                     layout_.panel.w - 28 * s, 27 * s};
}

void MapView::draw_ship_trade_route(const assets::Unit& unit) {
    if (plan_editor()) {
        draw_ship_plan(unit);
        return;
    }
    const float s = layout_.scale;
    const float body = s < .78f ? std::min(1.6f*s, .98f) : 1.45f*s;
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
        draw_text(renderer_, rect.x, rect.y - 11 * s, 1.1f * s, kGold, label);
        if (!unit.trade) {
            draw_panel_button({rect.x, rect.y, 24 * s, rect.h}, "<", editable);
            draw_panel_button({rect.x + rect.w - 24 * s, rect.y, 24 * s, rect.h}, ">", editable);
        }
        const float inset = unit.trade ? 4 * s : 29 * s;
        const float width = rect.w - 2 * inset;
        const auto text = fit_text(value, width, body);
        draw_text(renderer_, rect.x + (rect.w - text_width(text, body)) / 2, rect.y + (rect.h - kGlyph * body) / 2,
                  body, kWhite, text);
    };
    const bool continuity = economy_.economy_rules >= assets::EconomyRules::TradeContinuity;
    auto back = ship_route_row(Back);
    if (!unit.trade || continuity) back.w = ship_route_swap_button().x - back.x - 4*s;
    draw_panel_button(back, "Back to cargo");
    if (!unit.trade) draw_panel_button(ship_route_swap_button(), "Swap ports", ports.size() >= 2);
    else if (continuity) draw_panel_button(ship_route_swap_button(), "Delete route");
    choice(Pickup, "Load at", city_name(order.source), ports.size() >= 2);
    choice(Dropoff, "Unload at", city_name(order.destination), ports.size() >= 2);
    choice(Ware, "Ware", ware, order.ware >= 0);
    const int capacity = economy_.economy_rules >= assets::EconomyRules::ShipCapacity
        ? assets::ship_capacity(unit) : assets::kHoldTons;
    choice(Tons, "Maximum per trip", std::to_string(order.tons) + " / " + std::to_string(capacity) + " t", true);
    const auto run = ship_route_row(Run);
    const auto command = !unit.trade ? "Start route" : !continuity ? "Stop route" :
        unit.trade->paused || unit.trade->pause_requested ? "Resume route" : "Pause route";
    draw_panel_button(run, command, unit.trade || (ports.size() >= 2 && order.ware >= 0));
    float y = run.y + run.h + 8 * s;
    if (unit.trade) {
        if (const auto status = assets::ship_trade_status(world(), object_lookup(), selected_unit_)) {
            y = draw_wrapped(run.x, y, run.w, body, status->attention ? kGold : kWhite,
                             assets::ship_trade_phase_name(status->phase));
            if (status->seconds_left > 0) y = draw_wrapped(run.x, y, run.w, body, kWhite,
                std::string(unit.trade->paused || unit.trade->pause_requested ? "Resume ETA " : "ETA ") + std::to_string(status->seconds_left) + " game s");
            y = draw_wrapped(run.x, y, run.w, body, kWhite,
                "Stock: " + std::to_string(status->source_stock) + " -> " + std::to_string(status->destination_stock) + " t");
            y = draw_wrapped(run.x, y, run.w, body, kWhite,
                "Room " + std::to_string(status->cargo_room) + " t | Loadable " + std::to_string(status->loadable_now) + " t");
            if (!status->source_available || !status->destination_available) {
                const auto warning = !status->source_available && !status->destination_available ? "Both berths unavailable" :
                    !status->source_available ? "Source berth unavailable" : "Destination berth unavailable";
                if (status->phase == assets::ShipTradePhase::ToSource || status->phase == assets::ShipTradePhase::Delivering ||
                    status->phase == assets::ShipTradePhase::ReadyToUnload || status->phase == assets::ShipTradePhase::EmptyToDestination ||
                    status->phase == assets::ShipTradePhase::Pausing || status->phase == assets::ShipTradePhase::Paused)
                    y = draw_wrapped(run.x, y, run.w, body, kGold, warning);
            }
        }
        if (continuity) {
            y = draw_wrapped(run.x, y, run.w, body, kGrey,
                "Last load " + std::to_string(unit.trade->last_loaded) + " / unload " + std::to_string(unit.trade->last_unloaded) + " t");
            if (unit.trade->failed_pickups > 0) y = draw_wrapped(run.x, y, run.w, body,
                unit.trade->failed_pickups >= 3 ? kRed : kGold,
                "Skipped loads: " + std::to_string(unit.trade->failed_pickups));
        }
    } else if (ports.size() < 2) {
        y = draw_wrapped(run.x, y, run.w, s, kGrey, "A route needs warehouses in two of your cities.");
    }
    if (!unit.trade) y = draw_wrapped(run.x, y, run.w, body, kGrey,
                                     "Click a port name to locate it. Ctrl: 1 t. Shift: 50 t.");
    for (const bool destination : {false, true}) {
        const int city = destination ? order.destination : order.source;
        draw_panel_button(ship_route_stock_button(destination), destination ? "Destination stock" : "Source stock",
                          owns_city(city) && order.ware >= 0 && static_cast<std::size_t>(order.ware) < ware_types_.size() &&
                          ware_types_[static_cast<std::size_t>(order.ware)] != "UNUSED");
    }
    if (!build_message_.empty()) {
        const auto footer = ship_route_stock_button(false);
        draw_wrapped(run.x, footer.y + footer.h + 4*s, run.w, body, kWhite, build_message_);
    }
}

bool MapView::click_ship_trade_route(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || !owns_selected_ship()) return false;
    if (plan_editor()) return click_ship_plan(x, y);
    const SDL_FPoint mouse{x, y};
    const auto hit = [&](TradeRow row) {
        const auto rect = ship_route_row(row);
        return SDL_PointInRectFloat(&mouse, &rect);
    };
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    for (const bool destination : {false, true}) {
        const auto rect = ship_route_stock_button(destination);
        if (SDL_PointInRectFloat(&mouse, &rect) && trade_route_editor_) {
            open_ship_route_stock(destination);
            return true;
        }
    }
    const auto swap = ship_route_swap_button();
    if (trade_route_editor_ && unit.trade && economy_.economy_rules >= assets::EconomyRules::TradeContinuity &&
        SDL_PointInRectFloat(&mouse, &swap)) {
        apply_ship_trade_route(true);
        return true;
    }
    if (trade_route_editor_ && !unit.trade && SDL_PointInRectFloat(&mouse, &swap)) {
        if (assets::trade_ports(world(), object_lookup()).size() >= 2) {
            std::swap(trade_route_editor_->draft.source, trade_route_editor_->draft.destination);
            build_message_.clear();
        }
        return true;
    }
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
            if (plan_editor()) open_plan_editor();
            build_message_.clear();
        }
        return true;
    }
    if (!trade_route_editor_) return false;
    for (const auto row : {Pickup, Dropoff}) {
        if (!hit(row)) continue;
        const auto rect = ship_route_row(row);
        const float arrow = 24 * layout_.scale;
        if (x >= rect.x + arrow && x < rect.x + rect.w - arrow) {
            const auto& order = unit.trade ? unit.trade->order : trade_route_editor_->draft;
            const int city = row == Pickup ? order.source : order.destination;
            if (city >= 0 && static_cast<std::size_t>(city) < cities_.size()) {
                const auto& port = cities_[static_cast<std::size_t>(city)];
                camera_.center = {static_cast<float>(port.x) + 0.5f, static_cast<float>(port.y) + 0.5f};
            }
            return true;
        }
    }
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
    if (plan_editor()) {
        const int row = ship_plan_row_at(x, y);
        if (row >= 0 && direction != 0) cycle_ship_plan(row, direction > 0 ? 1 : -1);
        return row >= 0;
    }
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
        const int capacity = economy_.economy_rules >= assets::EconomyRules::ShipCapacity
            ? assets::ship_capacity(units_[static_cast<std::size_t>(selected_unit_)]) : assets::kHoldTons;
        const auto modifiers = SDL_GetModState();
        const int step = modifiers & SDL_KMOD_CTRL ? 1 : modifiers & SDL_KMOD_SHIFT ? 50 : 10;
        order.tons = static_cast<int>(std::clamp(static_cast<long long>(order.tons) + direction*step,
                                               1LL, static_cast<long long>(std::max(1, capacity))));
    }
    build_message_.clear();
}

void MapView::apply_ship_trade_route(bool erase) {
    if (!owns_selected_ship() || trade_route_editor_->unit != selected_unit_) return;
    auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    assets::Action action;
    action.unit = selected_unit_;
    if (unit.trade) {
        if (unit.trade->plan) trade_route_editor_->plan = unit.trade->plan->plan;
        else trade_route_editor_->draft = unit.trade->order;
        if (erase || economy_.economy_rules < assets::EconomyRules::TradeContinuity) {
            if (!assets::stop_trade_route(world(), selected_unit_)) return;
            action.kind = assets::Action::Kind::StopTradeRoute;
            build_message_ = "Route deleted; cargo retained.";
        } else if (unit.trade->paused || unit.trade->pause_requested) {
            if (!assets::resume_trade_route(world(), selected_unit_)) return;
            action.kind = assets::Action::Kind::ResumeTradeRoute;
            build_message_.clear();
        } else {
            if (!assets::pause_trade_route(world(), selected_unit_)) return;
            action.kind = assets::Action::Kind::PauseTradeRoute;
            build_message_.clear();
        }
    } else {
        const bool planned = plan_editor();
        if (planned) action.plan = trade_route_editor_->plan;
        else action.trade = trade_route_editor_->draft;
        switch (planned ? assets::start_trade_plan(world(), object_lookup(), selected_unit_, action.plan)
                        : assets::start_trade_route(world(), object_lookup(), selected_unit_, action.trade)) {
        case assets::TradeRouteResult::InvalidOrder:
            build_message_ = planned ? "" : "Choose a ware and two different cities.";
            return;
        case assets::TradeRouteResult::MissingWarehouse:
            build_message_ = "Each city needs your warehouse.";
            return;
        case assets::TradeRouteResult::NoWaterRoute:
            build_message_ = "This ship cannot reach all the warehouses by water.";
            return;
        case assets::TradeRouteResult::Started:
            break;
        }
        action.kind = planned ? assets::Action::Kind::StartTradePlan : assets::Action::Kind::StartTradeRoute;
        build_message_ = settings_.play ? "" : "Routes run while game time advances.";
    }
    log_wait();
    actions_.push_back(action);
    units_before_.resize(units_.size());
    units_before_[static_cast<std::size_t>(selected_unit_)] = {unit.x, unit.y};
    objects_.set_islands(islands_, units_, cities_, players_, camera_.rotation);
    if (save_path_) save_game(*save_path_);
}

SDL_FRect MapView::ship_route_swap_button() const {
    auto box = ship_route_row(Back);
    box.x += box.w/2 + 2*layout_.scale;
    box.w = box.w/2 - 2*layout_.scale;
    return box;
}

SDL_FRect MapView::ship_route_stock_button(bool destination) const {
    auto box = ship_route_row(Run);
    box.y += box.h + 126*layout_.scale;
    box.w = (box.w - 4*layout_.scale)/2;
    if (destination) box.x += box.w + 4*layout_.scale;
    box.h = 24*layout_.scale;
    return box;
}

bool MapView::open_ship_route_stock(bool destination) {
    if (!trade_route_editor_ || !owns_selected_ship()) return false;
    const auto& ship = units_[static_cast<std::size_t>(selected_unit_)];
    const auto order = ship.trade ? ship.trade->order : trade_route_editor_->draft;
    const int city = destination ? order.destination : order.source;
    if (!owns_city(city) || order.ware < 0 || static_cast<std::size_t>(order.ware) >= ware_types_.size() ||
        ware_types_[static_cast<std::size_t>(order.ware)] == "UNUSED") return false;
    trade_route_editor_.reset();
    selected_unit_ = -1;
    selected_building_.reset();
    select_city(city);
    return open_city_ware(order.ware, false);
}

bool MapView::handle_ship_route_keys(const SDL_Event& event) {
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) ship_route_escape_held_ = false;
    if (event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE && ship_route_escape_held_) {
        ship_route_escape_held_ = false;
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && ship_route_escape_held_) return true;
    if (event.type != SDL_EVENT_KEY_DOWN || !hud_active() || build_ || save_browser_ || audio_page_ != AudioPage::None ||
        side_tab_ != SideTab::Info || !trade_route_editor_ || !owns_selected_ship()) return false;
    if (event.key.key == SDLK_ESCAPE) {
        ship_route_escape_held_ = true;
        trade_route_editor_.reset();
        return true;
    }
    const SDL_FPoint point{mouse_x_, mouse_y_};
    if (!SDL_PointInRectFloat(&point, &layout_.panel)) return false;
    // Enter only starts an idle draft. Stopping an active route remains an explicit button action.
    if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) {
        if (!event.key.repeat && !units_[static_cast<std::size_t>(selected_unit_)].trade) apply_ship_trade_route();
        return true;
    }
    if (event.key.key != SDLK_LEFT && event.key.key != SDLK_RIGHT) return false;
    if (plan_editor()) {
        const int row = ship_plan_row_at(mouse_x_, mouse_y_);
        if (row >= 0) cycle_ship_plan(row, event.key.key == SDLK_LEFT ? -1 : 1);
        return row >= 0;
    }
    for (const auto row : {Pickup, Dropoff, Ware, Tons}) {
        const auto box = ship_route_row(row);
        if (!SDL_PointInRectFloat(&point, &box)) continue;
        cycle_ship_trade_route(row, event.key.key == SDLK_LEFT ? -1 : 1);
        return true;
    }
    return false;
}

bool MapView::focus_route_warning() {
    if (save_browser_ || audio_page_ != AudioPage::None || build_) return false;
    const int human = human_player();
    if (human < 0) return false;
    std::vector<int> ships;
    for (std::size_t i = 0; i < units_.size(); ++i) {
        const auto& ship = units_[i];
        if (ship.kind == assets::UnitKind::Ship && ship.holds > 0 && ship.player == players_[static_cast<std::size_t>(human)].number &&
            ship.trade && ship.trade->failed_pickups >= 3) ships.push_back(static_cast<int>(i));
    }
    if (ships.empty()) return false;
    const int next = cycle_choice(ships, selected_unit_, 1);
    player_page_ = PlayerPage::Fleet;
    open_player_route(next);
    return selected_unit_ == next && trade_route_editor_.has_value();
}

}  // namespace a1503::app
