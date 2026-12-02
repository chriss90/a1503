// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>
#include <set>

namespace a1503::app {

SDL_FRect MapView::production_filter_button(int index) const {
    auto rect = city_page_tab(static_cast<CityPage>(index));
    rect.y += 37*layout_.scale;
    return rect;
}

MapView::SideList MapView::city_production_list() const {
    return side_list(side_content_top() + (production_ware_filter_ >= 0 ? 173 : 142)*layout_.scale, 76*layout_.scale);
}

std::vector<std::size_t> MapView::city_production_sites() const {
    std::vector<std::size_t> result;
    if (!owns_city(selected_city_)) return result;
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    if (city.island < 0 || static_cast<std::size_t>(city.island) >= islands_.size()) return result;
    const auto& island = islands_[static_cast<std::size_t>(city.island)];
    std::set<std::tuple<int, int, std::uint16_t>> seen;
    for (std::size_t i = 0; i < island.buildings.size(); ++i) {
        const auto& site = island.buildings[i];
        if (!city.owns(site.x, site.y) || !seen.emplace(site.x, site.y, site.id).second) continue;
        const auto* info = objects_.object(site.id);
        if (!info) continue;
        const auto lines = assets::production_lines(*info, ware_types_, economy_.economy_rules);
        if (lines[0].product < 0 && lines[1].product < 0) continue;
        if (production_ware_filter_ >= 0) {
            const bool match = std::ranges::any_of(lines, [&](const auto& line) {
                return line.product >= 0 && (production_consumers_ ? line.input : line.product) == production_ware_filter_;
            });
            if (!match) continue;
        }
        const auto state = assets::production_activity(*info, site, ware_types_, economy_.economy_rules);
        if (production_filter_ == 1 && state != assets::ProductionActivity::Working) continue;
        if (production_filter_ == 2 && state != assets::ProductionActivity::Waiting) continue;
        if (production_filter_ == 3 && state != assets::ProductionActivity::Paused && state != assets::ProductionActivity::Disabled) continue;
        if (production_problems_only_ && !assets::production_has_problem(*info, site, ware_types_, economy_.economy_rules)) continue;
        result.push_back(i);
    }
    const auto progress = [&](const assets::IslandObject& site) {
        const auto percent = assets::production_cycle_percent(economy_, city.island, *objects_.object(site.id), site, ware_types_);
        return std::max(percent[0], percent[1]);
    };
    std::stable_sort(result.begin(), result.end(), [&](std::size_t left, std::size_t right) {
        const auto& a = island.buildings[left];
        const auto& b = island.buildings[right];
        if (production_sort_ == 1) {
            const bool pa = assets::production_has_problem(*objects_.object(a.id), a, ware_types_, economy_.economy_rules);
            const bool pb = assets::production_has_problem(*objects_.object(b.id), b, ware_types_, economy_.economy_rules);
            if (pa != pb) return pa;
        } else if (production_sort_ == 2) {
            const auto sa = static_cast<std::int64_t>(a.local_stock) + a.secondary_stock;
            const auto sb = static_cast<std::int64_t>(b.local_stock) + b.secondary_stock;
            if (sa != sb) return sa > sb;
        } else if (production_sort_ == 3) {
            const auto pa = progress(a), pb = progress(b);
            if (pa != pb) return pa > pb;
        }
        const auto na = production_site_name(a), nb = production_site_name(b);
        if (na != nb) return na < nb;
        return std::tie(a.y, a.x, a.id) < std::tie(b.y, b.x, b.id);
    });
    return result;
}

std::string MapView::production_site_name(const assets::IslandObject& site) const {
    if (texts_) {
        if (const auto title = texts_->entry("ANLAGEN", static_cast<int>(site.id))) return *title;
    }
    const auto* info = objects_.object(site.id);
    return info ? info->title : std::to_string(site.id);
}

SDL_FRect MapView::production_sort_button() const {
    const auto list = city_production_list();
    const float s = layout_.scale;
    return {list.area.x, side_content_top() + 111*s, list.area.w - 91*s, 25*s};
}

int MapView::production_cursor_index(const std::vector<std::size_t>& sites) const {
    if (sites.empty() || !owns_city(selected_city_)) return -1;
    const auto& buildings = islands_[static_cast<std::size_t>(cities_[static_cast<std::size_t>(selected_city_)].island)].buildings;
    if (production_cursor_) {
        for (std::size_t row = 0; row < sites.size(); ++row) {
            const auto& b = buildings[sites[row]];
            if (*production_cursor_ == std::tuple{b.x, b.y, b.id}) return static_cast<int>(row);
        }
    }
    return 0;
}

void MapView::open_city_production(std::size_t index) {
    if (!owns_city(selected_city_)) return;
    const int island_index = cities_[static_cast<std::size_t>(selected_city_)].island;
    if (island_index < 0 || static_cast<std::size_t>(island_index) >= islands_.size()) return;
    const auto& island = islands_[static_cast<std::size_t>(island_index)];
    if (index >= island.buildings.size()) return;
    const auto& site = island.buildings[index];
    selected_building_ = SelectedBuilding{island_index, site.id, site.x, site.y, site.rotation};
    house_details_ = false;
    focus_building(island, site);
    make_building_picture();
}

void MapView::keep_production_cursor_visible() {
    const auto sites = city_production_sites();
    const auto list = city_production_list();
    if (sites.empty() || !list.rows) { production_cursor_.reset(); return; }
    production_first_ = std::clamp(production_first_, 0, std::max(0, static_cast<int>(sites.size()) - list.rows));
    const int selected = production_cursor_index(sites);
    if (selected >= production_first_ && selected < production_first_ + list.rows) return;
    const auto& site = islands_[static_cast<std::size_t>(cities_[static_cast<std::size_t>(selected_city_)].island)].buildings[sites[static_cast<std::size_t>(production_first_)]];
    production_cursor_ = {site.x, site.y, site.id};
}

bool MapView::handle_production_keys(const SDL_Event& event) {
    const auto key = event.key.key;
    if (production_details_) {
        if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) {
            if (production_resource_line_ >= 0) production_resource_line_ = -1;
            else production_details_ = false;
            return true;
        }
        return key == SDLK_UP || key == SDLK_DOWN || key == SDLK_HOME || key == SDLK_END ||
            key == SDLK_PAGEUP || key == SDLK_PAGEDOWN || key == SDLK_SPACE || key == SDLK_RETURN || key == SDLK_KP_ENTER;
    }
    const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    const bool details = key == SDLK_SPACE;
    if (!enter && !details && key != SDLK_UP && key != SDLK_DOWN && key != SDLK_HOME && key != SDLK_END &&
        key != SDLK_PAGEUP && key != SDLK_PAGEDOWN) return false;
    const auto sites = city_production_sites();
    const auto list = city_production_list();
    if (sites.empty() || list.rows == 0) return true;
    int selected = production_cursor_index(sites);
    if (details) {
        const auto& site = islands_[static_cast<std::size_t>(cities_[static_cast<std::size_t>(selected_city_)].island)].buildings[sites[static_cast<std::size_t>(selected)]];
        production_cursor_ = {site.x, site.y, site.id};
        production_details_ = true;
        production_resource_line_ = -1;
        production_collection_line_ = -1;
        return true;
    }
    if (enter) {
        if (!event.key.repeat) open_city_production(sites[static_cast<std::size_t>(selected)]);
        return true;
    }
    const int count = static_cast<int>(sites.size());
    const int delta = key == SDLK_UP ? -1 : key == SDLK_DOWN ? 1 : key == SDLK_PAGEUP ? -list.rows : list.rows;
    selected = key == SDLK_HOME ? 0 : key == SDLK_END ? count - 1 : std::clamp(selected + delta, 0, count - 1);
    const auto& site = islands_[static_cast<std::size_t>(cities_[static_cast<std::size_t>(selected_city_)].island)].buildings[sites[static_cast<std::size_t>(selected)]];
    production_cursor_ = {site.x, site.y, site.id};
    production_first_ = std::clamp(production_first_, std::max(0, selected - list.rows + 1), std::min(selected, std::max(0, count - list.rows)));
    return true;
}

bool MapView::apply_production_policy(int island, const assets::IslandObject& site, assets::ProductionPolicy policy, bool persist) {
    const auto* current = assets::production_site(world(), object_lookup(), island, site.x, site.y, site.id);
    if (!current) return false;
    if (current->production == policy) return true;
    const auto x = site.x, y = site.y;
    const auto id = site.id;
    if (!assets::set_production(world(), object_lookup(), island, x, y, id, policy)) return false;
    log_wait();
    assets::Action action{assets::Action::Kind::SetProduction, id, island, x, y};
    action.production = policy;
    actions_.push_back(action);
    if (persist && save_path_) save_game(*save_path_);
    return true;
}

SDL_FRect MapView::production_bulk_button(bool paused) const {
    const auto list = city_production_list();
    const float s = layout_.scale;
    const float width = (list.area.w - 6*s)/2;
    return {list.area.x + (paused ? 0 : width + 6*s), side_content_top() + 77*s, width, 27*s};
}

int MapView::set_filtered_production_paused(bool paused) {
    if (!owns_city(selected_city_)) return 0;
    const int island_index = cities_[static_cast<std::size_t>(selected_city_)].island;
    // Snapshot the matching sites before changing policies that affect this filter.
    const auto sites = city_production_sites();
    int changed = 0;
    for (const auto index : sites) {
        const auto& site = islands_[static_cast<std::size_t>(island_index)].buildings[index];
        if (site.production.paused == paused) continue;
        auto policy = site.production;
        policy.paused = paused;
        if (apply_production_policy(island_index, site, policy, false)) ++changed;
    }
    if (changed && save_path_) save_game(*save_path_);
    production_first_ = 0;
    production_cursor_.reset();
    return changed;
}

SDL_FRect MapView::production_problems_button() const {
    const auto list = city_production_list();
    const float s = layout_.scale;
    return {list.area.x + list.area.w - 85*s, side_content_top() + 111*s, 85*s, 25*s};
}

std::string MapView::production_status_text(const assets::AnlageInfo& info, const assets::IslandObject& site) const {
    std::string result = assets::production_description(info, site, ware_types_, economy_.economy_rules);
    const int selected = assets::production_issue_line(info, site, ware_types_, economy_.economy_rules);
    if (selected >= 0) {
        const auto line = static_cast<std::size_t>(selected);
        const auto lines = assets::production_lines(info, ware_types_, economy_.economy_rules);
        const auto issue = site.production_issue[line];
        if ((issue == assets::ProductionIssue::MissingInput || issue == assets::ProductionIssue::StockOutOfReach) &&
            lines[line].input >= 0 && static_cast<std::size_t>(lines[line].input) < ware_names_.size())
            result += ": " + ware_names_[static_cast<std::size_t>(lines[line].input)];
    }
    return result;
}

void MapView::draw_city_production() {
    if (production_details_ && selected_production_site()) {
        if (production_resource_line_ >= 0) draw_production_resources();
        else draw_production_details();
        return;
    }
    production_details_ = false;
    production_resource_line_ = -1;
    const auto list = city_production_list();
    const float s = layout_.scale;
    constexpr std::array labels{"All", "Working", "Waiting", "Stopped"};
    for (int i = 0; i < 4; ++i) draw_panel_button(production_filter_button(i), labels[static_cast<std::size_t>(i)], true, production_filter_ == i);
    if (!owns_city(selected_city_)) {
        draw_wrapped(list.area.x, list.area.y, list.area.w, s, kGrey, "Select one of your cities to manage production.");
        return;
    }
    if (production_ware_filter_ >= 0 && static_cast<std::size_t>(production_ware_filter_) < ware_names_.size())
        draw_panel_button(production_ware_filter_button(), std::string(production_consumers_ ? "Input: " : "Product: ") + ware_names_[static_cast<std::size_t>(production_ware_filter_)] + " [x]", true, true);
    const auto sites = city_production_sites();
    const int count = static_cast<int>(sites.size());
    production_first_ = std::clamp(production_first_, 0, std::max(0, count - list.rows));
    constexpr std::array orders{"Name", "Problems", "Stock", "Cycle"};
    draw_panel_button(production_sort_button(), "Order: " + std::string(orders[static_cast<std::size_t>(production_sort_)]));
    const int selected = production_cursor_index(sites);
    draw_panel_button(production_problems_button(), "Problems", true, production_problems_only_);
    const auto& city = cities_[static_cast<std::size_t>(selected_city_)];
    const auto& island = islands_[static_cast<std::size_t>(city.island)];
    bool can_pause = false, can_run = false;
    for (const auto index : sites) {
        const auto& site = island.buildings[index];
        if (!assets::production_site(world(), object_lookup(), city.island, site.x, site.y, site.id)) continue;
        (site.production.paused ? can_run : can_pause) = true;
    }
    draw_panel_button(production_bulk_button(true), "Pause matching", can_pause);
    draw_panel_button(production_bulk_button(false), "Run matching", can_run);
    for (int row = production_first_; row < std::min(count, production_first_ + list.rows); ++row) {
        const auto& site = island.buildings[sites[static_cast<std::size_t>(row)]];
        const auto* info = objects_.object(site.id);
        if (!info) continue;
        const SDL_FRect rect{list.area.x, list.area.y + (row - production_first_)*list.row_height, list.area.w, list.row_height - 3*s};
        if (auto* tile = hud_.texture(row == selected ? "DIPLISTE_UNTERGRUND#1" : "DIPLISTE_UNTERGRUND#0")) SDL_RenderTexture(renderer_, tile, nullptr, &rect);
        else draw_panel_button(rect, "", true);
        const auto name = production_site_name(site);
        const float title_scale = s < 0.78f ? std::min(1.71f*s, 0.98f) : 1.71f*s;
        const float detail_scale = s < 0.78f ? std::min(1.45f*s, 0.98f) : 1.15f*s;
        draw_text(renderer_, rect.x + 5*s, rect.y + 4*s, title_scale, kWhite, fit_text(name, rect.w - 60*s, title_scale));
        const auto activity = assets::production_activity(*info, site, ware_types_, economy_.economy_rules);
        const int issue_line = assets::production_issue_line(*info, site, ware_types_, economy_.economy_rules);
        const bool growing = issue_line >= 0 && site.production_issue[static_cast<std::size_t>(issue_line)] == assets::ProductionIssue::ResourcesGrowing;
        const auto color = activity == assets::ProductionActivity::Waiting && !growing ? kRed : kGold;
        draw_text(renderer_, rect.x + 5*s, rect.y + 23*s, detail_scale, color,
                  fit_text(production_status_text(*info, site), rect.w - 10*s, detail_scale));
        std::string amount = std::to_string(site.local_stock + site.secondary_stock) + " t";
        const auto lines = assets::production_lines(*info, ware_types_, economy_.economy_rules);
        const auto progress = assets::production_cycle_percent(economy_, city.island, *info, site, ware_types_);
        std::string cycles;
        for (std::size_t line = 0; line < lines.size(); ++line) {
            if (lines[line].product < 0) continue;
            if (!cycles.empty()) cycles += " / ";
            cycles += std::to_string(progress[line]) + "%";
        }
        if (!cycles.empty()) amount += " | Cycle " + cycles;
        draw_text(renderer_, rect.x + 5*s, rect.y + 37*s, detail_scale, kWhite, fit_text(amount, rect.w - 10*s, detail_scale));
        const SDL_FRect pause{rect.x + rect.w - 48*s, rect.y + 2*s, 44*s, 20*s};
        auto collection = assets::CollectionState::Unknown;
        int collection_line = 0;
        const auto priority = [](assets::CollectionState state) {
            switch (state) {
            case assets::CollectionState::NoRoad: return 5;
            case assets::CollectionState::NoMarket: return 4;
            case assets::CollectionState::CartEnRoute: return 3;
            case assets::CollectionState::AwaitingCollection: return 2;
            case assets::CollectionState::NoStock: return 1;
            default: return 0;
            }
        };
        for (std::size_t line = 0; line < lines.size(); ++line) {
            if (lines[line].product >= 0 && priority(site.collection_state[line]) > priority(collection)) {
                collection = site.collection_state[line];
                collection_line = static_cast<int>(line);
            }
        }
        const bool blocked = collection == assets::CollectionState::NoRoad || collection == assets::CollectionState::NoMarket;
        draw_text(renderer_, rect.x + 5*s, rect.y + 53*s, detail_scale, blocked ? kRed : kGrey,
                  fit_text(production_collection_text(site, collection_line), rect.w - 10*s, detail_scale));
        const bool available = assets::production_site(world(), object_lookup(), city.island, site.x, site.y, site.id) != nullptr;
        draw_panel_button(pause, site.production.paused ? "Run" : "Pause", available, site.production.paused);
    }
    if (!count) draw_wrapped(list.area.x, list.area.y, list.area.w, s, kGrey, "No workplaces match this filter.");
    draw_panel_button(list.previous, "<", production_first_ > 0);
    draw_panel_button(list.next, ">", production_first_ + list.rows < count);
    const auto range = count ? std::to_string(selected + 1) + "/" + std::to_string(count) : "0/0";
    draw_panel_button(production_details_button(), "Details " + range, count > 0);
}

bool MapView::click_city_production(float x, float y, bool right) {
    const auto hit = [&](const SDL_FRect& rect) { const SDL_FPoint point{x, y}; return SDL_PointInRectFloat(&point, &rect); };
    if (production_details_) return click_production_details(x, y, right);
    if (right && !hit(city_production_list().area)) return true;
    if (!right) for (int i = 0; i < 4; ++i) {
        if (hit(production_filter_button(i))) {
            production_filter_ = i;
            production_first_ = 0;
            production_cursor_.reset();
            return true;
        }
    }
    if (!owns_city(selected_city_)) return true;
    if (production_ware_filter_ >= 0 && hit(production_ware_filter_button())) {
        production_ware_filter_ = -1;
        production_consumers_ = false;
        production_first_ = 0;
        production_cursor_.reset();
        return true;
    }
    if (hit(production_problems_button())) {
        production_problems_only_ = !production_problems_only_;
        production_first_ = 0;
        production_cursor_.reset();
        return true;
    }
    if (hit(production_sort_button())) {
        production_sort_ = (production_sort_ + 1)%4;
        production_first_ = 0;
        production_cursor_.reset();
        return true;
    }
    if (hit(production_bulk_button(true)) || hit(production_bulk_button(false))) {
        set_filtered_production_paused(hit(production_bulk_button(true)));
        return true;
    }
    const auto list = city_production_list();
    const auto sites = city_production_sites();
    const int count = static_cast<int>(sites.size());
    const int last = std::max(0, count - list.rows);
    production_first_ = std::clamp(production_first_, 0, last);
    if (hit(list.previous) || hit(list.next)) {
        production_first_ = std::clamp(production_first_ + (hit(list.previous) ? -list.rows : list.rows), 0, last);
        keep_production_cursor_visible();
        return true;
    }
    if (!right && hit(production_details_button()) && count) {
        const auto& site = islands_[static_cast<std::size_t>(cities_[static_cast<std::size_t>(selected_city_)].island)].buildings[sites[static_cast<std::size_t>(production_cursor_index(sites))]];
        production_cursor_ = {site.x, site.y, site.id};
        production_details_ = true;
        production_resource_line_ = -1;
        production_collection_line_ = -1;
        return true;
    }
    if (!hit(list.area)) return true;
    const int row = production_first_ + static_cast<int>((y - list.area.y)/list.row_height);
    if (row < 0 || row >= count) return true;
    const int island_index = cities_[static_cast<std::size_t>(selected_city_)].island;
    const auto& island = islands_[static_cast<std::size_t>(island_index)];
    const auto& site = island.buildings[sites[static_cast<std::size_t>(row)]];
    const float s = layout_.scale;
    const SDL_FRect pause{list.area.x + list.area.w - 48*s,
                         list.area.y + (row - production_first_)*list.row_height + 2*s, 44*s, 20*s};
    if (right) {
        production_cursor_ = {site.x, site.y, site.id};
        production_details_ = true;
        production_resource_line_ = -1;
        production_collection_line_ = -1;
    } else if (hit(pause)) {
        auto policy = site.production;
        policy.paused = !policy.paused;
        apply_production_policy(island_index, site, policy);
    } else {
        production_cursor_ = {site.x, site.y, site.id};
        open_city_production(sites[static_cast<std::size_t>(row)]);
    }
    return true;
}

}  // namespace a1503::app
