// SPDX-License-Identifier: GPL-3.0-or-later
// The editor of trade routes with several ports and goods (rules 25).
#include "map_view.hpp"
#include "route_choices.hpp"

#include "a1503/assets/ships.hpp"

#include <algorithm>

namespace a1503::app {

namespace {

enum PlanRow { Back, Stop, Port, ActionRow, GoodsRow, Ware, Tons, StopButtons, Run };

constexpr std::array kActionNames{"Load 1", "Load 2", "Unload 1", "Unload 2"};

}  // namespace

bool MapView::plan_editor() const {
    if (!trade_route_editor_ || economy_.economy_rules < assets::EconomyRules::TradePlans || !owns_selected_ship()) return false;
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    return !unit.trade || unit.trade->plan;  // a ship_trade route keeps the two-port editor
}

const assets::TradePlan& MapView::shown_plan() const {
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    return unit.trade && unit.trade->plan ? unit.trade->plan->plan : trade_route_editor_->plan;
}

SDL_FRect MapView::ship_plan_row(int row) const {
    const float s = layout_.scale;
    float y = 6 + 37 * static_cast<float>(row);
    if (row == StopButtons) y = 259;
    if (row == Run) y = 286;
    return {layout_.panel.x + 14 * s, side_content_top() + y * s, layout_.panel.w - 28 * s, (row >= StopButtons ? 23 : 25) * s};
}

SDL_FRect MapView::ship_plan_half(int row, bool right) const {
    auto box = ship_plan_row(row);
    const float gap = 4 * layout_.scale;
    box.w = (box.w - gap) / 2;
    if (right) box.x += box.w + gap;
    return box;
}

// Keeps the editor's cursor inside the plan (which may have changed hands since the last frame).
void MapView::clamp_plan_cursor() {
    auto& editor = *trade_route_editor_;
    const auto& plan = shown_plan();
    editor.stop = std::clamp(editor.stop, 0, std::max(0, static_cast<int>(plan.size()) - 1));
    editor.action = std::clamp(editor.action, 0, assets::kTradeActions - 1);
    const int goods = plan.empty() ? 0
        : static_cast<int>(plan[static_cast<std::size_t>(editor.stop)].actions[static_cast<std::size_t>(editor.action)].size());
    editor.slot = std::clamp(editor.slot, 0, std::min(goods, assets::kTradeGoods - 1));
}

void MapView::open_plan_editor() {
    auto& editor = *trade_route_editor_;
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    if (unit.trade && unit.trade->plan) {
        // Start at an action that keeps failing, else at the port the ship makes for.
        const auto& run = *unit.trade->plan;
        editor.plan = run.plan;
        editor.stop = run.next;
        for (std::size_t i = 0; i < run.failures.size(); ++i) {
            const auto worst = std::ranges::max_element(run.failures[i]);
            if (*worst < 3) continue;
            editor.stop = static_cast<int>(i);
            editor.action = static_cast<int>(worst - run.failures[i].begin());
            break;
        }
        return;
    }
    const auto& draft = editor.draft;
    editor.plan.assign(2, {});
    editor.plan[0].city = draft.source;
    editor.plan[1].city = draft.destination;
    if (draft.ware < 0) return;
    const int tons = std::clamp(draft.tons, 1, std::max(1, assets::ship_capacity(unit)));
    editor.plan[0].actions[0] = {{draft.ware, tons}};
    editor.plan[1].actions[assets::kTradeLoadActions] = {{draft.ware, tons}};
}

void MapView::draw_ship_plan(const assets::Unit& unit) {
    clamp_plan_cursor();
    const float s = layout_.scale;
    const float body = s < .78f ? std::min(1.6f * s, .98f) : 1.45f * s;
    const auto& editor = *trade_route_editor_;
    const auto& plan = shown_plan();
    const bool active = unit.trade.has_value();
    if (plan.empty()) return;
    const auto& stop = plan[static_cast<std::size_t>(editor.stop)];
    const auto& goods = stop.actions[static_cast<std::size_t>(editor.action)];
    const auto city_name = [&](int city) -> std::string {
        if (city < 0 || static_cast<std::size_t>(city) >= cities_.size()) return "-";
        const auto& name = cities_[static_cast<std::size_t>(city)].name;
        return name.empty() ? "City " + std::to_string(city + 1) : name;
    };
    const auto ware_name = [&](int ware) -> std::string {
        return ware >= 0 && static_cast<std::size_t>(ware) < ware_names_.size() ? ware_names_[static_cast<std::size_t>(ware)] : "-";
    };
    const auto choice = [&](PlanRow row, const std::string& label, const std::string& value, bool editable) {
        const auto rect = ship_plan_row(row);
        draw_text(renderer_, rect.x, rect.y - 10 * s, 1.1f * s, kGold, label);
        const float arrow = 24 * s;
        if (!active || (row <= GoodsRow && row != Port)) {
            draw_panel_button({rect.x, rect.y, arrow, rect.h}, "<", editable);
            draw_panel_button({rect.x + rect.w - arrow, rect.y, arrow, rect.h}, ">", editable);
        }
        const auto text = fit_text(value, rect.w - 2 * (arrow + 5 * s), body);
        draw_text(renderer_, rect.x + (rect.w - text_width(text, body)) / 2, rect.y + (rect.h - kGlyph * body) / 2, body, kWhite, text);
    };
    draw_panel_button(ship_plan_half(Back, false), "Back to cargo");
    if (active) draw_panel_button(ship_plan_half(Back, true), "Delete route");
    const bool filled = static_cast<std::size_t>(editor.slot) < goods.size();
    const auto good = filled ? goods[static_cast<std::size_t>(editor.slot)] : assets::TradeGood{};
    const auto ports = active ? std::vector<int>{} : assets::trade_ports(world(), object_lookup());
    choice(Stop, "Stop", std::to_string(editor.stop + 1) + " / " + std::to_string(plan.size()), plan.size() > 1);
    choice(Port, "Port", city_name(stop.city), !active && ports.size() >= 2);
    choice(ActionRow, "Action", kActionNames[static_cast<std::size_t>(editor.action)], true);
    choice(GoodsRow, "Goods", std::to_string(editor.slot + 1) + " / " + std::to_string(assets::kTradeGoods), !goods.empty());
    choice(Ware, "Ware", filled ? ware_name(good.ware) : "none", true);
    choice(Tons, "Maximum per visit", filled ? std::to_string(good.tons) + " / " + std::to_string(assets::ship_capacity(unit)) + " t" : "-", filled);
    if (!active) {
        draw_panel_button(ship_plan_half(StopButtons, false), "Add stop", ports.size() >= 2 && plan.size() < static_cast<std::size_t>(assets::kTradeStops));
        draw_panel_button(ship_plan_half(StopButtons, true), "Remove stop", plan.size() > 2);
    }
    const bool valid = active || assets::valid_trade_plan(world(), unit, plan);
    draw_panel_button(ship_plan_half(Run, false), !active ? "Start route" :
                      unit.trade->paused || unit.trade->pause_requested ? "Resume route" : "Pause route", valid);
    draw_panel_button(ship_plan_half(Run, true), "Port stock", owns_city(stop.city) && filled);

    const auto run = ship_plan_row(Run);
    float y = active ? ship_plan_row(StopButtons).y : run.y + run.h + 6 * s;
    if (active) {
        // The button row is free: one line for the state, the rest below the buttons.
        const auto status = assets::ship_trade_status(world(), object_lookup(), selected_unit_);
        if (status) {
            std::string state = assets::ship_trade_phase_name(status->phase);
            if (status->phase == assets::ShipTradePhase::ToStop) {
                state = "To " + city_name(plan[static_cast<std::size_t>(unit.trade->plan->next)].city);
            }
            if (status->seconds_left > 0) state += ", " + std::to_string(status->seconds_left) + " s";
            draw_text(renderer_, run.x, y + 5 * s, body, status->attention ? kGold : kWhite, fit_text(state, run.w, body));
        }
        y = run.y + run.h + 6 * s;
        y = draw_wrapped(run.x, y, run.w, body, kGrey, "Last load " + std::to_string(unit.trade->last_loaded) +
                         " / unload " + std::to_string(unit.trade->last_unloaded) + " t");
        const auto at = static_cast<std::size_t>(editor.stop);
        if (!assets::ship_trade_berth(world(), object_lookup(), selected_unit_, editor.stop)) {
            y = draw_wrapped(run.x, y, run.w, body, kGold, "No warehouse of yours at this stop");
        }
        const int skips = unit.trade->plan->failures[at][static_cast<std::size_t>(editor.action)];
        if (skips > 0) y = draw_wrapped(run.x, y, run.w, body, skips >= 3 ? kRed : kGold,
                                        std::string(kActionNames[static_cast<std::size_t>(editor.action)]) + " skipped: " + std::to_string(skips));
    }
    if (!build_message_.empty()) {
        draw_wrapped(run.x, y, run.w, body, kGold, build_message_);
        return;
    }
    if (ports.size() < 2 && !active) {
        draw_wrapped(run.x, y, run.w, body, kGrey, "A route needs warehouses in two of your cities.");
        return;
    }
    if (!valid) {
        draw_wrapped(run.x, y, run.w, body, kGold, "Neighbouring stops need different ports; the route needs a ware.");
        return;
    }
    if (filled && owns_city(stop.city)) {
        // Now, not when the ship calls.
        const auto& stock = cities_[static_cast<std::size_t>(stop.city)].stock;
        const auto ware = static_cast<std::size_t>(good.ware);
        const int held = ware < stock.size() ? stock[ware] : 0;
        const bool loads = editor.action < assets::kTradeLoadActions;
        const int room = assets::ship_cargo_room(unit, good.ware);
        std::string now = "Stock " + std::to_string(held);
        if (loads) now += " | room " + std::to_string(room) + " | load " + std::to_string(std::max(0, std::min({held, room, good.tons})));
        now += " t";
        draw_text(renderer_, run.x, y, body, kWhite, fit_text(now, run.w, body));
        y += kGlyph * body + 3 * s;
    }
    for (std::size_t k = 0; k < stop.actions.size(); ++k) {
        if (stop.actions[k].empty()) continue;
        std::string line = std::string(k < static_cast<std::size_t>(assets::kTradeLoadActions) ? "+" : "-");
        for (std::size_t g = 0; g < stop.actions[k].size(); ++g) {
            line += (g ? ", " : " ") + std::to_string(stop.actions[k][g].tons) + " " + ware_name(stop.actions[k][g].ware);
        }
        draw_text(renderer_, run.x, y, body, kGrey, fit_text(line, run.w, body));
        y += kGlyph * body + 3 * s;
    }
}

// A click on one of the player's warehouses on the map makes it the draft's port for the stop shown.
bool MapView::pick_plan_port(float mx, float my) {
    if (!plan_editor() || units_[static_cast<std::size_t>(selected_unit_)].trade || trade_route_editor_->plan.empty()) return false;
    const auto building = building_at(mx, my);
    const auto* info = building ? objects_.object(building->id) : nullptr;
    if (!info || info->kind != "KONTOR") return false;
    const int city = assets::owning_city(world(), building->island, assets::footprint(*info, building->x, building->y, building->rotation));
    const auto ports = assets::trade_ports(world(), object_lookup());
    if (std::ranges::find(ports, city) == ports.end()) return false;
    clamp_plan_cursor();
    trade_route_editor_->plan[static_cast<std::size_t>(trade_route_editor_->stop)].city = city;
    build_message_.clear();
    return true;
}

void MapView::cycle_ship_plan(int row, int direction) {
    clamp_plan_cursor();
    auto& editor = *trade_route_editor_;
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    const auto around = [&](int value, int count) { return count > 0 ? (value + direction + count) % count : 0; };
    if (shown_plan().empty()) return;
    if (row == Stop) {
        editor.stop = around(editor.stop, static_cast<int>(shown_plan().size()));
        editor.slot = 0;
    } else if (row == ActionRow) {
        editor.action = around(editor.action, assets::kTradeActions);
        editor.slot = 0;
    } else if (row == GoodsRow) {
        const auto& goods = shown_plan()[static_cast<std::size_t>(editor.stop)].actions[static_cast<std::size_t>(editor.action)];
        editor.slot = around(editor.slot, std::min(static_cast<int>(goods.size()) + 1, assets::kTradeGoods));
    }
    if (unit.trade || row <= Stop || row == ActionRow || row == GoodsRow) return;
    build_message_.clear();
    auto& stop = editor.plan[static_cast<std::size_t>(editor.stop)];
    auto& goods = stop.actions[static_cast<std::size_t>(editor.action)];
    const auto slot = static_cast<std::size_t>(editor.slot);
    const int capacity = std::max(1, assets::ship_capacity(unit));
    if (row == Port) {
        const auto ports = assets::trade_ports(world(), object_lookup());
        if (!ports.empty()) stop.city = cycle_choice(ports, stop.city, direction);
    } else if (row == Ware) {
        // Wares this stop does not handle yet, and none (-1).
        std::vector<int> choices{-1};
        for (const int ware : trade_wares(ware_types_)) {
            const bool own = slot < goods.size() && goods[slot].ware == ware;
            const bool used = std::ranges::any_of(stop.actions, [&](const auto& list) {
                return std::ranges::find(list, ware, &assets::TradeGood::ware) != list.end();
            });
            if (own || !used) choices.push_back(ware);
        }
        const int next = cycle_choice(choices, slot < goods.size() ? goods[slot].ware : -1, direction);
        if (slot >= goods.size()) {
            if (next >= 0) goods.push_back({next, std::min(20, capacity)});
        } else if (next < 0) {
            goods.erase(goods.begin() + static_cast<std::ptrdiff_t>(slot));
        } else {
            goods[slot].ware = next;
        }
    } else if (row == Tons && slot < goods.size()) {
        const auto modifiers = SDL_GetModState();
        const int step = modifiers & SDL_KMOD_CTRL ? 1 : modifiers & SDL_KMOD_SHIFT ? 50 : 10;
        goods[slot].tons = std::clamp(goods[slot].tons + direction * step, 1, capacity);
    }
}

void MapView::edit_plan_stops(bool remove) {
    clamp_plan_cursor();
    auto& editor = *trade_route_editor_;
    auto& plan = editor.plan;
    if (units_[static_cast<std::size_t>(selected_unit_)].trade || plan.empty()) return;
    const auto at = static_cast<std::size_t>(editor.stop);
    if (remove) {
        if (plan.size() <= 2) return;
        plan.erase(plan.begin() + static_cast<std::ptrdiff_t>(at));
    } else {
        const auto ports = assets::trade_ports(world(), object_lookup());
        if (ports.size() < 2 || plan.size() >= static_cast<std::size_t>(assets::kTradeStops)) return;
        assets::TradeStop added;
        added.city = cycle_choice(ports, plan[at].city, 1);
        for (const int port : ports) {
            if (port != plan[at].city && port != plan[(at + 1) % plan.size()].city) {
                added.city = port;
                break;
            }
        }
        plan.insert(plan.begin() + static_cast<std::ptrdiff_t>(at) + 1, added);
        ++editor.stop;
    }
    editor.slot = 0;
    build_message_.clear();
    clamp_plan_cursor();
}

bool MapView::click_ship_plan(float x, float y) {
    clamp_plan_cursor();
    const SDL_FPoint mouse{x, y};
    const auto hit = [&](const SDL_FRect& rect) { return SDL_PointInRectFloat(&mouse, &rect); };
    const auto& unit = units_[static_cast<std::size_t>(selected_unit_)];
    if (hit(ship_plan_half(Back, false))) {
        trade_route_editor_.reset();
        return true;
    }
    if (hit(ship_plan_half(Back, true))) {
        if (unit.trade) apply_ship_trade_route(true);
        return true;
    }
    if (hit(ship_plan_half(StopButtons, false)) || hit(ship_plan_half(StopButtons, true))) {
        edit_plan_stops(hit(ship_plan_half(StopButtons, true)));
        return true;
    }
    if (hit(ship_plan_half(Run, false))) {
        apply_ship_trade_route();
        return true;
    }
    if (hit(ship_plan_half(Run, true))) {
        open_plan_stock();
        return true;
    }
    for (int row = Stop; row <= Tons; ++row) {
        const auto rect = ship_plan_row(row);
        if (!hit(rect)) continue;
        const float arrow = 24 * layout_.scale;
        if (x < rect.x + arrow) cycle_ship_plan(row, -1);
        else if (x >= rect.x + rect.w - arrow) cycle_ship_plan(row, 1);
        else if (row == Port && !shown_plan().empty()) {
            const int city = shown_plan()[static_cast<std::size_t>(trade_route_editor_->stop)].city;
            if (city >= 0 && static_cast<std::size_t>(city) < cities_.size()) {
                const auto& port = cities_[static_cast<std::size_t>(city)];
                camera_.center = {static_cast<float>(port.x) + 0.5f, static_cast<float>(port.y) + 0.5f};
            }
        }
        return true;
    }
    return false;
}

int MapView::ship_plan_row_at(float x, float y) const {
    const SDL_FPoint mouse{x, y};
    for (int row = Stop; row <= Tons; ++row) {
        const auto rect = ship_plan_row(row);
        if (SDL_PointInRectFloat(&mouse, &rect)) return row;
    }
    return -1;
}

bool MapView::open_plan_stock() {
    const auto& editor = *trade_route_editor_;
    if (shown_plan().empty()) return false;
    const auto stop = shown_plan()[static_cast<std::size_t>(editor.stop)];
    const auto& goods = stop.actions[static_cast<std::size_t>(editor.action)];
    if (!owns_city(stop.city) || static_cast<std::size_t>(editor.slot) >= goods.size()) return false;
    const int ware = goods[static_cast<std::size_t>(editor.slot)].ware;
    trade_route_editor_.reset();
    selected_unit_ = -1;
    selected_building_.reset();
    select_city(stop.city);
    return open_city_ware(ware, false);
}

}  // namespace a1503::app
