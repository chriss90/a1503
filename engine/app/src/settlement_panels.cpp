// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace a1503::app {

namespace {

constexpr SDL_Color kCyan{120, 220, 255, 255};
constexpr const char* kMoods[] = {"Very unhappy", "Unhappy", "Content", "Happy", "Very happy"};

const char* mood_name(int mood) { return kMoods[std::clamp(mood, -2, 2) + 2]; }
int last_page_start(int count, int visible) { return std::max(0, count - visible); }

bool hit(SDL_FRect rect, float x, float y) {
    const SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &rect);
}

bool scenario_offers(const std::vector<assets::ScenarioTradeEntry>& entries, int ware) {
    return std::ranges::any_of(entries, [&](const auto& entry) { return entry.ware == ware; });
}

}  // namespace

void MapView::select_city(int city) {
    if (selected_city_ == city) return;
    selected_city_ = city;
    city_page_ = CityPage::Overview;
    city_ware_first_ = 0;
    city_ware_ = -1;
}

bool MapView::owns_city(int city) const {
    const int player = human_player();
    return player >= 0 && city >= 0 && static_cast<std::size_t>(city) < cities_.size() &&
           cities_[static_cast<std::size_t>(city)].player == players_[static_cast<std::size_t>(player)].number;
}

bool MapView::city_panel_visible() const {
    return hud_active() && !build_ && side_tab_ == SideTab::Info && !selected_building_ && selected_unit_ < 0 &&
           selected_city_ >= 0 && static_cast<std::size_t>(selected_city_) < cities_.size();
}

SDL_FRect MapView::city_page_tab(CityPage page) const {
    const float s = layout_.scale;
    const float w = (layout_.panel.w - 32 * s) / 3;
    return {layout_.panel.x + 12 * s + static_cast<float>(page) * (w + 4 * s), side_content_top() + 6 * s, w, 26 * s};
}

MapView::SideList MapView::side_list(float top, float row_height) const {
    const auto& panel = layout_.panel;
    const float s = layout_.scale;
    const float footer = panel.y + panel.h - 45 * s;
    const float x = panel.x + 12 * s;
    const auto rows = std::max(0, static_cast<int>((footer - 5 * s - top) / row_height));
    return {{x, top, panel.w - 24 * s, static_cast<float>(rows) * row_height},
            {x, footer, 34 * s, 26 * s}, {panel.x + panel.w - 46 * s, footer, 34 * s, 26 * s}, row_height, rows};
}

MapView::SideList MapView::city_ware_list() const {
    const float s = layout_.scale;
    return side_list(side_content_top() + (city_page_ == CityPage::Trade ? 128 : 76) * s, 32 * s);
}

std::vector<int> MapView::city_wares() const {
    std::vector<int> result;
    for (std::size_t i = 0; i < ware_types_.size(); ++i) {
        if (ware_types_[i] != "UNUSED") result.push_back(static_cast<int>(i));
    }
    return result;
}

std::string MapView::need_label(const std::string& name) const {
    const auto ware = std::ranges::find(ware_types_, name);
    if (ware != ware_types_.end()) {
        const auto i = static_cast<std::size_t>(ware - ware_types_.begin());
        if (i < ware_names_.size()) return ware_names_[i];
    }
    static const std::map<std::string, const char*, std::less<>> labels = {
        {"WIRTSHAUS", "Tavern"}, {"KAPELLE", "Chapel"}, {"KIRCHE", "Church"}, {"SCHULE", "School"},
        {"HOCHSCHULE", "University"}, {"BADEHAUS", "Bathhouse"}, {"THEATER", "Theatre"}, {"PARK", "Park"}};
    const auto label = labels.find(name);
    return label == labels.end() ? name : label->second;
}

bool MapView::change_city_trade(int ware, bool buy) {
    if (!owns_city(selected_city_)) return false;
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    assets::Action action;
    action.kind = buy ? assets::Action::Kind::Buy : assets::Action::Kind::Sell;
    action.city = selected_city_;
    action.ware = ware;
    if (buy) {
        const auto setting = city.buying.find(ware);
        action.keep = setting == city.buying.end() ? 20 : setting->second == 20 ? 50 : -1;
        if (!assets::set_buying(world(), selected_city_, ware, action.keep)) return false;
    } else {
        const auto setting = city.selling.find(ware);
        action.keep = setting == city.selling.end() ? 50 : setting->second == 50 ? 20 : setting->second == 20 ? 0 : -1;
        if (!assets::set_selling(world(), selected_city_, ware, action.keep)) return false;
    }
    log_wait();
    actions_.push_back(action);
    if (save_path_) save_game(*save_path_);
    return true;
}

static SDL_FRect trade_button(SDL_FRect panel, float top, float scale, bool buy) {
    const float width = (panel.w - 28 * scale) / 2;
    return {panel.x + 12 * scale + (buy ? 0 : width + 4 * scale), top + 65 * scale, width, 26 * scale};
}

bool MapView::click_city_panel(float x, float y, bool right) {
    if (!city_panel_visible()) return false;
    if (!right) {
        for (const auto page : {CityPage::Overview, CityPage::Warehouse, CityPage::Trade}) {
            if (!hit(city_page_tab(page), x, y)) continue;
            city_page_ = page;
            return true;
        }
    }
    if (city_page_ == CityPage::Overview) return false;
    const auto list = city_ware_list();
    const auto wares = city_wares();
    const int max_first = last_page_start(static_cast<int>(wares.size()), list.rows);
    city_ware_first_ = std::clamp(city_ware_first_, 0, max_first);
    const float s = layout_.scale;
    if (!right && (hit(list.previous, x, y) || hit(list.next, x, y))) {
        city_ware_first_ = std::clamp(city_ware_first_ + (hit(list.next, x, y) ? list.rows : -list.rows), 0, max_first);
        return true;
    }
    if (!right && city_page_ == CityPage::Trade && city_ware_ >= 0) {
        for (bool buy : {true, false}) {
            if (hit(trade_button(layout_.panel, side_content_top(), s, buy), x, y)) return change_city_trade(city_ware_, buy);
        }
    }
    if (!hit(list.area, x, y)) return false;
    const auto index = static_cast<std::size_t>(city_ware_first_ + static_cast<int>((y - list.area.y) / list.row_height));
    if (index >= wares.size()) return false;
    city_ware_ = wares[index];
    // Keep the warehouse icon shortcuts; the rest of the row only selects the ware.
    if (city_page_ == CityPage::Warehouse && x < list.area.x + 32 * s) change_city_trade(city_ware_, right);
    return true;
}

bool MapView::scroll_city_panel(float x, float y, int steps) {
    if (!city_panel_visible() || city_page_ == CityPage::Overview || !hit(layout_.panel, x, y)) return false;
    const int maximum = last_page_start(static_cast<int>(city_wares().size()), city_ware_list().rows);
    city_ware_first_ = std::clamp(city_ware_first_ - steps, 0, maximum);
    return true;
}

void MapView::draw_city_side_panel() {
    if (!city_panel_visible()) {
        draw_founding_hint();
        return;
    }
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    const auto& c = assets::kPlayerColours[static_cast<std::size_t>(city_colour(city))];
    draw_side_page("VIEWINFOPIONIERMAIN_BK", city.name, {c.r, c.g, c.b, 255});
    draw_panel_button(city_page_tab(CityPage::Overview), "Overview", true, city_page_ == CityPage::Overview);
    draw_panel_button(city_page_tab(CityPage::Warehouse), "Stock", true, city_page_ == CityPage::Warehouse);
    draw_panel_button(city_page_tab(CityPage::Trade), "Trade", true, city_page_ == CityPage::Trade);
    if (city_page_ == CityPage::Overview) draw_city_overview(city);
    else draw_city_wares(city);
}

void MapView::draw_city_overview(const assets::City& city) {
    const float s = layout_.scale, x = layout_.panel.x + 14 * s, width = layout_.panel.w - 28 * s;
    float y = side_content_top() + 43 * s;
    const auto row = [&](const std::string& text, SDL_Color color = kWhite) {
        y = draw_wrapped(x, y, width, s, color, text) + 4 * s;
    };
    const auto owner = std::ranges::find(players_, city.player, &assets::Player::number);
    row(owner == players_.end() ? "Player " + std::to_string(city.player) : (owner->name.empty() ? owner->alias : owner->name));
    int fields = 0;
    for (const auto& block : city.territory) fields += std::popcount(block.mask);
    const auto index = static_cast<std::size_t>(selected_city_);
    row(std::to_string(fields) + " fields, " + std::to_string(index < summaries_.size() ? summaries_[index].total : 0) + " buildings", kGrey);
    if (bgruppen_) {
        std::int64_t value = 0;
        for (std::size_t i = 0; i < std::min(city.stock.size(), ware_types_.size()); ++i) {
            const auto price = bgruppen_->prices.find(ware_types_[i]);
            if (price != bgruppen_->prices.end()) value += static_cast<std::int64_t>(price->second) * city.stock[i];
        }
        row("Stock value " + std::to_string(value) + " gold", kGrey);
    }
    if (!owns_city(selected_city_)) return;
    if (economy_.economy_rules >= assets::EconomyRules::OreReserves && city.island >= 0 &&
        static_cast<std::size_t>(city.island) < islands_.size()) {
        const auto& island = islands_[static_cast<std::size_t>(city.island)];
        std::set<std::pair<int, int>> depleted;
        for (const auto& b : island.buildings) {
            if (city.owns(b.x, b.y) && is_depleted_mine(island, b)) depleted.emplace(b.x, b.y);
        }
        if (!depleted.empty()) row(std::to_string(depleted.size()) + " depleted small mines | K to locate", kRed);
    }
    const auto sales = economy_.resident_sales.find(selected_city_);
    if (economy_.economy_rules >= assets::EconomyRules::ResidentSales) {
        row("Resident sales " + std::to_string(sales == economy_.resident_sales.end() ? 0 : sales->second.last_minute) + " gold / 60 s", kGold);
    }
    y += 8 * s;
    for (const auto& people : assets::city_people(economy_, world(), object_lookup(), selected_city_)) {
        if (people.houses == 0) continue;
        row(class_name(people.name) + "   " + std::to_string(std::llround(people.inhabitants)) + " residents");
        const auto mood = economy_.moods.find({selected_city_, people.name});
        std::string homes = std::to_string(people.houses) + (people.houses == 1 ? " house" : " houses");
        if (mood != economy_.moods.end()) homes += std::string("   ") + mood_name(mood->second);
        row(homes, mood != economy_.moods.end() && mood->second < 0 ? kRed : kGrey);
        std::string shortages;
        if (const auto* cls = bgruppen_ ? bgruppen_->find_class(people.name) : nullptr) {
            for (const auto& need : cls->needs) {
                const auto supply = economy_.supply.find({selected_city_, need.ware});
                if (!need.force || supply == economy_.supply.end() || supply->second >= 0.5) continue;
                if (!shortages.empty()) shortages += ", ";
                shortages += need_label(need.ware);
            }
        }
        if (!shortages.empty()) row(fit_text("Low supply  " + shortages, width, s), kRed);
        y += 4 * s;
    }
}

void MapView::draw_city_wares(const assets::City& city) {
    const auto list = city_ware_list();
    const auto wares = city_wares();
    const int count = static_cast<int>(wares.size());
    const auto first = std::clamp(city_ware_first_, 0, last_page_start(count, list.rows));
    const bool trade = city_page_ == CityPage::Trade;
    const bool own = owns_city(selected_city_);
    const float s = layout_.scale, top = side_content_top();
    const auto x = list.area.x, width = list.area.w;
    if (trade) {
        const auto purchase = city.buying.find(city_ware_);
        const auto sale = city.selling.find(city_ware_);
        std::string selected = city_ware_ >= 0 && static_cast<std::size_t>(city_ware_) < ware_names_.size()
            ? ware_names_[static_cast<std::size_t>(city_ware_)] : "Select a ware";
        if (!own) selected = "Trade offers in this scenario";
        draw_text(renderer_, x, top + 43 * s, s, kGold, fit_text(selected, width, s));
        if (own) {
            draw_panel_button(trade_button(layout_.panel, top, s, true),
                              purchase == city.buying.end() ? "Buy off" : "Buy to " + std::to_string(purchase->second) + " t",
                              city_ware_ >= 0, purchase != city.buying.end());
            draw_panel_button(trade_button(layout_.panel, top, s, false),
                              sale == city.selling.end() ? "Sell off" : "Keep " + std::to_string(sale->second) + " t",
                              city_ware_ >= 0, sale != city.selling.end());
            const auto bought = economy_.last_purchase.find(selected_city_);
            const auto sold = economy_.last_sale.find(selected_city_);
            const int in = bought == economy_.last_purchase.end() ? 0 : bought->second.first;
            const int out = sold == economy_.last_sale.end() ? 0 : sold->second.first;
            const auto text = bought == economy_.last_purchase.end() && sold == economy_.last_sale.end()
                ? "Trader visits every 5 min" : "Last visit  +" + std::to_string(in) + " t / -" + std::to_string(out) + " t";
            draw_text(renderer_, x, top + 101 * s, 0.9f * s, kWhite, text);
        }
    } else {
        draw_text(renderer_, x, top + 49 * s, 0.9f * s, kGold, "Ware");
        draw_text(renderer_, x + width - 40 * s, top + 49 * s, 0.9f * s, kGold, "Stock");
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    for (int i = first; i < std::min(first + list.rows, count); ++i) {
        const int ware = wares[static_cast<std::size_t>(i)];
        const auto w = static_cast<std::size_t>(ware);
        const float y = list.area.y + static_cast<float>(i - first) * list.row_height;
        const SDL_FRect rect{x, y, width, list.row_height - 2 * s};
        const bool active = city_ware_ == ware;
        SDL_SetRenderDrawColor(renderer_, 52, 40, 25, active ? 245 : 190);
        SDL_RenderFillRect(renderer_, &rect);
        if (active) {
            SDL_SetRenderDrawColor(renderer_, 200, 165, 90, 255);
            SDL_RenderRect(renderer_, &rect);
        }
        if (w < ware_icon_.size() && ware_icon_[w] >= 0) {
            hud_.draw_ware_icon(static_cast<std::size_t>(ware_icon_[w]), {x + 2 * s, y + 2 * s, 26 * s, 26 * s});
        }
        const float ts = 0.95f * s;
        const auto name = w < ware_names_.size() ? ware_names_[w] : ware_types_[w];
        const std::string stock = std::to_string(w < city.stock.size() ? city.stock[w] : 0) + " t";
        std::string policy;
        SDL_Color policy_color = kGold;
        if (const auto purchase = city.buying.find(ware); own && purchase != city.buying.end()) {
            policy = "Buy to " + std::to_string(purchase->second) + " t";
            policy_color = kCyan;
        } else if (const auto sale = city.selling.find(ware); own && sale != city.selling.end()) {
            policy = "Keep " + std::to_string(sale->second) + " t";
        } else if (trade && !own) {
            const bool offers = scenario_offers(city.sells, ware), wants = scenario_offers(city.buys, ware);
            if (offers || wants) policy = offers && wants ? "Buys, sells" : offers ? "Sells" : "Buys";
        }
        const bool policy_inline = trade && !policy.empty();
        const auto& right = policy_inline ? policy : stock;
        const float right_width = text_width(right, ts);
        const bool policy_below = !trade && !policy.empty();
        draw_text(renderer_, x + 34 * s, y + (policy_below ? 5 : 9) * s, ts, active ? kGold : kWhite,
                  fit_text(name, width - 47 * s - right_width, ts));
        if (policy_below) draw_text(renderer_, x + 34 * s, y + 18 * s, 0.8f * s, policy_color, policy);
        draw_text(renderer_, x + width - 5 * s - right_width, y + 9 * s, ts, policy_inline ? policy_color : kWhite, right);
    }
    draw_panel_button(list.previous, "<", first > 0);
    draw_panel_button(list.next, ">", first + list.rows < count);
    const auto range = list.rows && count ? std::to_string(first + 1) + "-" + std::to_string(std::min(count, first + list.rows)) +
        " / " + std::to_string(count) : "No wares";
    draw_text(renderer_, x + (width - text_width(range, s)) / 2, list.previous.y + 8 * s, s, kGrey, range);
}

SDL_FRect MapView::house_details_button() const {
    return house_details_ ? city_page_tab(CityPage::Overview) : hud_.on_building_panel(layout_, {16, 348, 188, 25});
}

MapView::SideList MapView::house_need_list() const {
    return side_list(side_content_top() + 160 * layout_.scale, 20 * layout_.scale);
}

bool MapView::click_house_details(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || !selected_building_) return false;
    const auto& selected = *selected_building_;
    if (!house_details_ && !hit(house_details_button(), x, y)) return false;
    const auto status = assets::household_status(economy_, world(), object_lookup(), selected.island, selected.x, selected.y, selected.id);
    if (!status) return false;
    if (hit(house_details_button(), x, y)) {
        house_details_ = !house_details_;
        house_need_first_ = 0;
        return true;
    }
    if (hit(city_page_tab(CityPage::Trade), x, y)) {
        selected_building_.reset();
        house_details_ = false;
        building_picture_.reset();
        select_city(status->city);
        city_page_ = CityPage::Overview;
        return true;
    }
    const auto list = house_need_list();
    if (hit(list.previous, x, y) || hit(list.next, x, y)) {
        const int last = last_page_start(static_cast<int>(status->needs.size()), list.rows);
        house_need_first_ = std::clamp(house_need_first_ + (hit(list.next, x, y) ? list.rows : -list.rows), 0, last);
        return true;
    }
    return false;
}

bool MapView::scroll_house_details(float x, float y, int steps) {
    if (!house_details_ || !hud_active() || build_ || side_tab_ != SideTab::Info || !selected_building_ || !hit(layout_.panel, x, y)) return false;
    const auto& selected = *selected_building_;
    const auto* info = objects_.object(selected.id);
    const auto* cls = info && bgruppen_ ? bgruppen_->find_class(info->kind) : nullptr;
    if (cls) house_need_first_ = std::clamp(house_need_first_ - steps, 0, last_page_start(static_cast<int>(cls->needs.size()), house_need_list().rows));
    return true;
}

void MapView::draw_house_details(const assets::HouseholdStatus& status, const std::string& title) {
    const auto list = house_need_list();
    const float s = layout_.scale, top = side_content_top(), x = list.area.x, width = list.area.w;
    draw_side_page("VIEWINFOPIONIERMAIN_BK", title, kWhite);
    draw_panel_button(house_details_button(), "Back");
    draw_panel_button(city_page_tab(CityPage::Trade), "City");
    const auto residents = status.full ? status.capacity : static_cast<int>(std::floor(status.residents));
    draw_text(renderer_, x, top + 42 * s, s, kWhite, std::to_string(residents) + " / " + std::to_string(status.capacity) + " residents");
    if (status.illness_seconds > 0) draw_text(renderer_, x, top + 58 * s, s, kRed, "Sick household");
    else if (status.mood) draw_text(renderer_, x, top + 58 * s, s, *status.mood < 0 ? kRed : kGold, mood_name(*status.mood));
    else draw_text(renderer_, x, top + 58 * s, s, kGrey, "Mood pending");
    if (status.next_class.empty()) {
        draw_text(renderer_, x, top + 79 * s, s, kGrey, "Highest class for this house");
    } else {
        draw_text(renderer_, x, top + 79 * s, s, kGold, "Next class  " + class_name(status.next_class));
        const bool happy = status.mood && *status.mood >= 1;
        std::string gates;
        const auto add = [&](const std::string& gate) {
            if (!gates.empty()) gates += ", ";
            gates += gate;
        };
        if (status.illness_seconds > 0) add("health");
        if (!status.full) add("population");
        if (!happy) add("mood");
        if (!status.supplied) add("supplies");
        if (!gates.empty()) {
            draw_text(renderer_, x, top + 96 * s, 0.9f * s, kRed, fit_text("Needs " + gates, width, 0.9f * s));
        }
        constexpr const char* names[] = {" tools", " wood", " bricks", " marble"};
        std::string materials;
        for (std::size_t i = 0; i < status.missing_materials.size(); ++i) {
            if (status.missing_materials[i] <= 0) continue;
            if (!materials.empty()) materials += ", ";
            materials += std::to_string(status.missing_materials[i]) + names[i];
        }
        if (!materials.empty()) draw_text(renderer_, x, top + 112 * s, 0.9f * s, kRed, fit_text("Missing  " + materials, width, 0.9f * s));
        if (gates.empty() && materials.empty()) draw_text(renderer_, x, top + 96 * s, s, kGold, "Ready to upgrade");
    }
    draw_text(renderer_, x, top + 142 * s, 0.9f * s, kGold, "Need");
    const bool walking = economy_.economy_rules >= assets::EconomyRules::ResidentServices;
    const float city_x = x + width - (walking ? 107.0f : 82.0f) * s;
    const float local_x = x + width - (walking ? 62.0f : 34.0f) * s;
    draw_text(renderer_, city_x, top + 142 * s, 0.9f * s, kGold, walking ? "City" : "City %");
    draw_text(renderer_, local_x, top + 142 * s, 0.9f * s, kGold, walking ? "Access" : "Local");
    const auto count = static_cast<int>(status.needs.size());
    const int first = std::clamp(house_need_first_, 0, last_page_start(count, list.rows));
    for (int i = first; i < std::min(first + list.rows, count); ++i) {
        const auto& need = status.needs[static_cast<std::size_t>(i)];
        const float y = list.area.y + static_cast<float>(i - first) * list.row_height;
        const float ts = 0.9f * s;
        const auto label = need_label(need.name) + (need.daily ? "" : " *");
        draw_text(renderer_, x, y, ts, kWhite, fit_text(label, city_x - x - 2 * s, ts));
        const auto supply = need.city_supply ? std::to_string(static_cast<int>(std::clamp(*need.city_supply, 0.0, 1.0) * 100)) + "%" : "-";
        draw_text(renderer_, city_x + 3 * s, y, ts, need.city_supply && *need.city_supply < 0.5 ? kRed : kGold, supply);
        if (need.walking_access) {
            const char* access = "";
            SDL_Color color = kRed;
            switch (*need.walking_access) {
                case assets::ServiceAccess::Missing: access = "No site"; break;
                case assets::ServiceAccess::OutOfRange: access = "Too far"; break;
                case assets::ServiceAccess::Blocked: access = "Blocked"; break;
                case assets::ServiceAccess::Reachable: access = "Open"; color = kGold; break;
            }
            draw_text(renderer_, local_x, y, ts, color, access);
        } else if (need.local_service) {
            draw_text(renderer_, local_x + 4 * s, y, ts, *need.local_service ? kGold : kRed, *need.local_service ? "Yes" : "No");
        }
    }
    if (count > list.rows) {
        draw_panel_button(list.previous, "<", first > 0);
        draw_panel_button(list.next, ">", first + list.rows < count);
    }
    const std::string note = "* Upgrade need";
    draw_text(renderer_, x + (width - text_width(note, 0.9f * s)) / 2, list.previous.y + 8 * s, 0.9f * s, kWhite, note);
}

void MapView::draw_player_page() {
    const auto human = human_player();
    const auto* player = human >= 0 ? &players_[static_cast<std::size_t>(human)] : nullptr;
    const std::string name = player ? (player->name.empty() ? player->alias : player->name) : "";
    draw_side_page("VIEWINFOPIONIERMAIN_BK", name.empty() ? "Balance" : name, kWhite);
    if (!player) return;
    const float s = layout_.scale, x = layout_.panel.x + 14 * s, width = layout_.panel.w - 28 * s;
    float y = side_content_top() + 9 * s;
    const auto row = [&](const std::string& label, std::int64_t amount, SDL_Color color = kWhite) {
        const auto value = std::to_string(amount);
        draw_text(renderer_, x, y, s, kWhite, label);
        draw_text(renderer_, x + width - text_width(value, s), y, s, color, value);
        y += 21 * s;
    };
    row("Treasury", player->money, kGold);
    row("Inhabitants", std::llround(last_step_.inhabitants));
    row("Upkeep rate / min", std::llround(last_step_.upkeep_per_minute));
    y += 7 * s;
    draw_text(renderer_, x, y, s, kGold, "Last " + std::to_string(std::min<std::int64_t>(60, economy_.seconds)) + " game seconds");
    y += 20 * s;
    const auto flow = assets::recent_cash_flow(economy_);
    const bool retail = economy_.economy_rules >= assets::EconomyRules::ResidentSales;
    row(retail ? "Resident sales" : "Taxes", retail ? flow.resident_sales : flow.taxes);
    row("Upkeep paid", -flow.upkeep);
    row("Operating result", flow.operating(), flow.operating() < 0 ? kRed : kGold);
    row("Trader sales", flow.trader_sales);
    row("Trader purchases", -flow.trader_purchases);
    row("Cash flow", flow.net(), flow.net() < 0 ? kRed : kGold);
    draw_wrapped(x, y + 6 * s, width, 0.9f * s, kWhite, "Construction and research are paid separately.");
}

}  // namespace a1503::app
