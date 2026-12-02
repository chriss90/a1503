// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>

namespace a1503::app {

namespace {

std::string resource_name(const std::string& raw) {
    static const std::map<std::string, std::string> names{
        {"BAUM", "Trees"}, {"GRAS", "Pasture"}, {"FARBBAUM", "Indigo"},
        {"FLACHSBAUM", "Flax"}, {"KARTOFFEL", "Potatoes"}, {"GETREIDE", "Grain"},
        {"WEINTRAUBEN", "Grapes"}, {"HOPFENBAUM", "Hops"}, {"ZUCKERROHR", "Sugar cane"},
        {"BAUMWOLLE", "Cotton"}, {"GEWUERZBAUM", "Spices"}, {"TABAKBAUM", "Tobacco"},
        {"SEIDENRAUPE", "Silkworms"}, {"KR\xC4UTER", "Medicinal herbs"}};
    const auto found = names.find(raw);
    return found == names.end() ? "Natural resources" : found->second;
}

}  // namespace

SDL_FRect MapView::production_details_button() const {
    const auto list = city_production_list();
    const float s = layout_.scale;
    return {list.area.x + 40*s, list.previous.y, list.area.w - 80*s, list.previous.h};
}

const assets::IslandObject* MapView::selected_production_site() const {
    if (!owns_city(selected_city_) || !production_cursor_) return nullptr;
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    if (city.island < 0 || static_cast<std::size_t>(city.island) >= islands_.size()) return nullptr;
    const auto& buildings = islands_[static_cast<std::size_t>(city.island)].buildings;
    const auto found = std::ranges::find_if(buildings, [&](const auto& site) {
        return std::tuple{site.x, site.y, site.id} == *production_cursor_ && city.owns(site.x, site.y);
    });
    if (found == buildings.end()) return nullptr;
    const auto* info = objects_.object(found->id);
    if (!info) return nullptr;
    const auto lines = assets::production_lines(*info, ware_types_, economy_.economy_rules);
    return lines[0].product >= 0 || lines[1].product >= 0 ? &*found : nullptr;
}

SDL_FRect MapView::production_detail_card(int line) const {
    const float s = layout_.scale;
    return {layout_.panel.x + 12*s, side_content_top() + (80 + line*150)*s, layout_.panel.w - 24*s, 144*s};
}

SDL_FRect MapView::production_detail_action(int action) const {
    if (action < 0) {
        auto rect = production_sort_button();
        rect.y = side_content_top() + 43*layout_.scale;
        return rect;
    }
    if (action > 1) {
        auto rect = production_problems_button();
        rect.y = side_content_top() + 43*layout_.scale;
        return rect;
    }
    const auto card = production_detail_card(action);
    const float s = layout_.scale;
    return {card.x + 5*s, card.y + 112*s, (card.w - 16*s)/2, 25*s};
}

SDL_FRect MapView::production_ware_filter_button() const {
    const float s = layout_.scale;
    return {layout_.panel.x + 12*s, side_content_top() + 142*s, layout_.panel.w - 24*s, 25*s};
}

SDL_FRect MapView::production_supplier_button(int line) const {
    auto button = production_detail_action(line);
    button.x += button.w + 6*layout_.scale;
    return button;
}

bool MapView::open_production_suppliers(int ware) {
    return open_production_chain(ware, false);
}


SDL_FRect MapView::production_detail_ware(int line, bool input) const {
    const auto card = production_detail_card(line);
    const float s = layout_.scale;
    return {card.x + 5*s, card.y + (input ? 43 : 60)*s, card.w - 10*s, 17*s};
}

bool MapView::open_production_ware(int ware, bool trade) {
    return owns_city(selected_city_) && open_city_ware(ware, trade);
}

void MapView::draw_production_details() {
    const auto* site = selected_production_site();
    if (!site) return;
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    const auto* info = objects_.object(site->id);
    const float s = layout_.scale;
    const float ts = s < 0.78f ? std::min(1.45f*s, 0.98f) : 1.15f*s;
    const auto lines = assets::production_lines(*info, ware_types_, economy_.economy_rules);
    const bool available = assets::production_site(world(), object_lookup(), city.island, site->x, site->y, site->id) != nullptr;
    draw_panel_button(production_detail_action(-1), "Back to workplaces");
    draw_panel_button(production_detail_action(2), site->production.paused ? "Run" : "Pause", available, site->production.paused);
    const auto ware_name = [&](int ware) {
        return ware >= 0 && static_cast<std::size_t>(ware) < ware_names_.size() ? ware_names_[static_cast<std::size_t>(ware)] : std::string("Unknown");
    };
    const auto progress = assets::production_cycle_percent(economy_, city.island, *info, *site, ware_types_);
    for (int line = 0; line < 2; ++line) {
        const auto i = static_cast<std::size_t>(line);
        if (lines[i].product < 0) continue;
        const auto card = production_detail_card(line);
        if (auto* tile = hud_.texture("DIPLISTE_UNTERGRUND#0")) SDL_RenderTexture(renderer_, tile, nullptr, &card);
        else draw_panel_button(card, "");
        const auto text = [&](float offset, const std::string& value, SDL_Color color) {
            draw_text(renderer_, card.x + 5*s, card.y + offset*s, ts, color, fit_text(value, card.w - 10*s, ts));
        };
        const int product = lines[i].product;
        if (static_cast<std::size_t>(product) < ware_icon_.size() && ware_icon_[static_cast<std::size_t>(product)] >= 0)
            hud_.draw_ware_icon(static_cast<std::size_t>(ware_icon_[static_cast<std::size_t>(product)]), {card.x + 4*s, card.y + 3*s, 25*s, 25*s});
        draw_text(renderer_, card.x + 34*s, card.y + 8*s, ts, kGold, fit_text(ware_name(product), card.w - 39*s, ts));
        const bool controls = economy_.economy_rules >= assets::EconomyRules::ProductionControls;
        const bool paused = controls && site->production.paused;
        const bool enabled = !controls || (line ? site->production.secondary : site->production.primary);
        const auto issue = site->production_issue[i];
        const std::string state = paused ? "Production paused" : !enabled ? "Product disabled" :
            issue != assets::ProductionIssue::None ? assets::production_issue_name(issue) :
            site->production_state[i] == assets::ProductionState::Working ? "Producing" : "Not assessed yet";
        text(29, state, enabled && !paused && issue != assets::ProductionIssue::None && issue != assets::ProductionIssue::ResourcesGrowing ? kRed : kWhite);
        const int input = lines[i].input;
        const std::string raw = line ? info->secondary_raw : info->raw;
        if (input >= 0) {
            const int stock = static_cast<std::size_t>(input) < city.stock.size() ? city.stock[static_cast<std::size_t>(input)] : 0;
            text(46, "Trade input: " + ware_name(input) + " (" + std::to_string(stock) + " t)", kGold);
        } else if (assets::mountain_resource(info->id) != assets::MountainResource::None) text(46, "Resource: Mountain deposit", kGrey);
        else text(46, raw.empty() || raw == "UNUSED" ? "No input required" : "Resource: " + resource_name(raw), kGrey);
        const int city_stock = static_cast<std::size_t>(product) < city.stock.size() ? city.stock[static_cast<std::size_t>(product)] : 0;
        text(63, "Stock " + std::to_string(line ? site->secondary_stock : site->local_stock) + " t / City " + std::to_string(city_stock) + " t", kGold);
        const auto collection = site->collection_state[i];
        const auto depot = production_collection_depot(*site, line);
        const bool route = depot && economy_.collection_carts.at(*depot).route.size() > 1;
        const bool inspecting = production_collection_line_ == line;
        if (route || inspecting) {
            const auto time = depot ? " " + std::to_string(economy_.collection_carts.at(*depot).delivery_second - economy_.seconds) + " s" : std::string{};
            draw_panel_button(production_collection_button(line), (inspecting ? "Hide route" : "Show route") + time, true, inspecting);
        } else text(80, production_collection_text(*site, line), collection == assets::CollectionState::NoRoad ||
                    collection == assets::CollectionState::NoMarket ? kRed : kGrey);
        const int percent = progress[i];
        text(97, "Cycle " + std::to_string(percent) + "%", kWhite);
        draw_panel_button(production_detail_action(line), enabled ? "Product on" : "Product off", available, enabled);
        const bool natural = input < 0 && !raw.empty() && raw != "UNUSED";
        draw_panel_button(production_supplier_button(line), natural ? "Resources" : "Suppliers",
                          natural ? site->natural_inputs[i].required > 0 : input >= 0);
    }
}

bool MapView::click_production_details(float x, float y, bool right) {
    if (production_resource_line_ >= 0) return click_production_resources(x, y, right);
    if (right) return true;
    const SDL_FPoint point{x,y};
    const auto hit = [&](int action) { const auto rect = production_detail_action(action); return SDL_PointInRectFloat(&point, &rect); };
    if (hit(-1)) { production_details_ = false; return true; }
    const auto* site = selected_production_site();
    if (!site) { production_details_ = false; return true; }
    const auto lines = assets::production_lines(*objects_.object(site->id), ware_types_, economy_.economy_rules);
    for (int line = 0; line < 2; ++line) {
        const auto i = static_cast<std::size_t>(line);
        if (lines[i].product < 0) continue;
        const auto route = production_collection_button(line);
        if (SDL_PointInRectFloat(&point, &route)) {
            toggle_production_collection(line);
            return true;
        }
        const auto suppliers = production_supplier_button(line);
        if (SDL_PointInRectFloat(&point, &suppliers)) {
            if (lines[i].input < 0 && site->natural_inputs[i].required > 0) production_resource_line_ = line;
            else open_production_suppliers(lines[i].input);
            return true;
        }
        for (const bool input : {true, false}) {
            const auto link = production_detail_ware(line, input);
            if (SDL_PointInRectFloat(&point, &link)) {
                open_production_ware(input ? lines[i].input : lines[i].product, input);
                return true;
            }
        }
    }
    auto policy = site->production;
    if (hit(2)) policy.paused = !policy.paused;
    else {
        if (hit(0) && lines[0].product >= 0) policy.primary = !policy.primary;
        else if (hit(1) && lines[1].product >= 0) policy.secondary = !policy.secondary;
        else return true;
    }
    const int island = cities_[static_cast<std::size_t>(selected_city_)].island;
    apply_production_policy(island, *site, policy);
    return true;
}

SDL_FRect MapView::production_resource_button(int action) const {
    if (action == 0) return production_detail_action(-1);
    const float s = layout_.scale;
    return {layout_.panel.x + 12*s, side_content_top() + (310 + (action - 1)*34)*s, layout_.panel.w - 24*s, 26*s};
}

std::optional<std::pair<int, int>> MapView::production_resource_plant_choice() {
    const auto* site = selected_production_site();
    if (!site || production_resource_line_ < 0 || production_resource_line_ > 1 ||
        site->natural_inputs[static_cast<std::size_t>(production_resource_line_)].required <= 0) return std::nullopt;
    const auto* info = objects_.object(site->id);
    const auto& raw = production_resource_line_ ? info->secondary_raw : info->raw;
    load_build_menu();
    for (std::size_t tab = 0; tab < build_menu_.size(); ++tab) {
        const auto& buttons = build_menu_[tab].buttons;
        for (std::size_t button = 0; button < buttons.size(); ++button) {
            const auto* plant = objects_.object(menu_build_id(buttons[button]));
            if (!plant || !assets::is_planting_tool(*plant)) continue;
            const auto* mature = plant->id < 65535 ? objects_.object(static_cast<std::uint16_t>(plant->id + 1)) : nullptr;
            if (mature && mature->kind == "ROHSTOFF" && mature->ware == raw)
                return std::pair{static_cast<int>(tab), static_cast<int>(button)};
        }
    }
    return std::nullopt;
}

bool MapView::start_production_resource_planting() {
    const auto choice = production_resource_plant_choice();
    if (!choice) return false;
    const auto id = menu_build_id(build_menu_[static_cast<std::size_t>(choice->first)].buttons[static_cast<std::size_t>(choice->second)]);
    if (!unlocked(id)) return false;
    const auto* site = selected_production_site();
    const int island = cities_[static_cast<std::size_t>(selected_city_)].island;
    focus_building(islands_[static_cast<std::size_t>(island)], *site);
    if (!build_) toggle_build();
    if (!build_) return false;
    select_build_button(choice->first, choice->second);
    update_hover_at_mouse();
    return build_->plant;
}

const assets::IslandObject* MapView::production_growth_target() const {
    const auto* site = selected_production_site();
    if (!site || production_resource_line_ < 0 || production_resource_line_ > 1) return nullptr;
    const auto& status = site->natural_inputs[static_cast<std::size_t>(production_resource_line_)];
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    const auto& island = islands_[static_cast<std::size_t>(city.island)];
    if (status.next_ready_seconds < 0 || status.next_x < 0 || status.next_y < 0 ||
        status.next_x >= island.width || status.next_y >= island.height) return nullptr;
    const auto* info = objects_.object(site->id);
    const auto& raw = production_resource_line_ ? info->secondary_raw : info->raw;
    if (raw != "BAUM" && !city.owns(status.next_x, status.next_y)) return nullptr;
    const auto match = [&](const assets::IslandObject& record) {
        if (record.x != status.next_x || record.y != status.next_y || record.growth_seconds < 0 || record.id == 65535) return false;
        const auto* growing = objects_.object(record.id);
        const auto* mature = objects_.object(static_cast<std::uint16_t>(record.id + 1));
        return growing && (growing->kind == "ROHSTWACHS" || growing->id == 260) && growing->production_seconds > 0 &&
            mature && mature->kind == "ROHSTOFF" && mature->ware == raw;
    };
    const auto building = std::ranges::find_if(island.buildings, match);
    if (building != island.buildings.end()) return &*building;
    const auto object = std::ranges::find_if(island.objects, match);
    return object == island.objects.end() ? nullptr : &*object;
}

void MapView::draw_production_resources() {
    const auto* site = selected_production_site();
    if (!site || production_resource_line_ < 0 || production_resource_line_ > 1) return;
    const auto& status = site->natural_inputs[static_cast<std::size_t>(production_resource_line_)];
    const auto* info = objects_.object(site->id);
    const auto& raw = production_resource_line_ ? info->secondary_raw : info->raw;
    const float s = layout_.scale;
    const auto card = production_detail_card(0);
    const float ts = s < 0.78f ? std::min(1.45f*s, 0.98f) : 1.15f*s;
    draw_panel_button(production_resource_button(0), "Back to products");
    const int island = cities_[static_cast<std::size_t>(selected_city_)].island;
    const bool available = assets::production_site(world(), object_lookup(), island, site->x, site->y, site->id) != nullptr;
    draw_panel_button(production_detail_action(2), site->production.paused ? "Run" : "Pause", available, site->production.paused);
    draw_text(renderer_, card.x, card.y, ts, kGold, "Resource: " + resource_name(raw));
    const bool trees = raw == "BAUM";
    const std::array<std::pair<std::string, int>, 5> rows{{
        {trees ? "Mature trees" : "Ready (usable)", status.ready},
        {"Growing (usable)", status.growing}, {"Zero fertility", status.infertile},
        {"Not growing", status.dormant}, {trees ? "Trees per cycle" : "Full yield (100%)", status.required}}};
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const SDL_FRect rect{card.x, card.y + (30 + row*30)*s, card.w, 27*s};
        if (auto* tile = hud_.texture("DIPLISTE_UNTERGRUND#0")) SDL_RenderTexture(renderer_, tile, nullptr, &rect);
        draw_text(renderer_, rect.x + 5*s, rect.y + 7*s, ts, kWhite, fit_text(rows[row].first, rect.w - 45*s, ts));
        const auto value = std::to_string(rows[row].second);
        draw_text(renderer_, rect.x + rect.w - 5*s - text_width(value, ts), rect.y + 7*s, ts, kGold, value);
    }
    const auto next = status.next_ready_seconds >= 0 ? "Next ready in " + std::to_string(status.next_ready_seconds) + " s" : "No usable growth";
    draw_text(renderer_, card.x, card.y + 195*s, ts, kGold, fit_text(next, card.w, ts));
    draw_panel_button(production_resource_button(1), "Show next growing resource", production_growth_target() != nullptr);
    draw_panel_button(production_resource_button(2), "Show workplace");
    const auto choice = production_resource_plant_choice();
    const bool plantable = choice && unlocked(menu_build_id(build_menu_[static_cast<std::size_t>(choice->first)].buttons[static_cast<std::size_t>(choice->second)]));
    draw_panel_button(production_resource_button(3), "Plant " + resource_name(raw), plantable);
}

bool MapView::click_production_resources(float x, float y, bool right) {
    if (right) return true;
    const SDL_FPoint point{x, y};
    const auto hit = [&](const SDL_FRect& rect) { return SDL_PointInRectFloat(&point, &rect); };
    if (hit(production_resource_button(0))) { production_resource_line_ = -1; return true; }
    const auto* site = selected_production_site();
    if (!site || production_resource_line_ < 0 || production_resource_line_ > 1) {
        production_resource_line_ = -1;
        return true;
    }
    const int index = cities_[static_cast<std::size_t>(selected_city_)].island;
    const auto& island = islands_[static_cast<std::size_t>(index)];
    if (hit(production_detail_action(2))) {
        auto policy = site->production;
        policy.paused = !policy.paused;
        apply_production_policy(index, *site, policy);
    } else if (hit(production_resource_button(3))) start_production_resource_planting();
    else if (hit(production_resource_button(2))) focus_building(island, *site);
    else if (hit(production_resource_button(1))) {
        if (const auto* target = production_growth_target()) {
            camera_.center = {static_cast<float>(island.x + target->x) + 0.5f,
                              static_cast<float>(island.y + target->y) + 0.5f};
            update_hover_at_mouse();
        }
    }
    return true;
}

}  // namespace a1503::app
