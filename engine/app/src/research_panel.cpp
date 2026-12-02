// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>

namespace a1503::app {

int MapView::selected_research_city() {
    if (!selected_building_) return -1;
    const auto& selection = *selected_building_;
    const auto site = assets::research_site(world(), object_lookup(), selection.island, selection.x, selection.y, selection.id);
    return site ? site->city : -1;
}

int MapView::research_page_count() const {
    const auto count = std::ranges::count_if(assets::kResearchTopics, [&](const auto topic) {
        return assets::research_available(economy_.economy_rules, topic);
    });
    return static_cast<int>((count + 2) / 3);
}

SDL_FRect MapView::research_button(int row) const {
    return hud_.on_building_panel(layout_, {16, 235.0f + 52.0f * static_cast<float>(row), 188, 23});
}

SDL_FRect MapView::research_arrow(int direction) const {
    return hud_.on_building_panel(layout_, {direction < 0 ? 16.0f : 166.0f, 394, 38, 22});
}

void MapView::draw_research(int city) {
    const float s = layout_.scale;
    const auto background = hud_.on_building_panel(layout_, {12, 203, 196, 218});
    SDL_SetRenderDrawColor(renderer_, 31, 26, 21, 255);
    SDL_RenderFillRect(renderer_, &background);
    const auto area = hud_.on_building_panel(layout_, {16, 208, 188, 24});
    const auto& selected = *selected_building_;
    const auto site = assets::research_site(world(), object_lookup(), selected.island, selected.x, selected.y, selected.id);
    const auto school = assets::research_status_at(economy_, world(), object_lookup(), selected.island, selected.x, selected.y, selected.id, assets::ResearchTopic::StoneBridge);
    const auto knowledge = "Knowledge " + std::to_string(school.knowledge) + " / " + std::to_string(school.capacity) + (school.library_bonus ? " (+10)" : "");
    draw_text(renderer_, area.x, area.y, .95f*s, kGold, fit_text(knowledge, area.w, .95f*s));
    const auto access = site && site->is_university ? "University research" : site && site->university_access ?
        "School: university in range" : "School: local research";
    draw_text(renderer_, area.x, area.y + 13*s, .85f*s, kGrey, fit_text(access, area.w, .85f*s));
    const int pages = research_page_count();
    research_page_ = std::clamp(research_page_, 0, pages - 1);
    for (int row = 0; row < 3; ++row) {
        const auto index = static_cast<std::size_t>(3 * research_page_ + row);
        if (index >= assets::kResearchTopics.size()) break;
        const auto topic = assets::kResearchTopics[index];
        if (!assets::research_available(economy_.economy_rules, topic)) break;
        const auto status = topic == assets::ResearchTopic::StoneBridge ? school :
            assets::research_status_at(economy_, world(), object_lookup(), selected.island, selected.x, selected.y, selected.id, topic);
        const auto progress = assets::research_progress(economy_, world(), object_lookup(), topic);
        const auto& project = economy_.research(topic);
        const auto cost = assets::research_cost(topic);
        const auto button = research_button(row);
        draw_panel_button(button, assets::research_name(topic), status.can_start);
        if (progress.phase != assets::ResearchPhase::NotStarted) {
            const SDL_FRect bar{button.x + 2*s, button.y + button.h - 3*s,
                                (button.w - 4*s)*static_cast<float>(progress.percent)/100, 2*s};
            const auto color = progress.phase == assets::ResearchPhase::Active || progress.phase == assets::ResearchPhase::Complete ? kGold : kGrey;
            SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, 255);
            SDL_RenderFillRect(renderer_, &bar);
        }
        std::string info = std::to_string(cost.knowledge) + " knowledge, " + std::to_string(cost.gold) + " gold";
        std::string requirement;
        if (project.complete) info = "Unlocked";
        else if (project.seconds_left > 0) {
            const bool paused = progress.phase != assets::ResearchPhase::Active;
            info = (paused ? "Paused: " : "") + std::to_string(project.seconds_left) + " s remaining";
            if (project.city != city && project.city >= 0 && static_cast<std::size_t>(project.city) < cities_.size()) {
                const auto prefix = std::to_string(project.seconds_left) + " s | ";
                info = prefix + fit_text(cities_[static_cast<std::size_t>(project.city)].name,
                                        button.w - text_width(prefix, .85f*s), .85f*s);
            }
            requirement = assets::research_pause_reason(progress.phase);
        } else if (status.missing_prerequisite) {
            requirement = "Research " + std::string(assets::research_name(*status.missing_prerequisite)) + " first";
        } else if (status.needs_university) requirement = site && site->linked_university ? "University out of range" : "Requires a university";
        else if (status.busy) requirement = "Finish active research first";
        else if (status.capacity < cost.knowledge) requirement = "Raise the city's limit";
        else if (status.missing_knowledge > 0) requirement = "Need " + std::to_string(status.missing_knowledge) + " more knowledge";
        else if (status.missing_gold > 0) requirement = "Need " + std::to_string(status.missing_gold) + " more gold";
        const float y = draw_wrapped(button.x, button.y + button.h + 3 * s, button.w, 0.85f * s,
                                     project.complete ? kGold : kWhite, info);
        if (!requirement.empty()) draw_wrapped(button.x, y, button.w, 0.85f * s, kGrey, requirement);
    }
    if (pages > 1) {
        draw_panel_button(research_arrow(-1), "<", research_page_ > 0);
        draw_panel_button(research_arrow(1), ">", research_page_ + 1 < pages);
        const auto label = std::to_string(research_page_ + 1) + " / " + std::to_string(pages);
        if (site && !site->is_university && site->linked_university)
            draw_panel_button(research_university_button(), "University " + label);
        else draw_text(renderer_, area.x + (area.w - text_width(label, s)) / 2, research_arrow(1).y + 5 * s, s, kGold, label);
    }
}

bool MapView::click_research(float x, float y) {
    if (build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0) return false;
    const int city = selected_research_city();
    if (city < 0) return false;
    const SDL_FPoint cursor{x, y};
    const int pages = research_page_count();
    research_page_ = std::clamp(research_page_, 0, pages - 1);
    const auto university = research_university_button();
    if (pages > 1 && SDL_PointInRectFloat(&cursor, &university) && show_research_university()) return true;
    if (pages > 1) {
        for (const int direction : {-1, 1}) {
            const auto arrow = research_arrow(direction);
            if (!SDL_PointInRectFloat(&cursor, &arrow)) continue;
            research_page_ = std::clamp(research_page_ + direction, 0, pages - 1);
            return true;
        }
    }
    for (int row = 0; row < 3; ++row) {
        const auto index = static_cast<std::size_t>(3 * research_page_ + row);
        if (index >= assets::kResearchTopics.size()) break;
        const auto topic = assets::kResearchTopics[index];
        if (!assets::research_available(economy_.economy_rules, topic)) break;
        const auto button = research_button(row);
        if (!SDL_PointInRectFloat(&cursor, &button)) continue;
        const auto& selection = *selected_building_;
        if (assets::start_research_at(economy_, world(), object_lookup(), selection.island, selection.x, selection.y, selection.id, topic)) {
            log_wait();
            assets::Action action;
            action.kind = assets::research_action(topic);
            action.city = city;
            actions_.push_back(action);
            if (save_path_) save_game(*save_path_);
        }
        return true;
    }
    return false;
}

SDL_FRect MapView::research_university_button() const {
    const auto left = research_arrow(-1), right = research_arrow(1);
    const float gap = 4*layout_.scale;
    return {left.x + left.w + gap, left.y, right.x - left.x - left.w - 2*gap, left.h};
}

bool MapView::show_research_university() {
    if (!selected_building_) return false;
    const auto selected = *selected_building_;
    const auto site = assets::research_site(world(), object_lookup(), selected.island, selected.x, selected.y, selected.id);
    if (!site || site->is_university || !site->linked_university) return false;
    const auto [x, y, id] = *site->linked_university;
    const auto& island = islands_[static_cast<std::size_t>(selected.island)];
    const auto found = std::ranges::find_if(island.buildings, [&](const auto& building) { return building.id == id && building.x == x && building.y == y; });
    if (found == island.buildings.end()) return false;
    select_city(site->city);
    selected_building_ = SelectedBuilding{selected.island, id, x, y, found->rotation};
    house_details_ = false;
    focus_building(island, *found);
    make_building_picture();
    return true;
}

bool MapView::handle_research_keys(const SDL_Event& event) {
    if (event.type != SDL_EVENT_KEY_DOWN || !hud_active() || build_ || save_browser_ || audio_page_ != AudioPage::None ||
        side_tab_ != SideTab::Info || selected_unit_ >= 0 || selected_research_city() < 0) return false;
    const SDL_FPoint point{mouse_x_, mouse_y_};
    if (!SDL_PointInRectFloat(&point, &layout_.panel)) return false;
    const auto key = event.key.key;
    if (key != SDLK_HOME && key != SDLK_END && key != SDLK_PAGEUP && key != SDLK_PAGEDOWN) return false;
    const int last = std::max(0, research_page_count() - 1);
    research_page_ = key == SDLK_HOME ? 0 : key == SDLK_END ? last :
        std::clamp(research_page_ + (key == SDLK_PAGEUP ? -1 : 1), 0, last);
    return true;
}

}  // namespace a1503::app
