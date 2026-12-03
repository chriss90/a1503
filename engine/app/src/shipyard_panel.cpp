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
    return yard ? std::optional(yard) : std::nullopt;
}

SDL_FRect MapView::shipyard_button(int row) const {
    return hud_.on_building_panel(layout_, {16, 212.0f + 70.0f * static_cast<float>(row), 188, 23});
}

void MapView::draw_shipyard(const assets::Shipyard& yard) {
    const float s = layout_.scale, small = .95f*s;
    const auto background = hud_.on_building_panel(layout_, {12, 203, 196, 221});
    SDL_SetRenderDrawColor(renderer_, 31, 26, 21, 255);
    SDL_RenderFillRect(renderer_, &background);
    const auto& sel = *selected_building_;
    const auto order = economy_.ship_orders.find({sel.island, sel.x, sel.y});
    if (order != economy_.ship_orders.end()) {
        const auto& work = order->second;
        const auto* type = assets::find_ship_type(world(), work.figure);
        const auto bar = shipyard_button(0);
        draw_panel_button(bar, type ? ship_type_name(type->size) : "Ship", true, true);
        const float part = work.seconds > 0 ? static_cast<float>(work.seconds - work.seconds_left)/static_cast<float>(work.seconds) : 1;
        const SDL_FRect done{bar.x + 2*s, bar.y + bar.h - 4*s, (bar.w - 4*s)*std::clamp(part, 0.0f, 1.0f), 3*s};
        SDL_SetRenderDrawColor(renderer_, kGold.r, kGold.g, kGold.b, 255);
        SDL_RenderFillRect(renderer_, &done);
        draw_wrapped(bar.x, bar.y + bar.h + 5*s, bar.w, s, kWhite, work.seconds_left > 0
            ? "Under construction, " + std::to_string(work.seconds_left) + " s left" : "Finished, waiting for free water");
        draw_panel_button(shipyard_button(1), "Cancel (full refund)");
        if (!build_message_.empty()) draw_wrapped(bar.x, shipyard_button(1).y + bar.h + 5*s, bar.w, s, kGold, build_message_);
        return;
    }
    const auto types = assets::shipyard_types(world(), yard.id);
    if (types.empty()) draw_wrapped(shipyard_button(0).x, shipyard_button(0).y, shipyard_button(0).w, s, kGrey, "No ship data in this installation");
    const auto ware_name = [&](const std::string& ware) {
        const auto found = std::ranges::find(ware_types_, ware);
        const auto index = static_cast<std::size_t>(found - ware_types_.begin());
        return index < ware_names_.size() ? ware_names_[index] : ware;
    };
    for (std::size_t i = 0; i < types.size() && i < 3; ++i) {
        const auto& type = *types[i];
        const auto check = assets::check_ship_order(economy_, world(), object_lookup(), sel.island, sel.x, sel.y, type.figure);
        const auto box = shipyard_button(static_cast<int>(i));
        draw_panel_button(box, ship_type_name(type.size), check.ok());
        std::string costs = std::to_string(type.gold) + " gold";
        for (const auto& [ware, tons] : type.materials) costs += ", " + std::to_string(tons) + " " + ware_name(ware);
        float y = draw_wrapped(box.x, box.y + box.h + 3*s, box.w, small, kWhite, costs);
        std::string note = std::to_string(type.holds) + " holds, " + std::to_string(assets::ship_build_seconds(type)) + " s, upkeep " +
            std::to_string(type.upkeep);
        if (check.state == assets::ShipOrderState::NeedsResearch) {
            note = "Research " + std::string(assets::research_name(*check.research)) + " first";
        } else if (check.state == assets::ShipOrderState::MissingCosts) {
            note = "Missing";
            const auto& stock = cities_[static_cast<std::size_t>(yard.city)].stock;
            const auto gold = type.gold - players_[static_cast<std::size_t>(human_player())].money;
            if (gold > 0) note += " " + std::to_string(gold) + " gold";
            for (const auto& [ware, tons] : type.materials) {
                const auto index = static_cast<std::size_t>(std::ranges::find(ware_types_, ware) - ware_types_.begin());
                const int lacking = tons - (index < stock.size() ? stock[index] : 0);
                if (lacking > 0) note += (note == "Missing" ? " " : ", ") + std::to_string(lacking) + " " + ware_name(ware);
            }
        }
        draw_wrapped(box.x, y, box.w, small, check.ok() ? kGold : kGrey, note);
    }
}

bool MapView::click_shipyard(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0 || house_details_) return false;
    const auto yard = selected_shipyard();
    if (!yard) return false;
    const auto& sel = *selected_building_;
    assets::Action action;
    action.island = sel.island;
    action.x = sel.x;
    action.y = sel.y;
    if (economy_.ship_orders.contains({sel.island, sel.x, sel.y})) {
        if (!contains(shipyard_button(1), x, y)) return false;
        if (!assets::cancel_ship(economy_, world(), object_lookup(), sel.island, sel.x, sel.y)) return true;
        action.kind = assets::Action::Kind::CancelShip;
        build_message_ = "Order cancelled";
    } else {
        const auto types = assets::shipyard_types(world(), yard->id);
        std::size_t row = 0;
        while (row < types.size() && !contains(shipyard_button(static_cast<int>(row)), x, y)) ++row;
        if (row >= types.size()) return false;
        if (!assets::order_ship(economy_, world(), object_lookup(), sel.island, sel.x, sel.y, types[row]->figure)) return true;
        action.kind = assets::Action::Kind::BuildShip;
        action.figure = types[row]->figure;
        build_message_.clear();
    }
    log_wait();
    actions_.push_back(action);
    summarise_cities();
    if (save_path_) save_game(*save_path_);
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
