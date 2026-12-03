// SPDX-License-Identifier: GPL-3.0-or-later
// The shipyard's part of the building panel, and a ship's name and cargo overboard (rules 27).
#include "map_view.hpp"

#include "a1503/assets/shipyards.hpp"

#include <algorithm>
#include <array>

namespace a1503::app {

namespace {

bool contains(SDL_FRect rect, float x, float y) {
    const SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &rect);
}

const char* ship_type_name(int size) {
    constexpr std::array names{"Small trader", "Medium trader", "Large trader"};
    return size >= 1 && size <= 3 ? names[static_cast<std::size_t>(size - 1)] : "Ship";
}

}  // namespace

std::optional<assets::Shipyard> MapView::selected_shipyard() {
    if (!selected_building_ || economy_.economy_rules < assets::EconomyRules::Shipyards) return std::nullopt;
    const auto& sel = *selected_building_;
    const auto yard = assets::shipyard_at(world(), object_lookup(), sel.island, sel.x, sel.y);
    return yard && yard.id == sel.id ? std::optional(yard) : std::nullopt;
}

bool MapView::building_frame_visible() { return selected_building_ && !house_details_ && !selected_shipyard() && selected_research_city() < 0; }

void MapView::sync_shipyard_choice(const assets::Shipyard& yard) {
    const auto& sel = *selected_building_;
    const auto key = std::tuple{sel.island, sel.x, sel.y};
    if (shipyard_view_key_ != key) {
        shipyard_view_key_ = key;
        shipyard_figure_ = 0;
        shipyard_drawn_.reset();
    }
    if (const auto order = economy_.ship_orders.find(key); order != economy_.ship_orders.end()) {
        shipyard_figure_ = order->second.figure;
        return;
    }
    const auto types = assets::shipyard_types(world(), yard.id);
    if (std::ranges::none_of(types, [&](const auto* type) { return type->figure == shipyard_figure_; }))
        shipyard_figure_ = types.empty() ? 0 : types.front()->figure;
}

SDL_FRect MapView::shipyard_button(int row) const {
    const float s = layout_.scale, x = layout_.panel.x + 12*s, w = layout_.panel.w - 24*s;
    const float footer = layout_.panel.y + layout_.panel.h - 45*s;
    if (row == 2 || row == 3) return {x + (row == 3 ? (w+4*s)/2 : 0), side_content_top()+6*s, (w-4*s)/2, 26*s};
    return {x, footer - (row == 1 ? 33 : row == 4 ? 76 : 0)*s, w, 26*s};
}

SDL_FRect MapView::shipyard_type_button(int index, int count) const {
    const float s = layout_.scale, w = layout_.panel.w - 24*s;
    const float width = (w - static_cast<float>(std::max(0, count-1))*4*s)/static_cast<float>(std::max(1, count));
    return {layout_.panel.x+12*s + static_cast<float>(index)*(width+4*s), side_content_top()+42*s, width, 27*s};
}

SDL_FRect MapView::shipyard_cost_row(int row) const {
    const float s = layout_.scale;
    return {layout_.panel.x+12*s, side_content_top()+(154+row*24)*s, layout_.panel.w-24*s, 22*s};
}

void MapView::draw_shipyard(const assets::Shipyard& yard) {
    sync_shipyard_choice(yard);
    const auto& sel = *selected_building_;
    const auto key = std::tuple{sel.island, sel.x, sel.y};
    const auto order = economy_.ship_orders.find(key);
    const bool working = order != economy_.ship_orders.end();
    shipyard_drawn_ = std::tuple{sel.island, sel.x, sel.y, shipyard_figure_, working};
    const float s = layout_.scale;
    const float body = s < .78f ? .98f : 1.45f*s;
    draw_panel_button(shipyard_button(2), "Back to city");
    draw_panel_button(shipyard_button(3), "Locate yard");
    const auto types = assets::shipyard_types(world(), yard.id);
    const auto* type = assets::find_ship_type(world(), shipyard_figure_);
    if (!type) {
        const auto box = shipyard_type_button(0, 1);
        draw_wrapped(box.x, box.y, box.w, body, kGrey, "No ship data in this installation");
        draw_panel_button(shipyard_button(0), "Build ship", false);
        return;
    }
    constexpr std::array labels{"Small", "Medium", "Large"};
    for (std::size_t i = 0; i < types.size(); ++i) {
        const auto* choice = types[i];
        const auto name = choice->size >= 1 && choice->size <= 3 ? labels[static_cast<std::size_t>(choice->size-1)] : "Ship";
        draw_panel_button(shipyard_type_button(static_cast<int>(i), static_cast<int>(types.size())), name,
                          !working, choice->figure == shipyard_figure_);
    }
    const auto box = shipyard_type_button(0, 1);
    const auto line = [&](float offset, const std::string& value, SDL_Color colour) {
        draw_text(renderer_, box.x, side_content_top()+offset*s, body, colour, fit_text(value, box.w, body));
    };
    if (working) {
        const auto& work = order->second;
        const int percent = work.seconds > 0 ? static_cast<int>(100*std::clamp(1.0-static_cast<double>(work.seconds_left)/work.seconds, 0.0, 1.0)) : 100;
        line(80, work.seconds_left > 0 ? "Building: " + std::to_string(work.seconds_left) + " game s" : "Ready: waiting for free water", kGold);
        const SDL_FRect bar{box.x, side_content_top()+104*s, box.w, 12*s};
        SDL_SetRenderDrawColor(renderer_, 31, 26, 21, 255); SDL_RenderFillRect(renderer_, &bar);
        const SDL_FRect fill{bar.x, bar.y, bar.w*static_cast<float>(percent)/100, bar.h};
        SDL_SetRenderDrawColor(renderer_, kGold.r, kGold.g, kGold.b, 255); SDL_RenderFillRect(renderer_, &fill);
        line(120, std::to_string(percent) + "% | Cancel: full refund", kWhite);
        draw_panel_button(shipyard_button(1), "Cancel order (full refund)");
        draw_panel_button(shipyard_button(0), work.seconds_left > 0 ? "Under construction" : "Waiting to launch", false);
    } else {
        line(80, std::to_string(type->holds) + " holds / " + std::to_string(type->holds*assets::kHoldTons) + " t", kGold);
        line(102, std::to_string(assets::ship_build_seconds(*type)) + " game s | Upkeep " + std::to_string(type->upkeep) + "/min", kWhite);
        line(122, "Select type, then Build", kGrey);
        const auto check = assets::check_ship_order(economy_, world(), object_lookup(), sel.island, sel.x, sel.y, type->figure);
        draw_panel_button(shipyard_button(0), "Build " + std::string(ship_type_name(type->size)), check.ok());
        if (check.state == assets::ShipOrderState::NeedsResearch) {
            const bool institution = shipyard_research_site().has_value();
            draw_panel_button(shipyard_button(4), "Research " + std::string(assets::research_name(*check.research)), institution);
            if (!institution) {
                const auto button = shipyard_button(4);
                draw_wrapped(button.x, button.y+button.h+5*s, button.w, body, kGrey, "Build a school in this city");
            }
        } else {
            const auto note = check.ok() ? "All costs available" : check.state == assets::ShipOrderState::MissingCosts ?
                "Missing costs shown in red" : "Ship unavailable";
            const auto r = shipyard_button(4);
            draw_wrapped(r.x, r.y, r.w, body, check.ok() ? kGold : kRed, note);
        }
    }
    const auto first = shipyard_cost_row(0);
    const float cost_x = first.x + first.w - 128*s, stock_x = first.x + first.w - 78*s;
    draw_text(renderer_, cost_x, first.y-16*s, .95f*body, kGrey, working ? "Paid" : "Need");
    draw_text(renderer_, stock_x, first.y-16*s, .95f*body, kGrey, "Stock");
    const auto& stock = cities_[static_cast<std::size_t>(yard.city)].stock;
    const auto cost_row = [&](int row, const std::string& name, long long need, long long held, int ware) {
        const auto rect = shipyard_cost_row(row);
        if (auto* tile = hud_.texture("DIPLISTE_UNTERGRUND#0")) SDL_RenderTexture(renderer_, tile, nullptr, &rect);
        if (ware >= 0 && static_cast<std::size_t>(ware) < ware_icon_.size() && ware_icon_[static_cast<std::size_t>(ware)] >= 0)
            hud_.draw_ware_icon(static_cast<std::size_t>(ware_icon_[static_cast<std::size_t>(ware)]), {rect.x, rect.y, 22*s, 22*s});
        const float name_x = rect.x + (ware >= 0 ? 25*s : 3*s);
        draw_text(renderer_, name_x, rect.y+5*s, body, ware >= 0 ? kGold : kWhite, fit_text(name, cost_x-name_x-4*s, body));
        draw_text(renderer_, cost_x, rect.y+5*s, body, kWhite, fit_text(std::to_string(need), 48*s, body));
        draw_text(renderer_, stock_x, rect.y+5*s, body, !working && held < need ? kRed : kWhite,
                  fit_text(std::to_string(held), 75*s, body));
    };
    cost_row(0, "Gold", type->gold, players_[static_cast<std::size_t>(human_player())].money, -1);
    int row = 1;
    for (const auto& [name, tons] : type->materials) {
        if (tons <= 0) continue;
        const auto found = std::ranges::find(ware_types_, name);
        const int ware = found == ware_types_.end() ? -1 : static_cast<int>(found-ware_types_.begin());
        const auto display = ware >= 0 && static_cast<std::size_t>(ware) < ware_names_.size() ? ware_names_[static_cast<std::size_t>(ware)] : name;
        const int held = ware >= 0 && static_cast<std::size_t>(ware) < stock.size() ? stock[static_cast<std::size_t>(ware)] : 0;
        cost_row(row++, display, tons, held, ware);
    }
    if (!build_message_.empty()) {
        const auto r = shipyard_button(4);
        if (working) draw_wrapped(r.x, r.y, r.w, body, kGold, build_message_);
    }
}

void MapView::leave_shipyard() {
    const auto yard = selected_shipyard();
    if (!yard) return;
    selected_building_.reset(); building_picture_.reset(); house_details_ = false;
    shipyard_drawn_.reset();
    select_city(yard->city);
}

std::optional<MapView::SelectedBuilding> MapView::shipyard_research_site() {
    const auto yard = selected_shipyard();
    if (!yard) return std::nullopt;
    const auto& selection = *selected_building_;
    const auto check = assets::check_ship_order(economy_, world(), object_lookup(), selection.island, selection.x, selection.y, shipyard_figure_);
    if (!check.research) return std::nullopt;
    std::optional<SelectedBuilding> best;
    bool best_access = false;
    for (const auto& building : islands_[static_cast<std::size_t>(selection.island)].buildings) {
        const auto site = assets::research_site(world(), object_lookup(), selection.island, building.x, building.y, building.id);
        if (!site || site->city != yard->city) continue;
        const bool access = !assets::research_status_at(economy_, world(), object_lookup(), selection.island, building.x, building.y, building.id, *check.research).needs_university;
        if (!best || (access && !best_access) || (access == best_access && std::tuple{building.x, building.y, building.id} < std::tuple{best->x,best->y,best->id})) {
            best = SelectedBuilding{selection.island, building.id, building.x, building.y, building.rotation};
            best_access = access;
        }
    }
    return best;
}

bool MapView::click_shipyard(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0 || house_details_ || save_browser_ || audio_page_ != AudioPage::None) return false;
    const auto yard = selected_shipyard();
    if (!yard || !contains(layout_.panel, x, y) || y < side_content_top()) return false;
    if (contains(shipyard_button(2), x, y)) { leave_shipyard(); return true; }
    if (contains(shipyard_button(3), x, y)) {
        const auto sel = *selected_building_;
        const auto& land = islands_[static_cast<std::size_t>(sel.island)];
        for (const auto& building : land.buildings) if (building.x == sel.x && building.y == sel.y && building.id == sel.id) {
            focus_building(land, building); break;
        }
        return true;
    }
    const auto selection = *selected_building_;
    sync_shipyard_choice(*yard);
    const auto key = std::tuple{selection.island, selection.x, selection.y};
    const bool working = economy_.ship_orders.contains(key);
    const auto stamp = std::tuple{selection.island, selection.x, selection.y, shipyard_figure_, working};
    if (shipyard_drawn_ != stamp) return true;
    const auto types = assets::shipyard_types(world(), yard->id);
    if (!working) for (std::size_t i = 0; i < types.size(); ++i) {
        if (!contains(shipyard_type_button(static_cast<int>(i), static_cast<int>(types.size())), x, y)) continue;
        shipyard_figure_ = types[i]->figure; shipyard_drawn_.reset(); return true;
    }
    if (!working && contains(shipyard_button(4), x, y)) {
        if (const auto school = shipyard_research_site()) {
            const auto check = assets::check_ship_order(economy_, world(), object_lookup(), selection.island, selection.x, selection.y, shipyard_figure_);
            if (check.state == assets::ShipOrderState::NeedsResearch && check.research) {
                select_city(yard->city);
                selected_building_ = *school;
                reveal_research_topic(*check.research);
                const auto& land = islands_[static_cast<std::size_t>(school->island)];
                for (const auto& building : land.buildings) if (building.id == school->id && building.x == school->x && building.y == school->y) {
                    focus_building(land, building); break;
                }
                make_building_picture(); shipyard_drawn_.reset();
            }
        }
        return true;
    }
    if (const auto* type = assets::find_ship_type(world(), shipyard_figure_)) {
        int row = 1;
        for (const auto& [ware, tons] : type->materials) {
            if (tons <= 0) continue;
            if (!contains(shipyard_cost_row(row++), x, y)) continue;
            const auto found = std::ranges::find(ware_types_, ware);
            if (found != ware_types_.end()) {
                selected_building_.reset(); building_picture_.reset(); house_details_ = false;
                select_city(yard->city); open_city_ware(static_cast<int>(found-ware_types_.begin()), false);
                shipyard_drawn_.reset();
            }
            return true;
        }
    }
    assets::Action action; action.island=selection.island; action.x=selection.x; action.y=selection.y;
    if (working) {
        if (!contains(shipyard_button(1), x, y)) return true;
        if (!assets::cancel_ship(economy_, world(), object_lookup(), selection.island, selection.x, selection.y)) return true;
        action.kind = assets::Action::Kind::CancelShip;
        build_message_ = "Order cancelled";
    } else {
        if (!contains(shipyard_button(0), x, y)) return true;
        if (!assets::order_ship(economy_, world(), object_lookup(), selection.island, selection.x, selection.y, shipyard_figure_)) return true;
        action.kind = assets::Action::Kind::BuildShip; action.figure=shipyard_figure_;
        build_message_.clear();
    }
    shipyard_drawn_.reset();
    log_wait(); actions_.push_back(action); summarise_cities();
    if (save_path_) save_game(*save_path_);
    return true;
}

bool MapView::handle_shipyard_keys(const SDL_Event& event) {
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) shipyard_escape_held_ = false;
    if (event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE && shipyard_escape_held_) { shipyard_escape_held_ = false; return true; }
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && shipyard_escape_held_) return true;
    if ((event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_MOUSE_WHEEL) || !hud_active() || build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0 ||
        house_details_ || save_browser_ || audio_page_ != AudioPage::None) return false;
    const auto yard = selected_shipyard();
    if (!yard) return false;
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) { shipyard_escape_held_ = true; leave_shipyard(); return true; }
    const SDL_FPoint point = event.type == SDL_EVENT_MOUSE_WHEEL ? SDL_FPoint{event.wheel.mouse_x,event.wheel.mouse_y} : SDL_FPoint{mouse_x_,mouse_y_};
    if (!SDL_PointInRectFloat(&point, &layout_.panel) || point.y < side_content_top()) return false;
    sync_shipyard_choice(*yard);
    const auto key = std::tuple{selected_building_->island,selected_building_->x,selected_building_->y};
    const bool working = economy_.ship_orders.contains(key);
    if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        const auto bar = shipyard_type_button(0, 1);
        const auto types = assets::shipyard_types(world(), yard->id);
        if (!working && !types.empty() && SDL_PointInRectFloat(&point, &bar) && event.wheel.integer_y != 0) {
            const auto found = std::ranges::find_if(types, [&](const auto* type) { return type->figure == shipyard_figure_; });
            const int index = found == types.end() ? 0 : static_cast<int>(found-types.begin());
            const auto next = std::clamp(static_cast<long long>(index)-event.wheel.integer_y, 0LL, static_cast<long long>(types.size())-1);
            shipyard_figure_ = types[static_cast<std::size_t>(next)]->figure;
            shipyard_drawn_.reset();
        }
        return true;
    }
    if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) {
        if (!event.key.repeat && !working) { const auto box=shipyard_button(0); click_shipyard(box.x+box.w/2,box.y+box.h/2); }
        return true;
    }
    if (event.key.key != SDLK_LEFT && event.key.key != SDLK_RIGHT && event.key.key != SDLK_HOME && event.key.key != SDLK_END &&
        event.key.key != SDLK_PAGEUP && event.key.key != SDLK_PAGEDOWN) return false;
    const auto types = assets::shipyard_types(world(),yard->id);
    if (working || types.empty()) return true;
    const auto found=std::ranges::find_if(types,[&](const auto* type){return type->figure==shipyard_figure_;});
    const int count=static_cast<int>(types.size()), index=found==types.end()?0:static_cast<int>(found-types.begin());
    const int next=event.key.key==SDLK_HOME?0:event.key.key==SDLK_END?count-1:
        std::clamp(index+(event.key.key==SDLK_LEFT || event.key.key==SDLK_PAGEUP?-1:1),0,count-1);
    shipyard_figure_=types[static_cast<std::size_t>(next)]->figure; shipyard_drawn_.reset();
    return true;
}

bool MapView::ship_orders_available() const {
    return ship_cargo_visible() && owns_selected_ship() && economy_.economy_rules >= assets::EconomyRules::Shipyards;
}

SDL_FRect MapView::ship_route_button() const {
    auto box = ship_route_row(0);
    if (ship_orders_available()) box.w = box.w*.64f - 4*layout_.scale;
    return box;
}

SDL_FRect MapView::ship_overboard_button() const {
    auto box = ship_route_row(0);
    box.x += box.w*.64f;
    box.w *= .36f;
    return box;
}

SDL_FRect MapView::ship_name_box() const {
    const float s = layout_.scale;
    return {layout_.panel.x + 2*s, layout_.panel.y + 63*s, 241*s, 48*s};
}

void MapView::finish_ship_name(bool apply) {
    if (!ship_name_edit_) return;
    const auto edit = *ship_name_edit_;
    ship_name_edit_.reset();
    SDL_StopTextInput(window_);
    if (!apply || !assets::rename_ship(world(), edit.unit, edit.text)) return;
    log_wait();
    assets::Action action;
    action.kind = assets::Action::Kind::RenameShip;
    action.unit = edit.unit;
    action.name = units_[static_cast<std::size_t>(edit.unit)].name;
    actions_.push_back(action);
    if (save_path_) save_game(*save_path_);
}

bool MapView::handle_ship_orders(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE && ship_name_escape_held_) {
        ship_name_escape_held_ = false;
        return true;
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) ship_name_escape_held_ = false;
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && ship_name_escape_held_) return true;
    const bool available = ship_orders_available() && !save_browser_ && audio_page_ == AudioPage::None;
    if (!available || event.type == SDL_EVENT_WINDOW_FOCUS_LOST || (ship_name_edit_ && ship_name_edit_->unit != selected_unit_)) {
        finish_ship_name(false);
        overboard_confirm_ = -1;
        return false;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const float x = event.button.x, y = event.button.y;
        const bool left = event.button.button == SDL_BUTTON_LEFT;
        const bool asked = overboard_confirm_ == selected_unit_;
        overboard_confirm_ = -1;
        if (left && contains(ship_name_box(), x, y)) {
            if (!ship_name_edit_ && SDL_StartTextInput(window_)) {
                ship_name_edit_ = ShipNameEdit{selected_unit_, units_[static_cast<std::size_t>(selected_unit_)].name};
                const auto box = ship_name_box();
                const SDL_Rect area{static_cast<int>(box.x), static_cast<int>(box.y), static_cast<int>(box.w), static_cast<int>(box.h)};
                SDL_SetTextInputArea(window_, &area, 0);
            }
            return true;
        }
        finish_ship_name(false);
        if (!left || !contains(ship_overboard_button(), x, y)) return false;
        const auto& ship = units_[static_cast<std::size_t>(selected_unit_)];
        if (ship.trade) {
            build_message_ = "Delete the trade route first";
        } else if (ship.cargo.empty()) {
            build_message_ = "No cargo on board";
        } else if (!asked) {
            overboard_confirm_ = selected_unit_;
            build_message_ = "Click again: all cargo is lost";
        } else if (const int tons = assets::jettison(world(), selected_unit_); tons > 0) {
            build_message_ = std::to_string(tons) + " t thrown overboard";
            log_wait();
            assets::Action action;
            action.kind = assets::Action::Kind::Jettison;
            action.unit = selected_unit_;
            actions_.push_back(action);
            if (save_path_) save_game(*save_path_);
        }
        return true;
    }
    if (!ship_name_edit_) return false;
    auto& text = ship_name_edit_->text;
    const auto append = [&](const char* added) {
        // Spaces at the end stay while typing; the name is cleaned when it is given. A text that does
        // not fit is refused whole.
        std::string cleaned;
        for (const char* c = added; *c; ++c) {
            if (static_cast<unsigned char>(*c) >= 32 && *c != 127 && *c != '#') cleaned += *c;
        }
        if (text.size() + cleaned.size() <= assets::kShipNameBytes) text += cleaned;
    };
    if (event.type == SDL_EVENT_TEXT_INPUT) { append(event.text.text); return true; }
    if (event.type == SDL_EVENT_TEXT_EDITING) return true;
    if (event.type != SDL_EVENT_KEY_DOWN) return false;
    const auto key = event.key.key;
    const bool command = (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    if (key == SDLK_ESCAPE) {
        ship_name_escape_held_ = true;
        finish_ship_name(false);
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        if (!event.key.repeat) finish_ship_name(true);
    } else if (key == SDLK_BACKSPACE) {
        if (command) text.clear();
        else if (!text.empty()) {
            auto last = text.size() - 1;
            while (last && (static_cast<unsigned char>(text[last]) & 0xc0) == 0x80) --last;
            text.resize(last);
        }
    } else if (command && key == SDLK_V) {
        if (char* pasted = SDL_GetClipboardText()) { append(pasted); SDL_free(pasted); }
    }
    return true;  // game shortcuts wait while a name is typed
}

}  // namespace a1503::app
