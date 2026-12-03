// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_view.hpp"

#include <algorithm>

namespace a1503::app {

namespace {
bool contains(SDL_FRect rect, float x, float y) {
  const SDL_FPoint point{x, y};
  return SDL_PointInRectFloat(&point, &rect);
}
} // namespace

int MapView::selected_research_city() {
  if (!selected_building_)
    return -1;
  const auto &selection = *selected_building_;
  const auto site =
      assets::research_site(world(), object_lookup(), selection.island,
                            selection.x, selection.y, selection.id);
  return site ? site->city : -1;
}

std::vector<assets::ResearchTopic> MapView::research_topics() {
  std::vector<assets::ResearchTopic> topics;
  const int city = selected_research_city();
  for (const auto topic : assets::kResearchTopics) {
    if (!assets::research_available(economy_.economy_rules, topic))
      continue;
    const auto &project = economy_.research(topic);
    const bool active = project.seconds_left > 0 && !project.complete;
    const auto status =
        (research_filter_ == 1 || research_filter_ == 2) && city >= 0 ? assets::research_status_at(
                        economy_, world(), object_lookup(),
                        selected_building_->island, selected_building_->x,
                        selected_building_->y, selected_building_->id, topic)
                  : assets::ResearchStatus{};
    if ((research_filter_ == 1 && !status.can_start) ||
        (research_filter_ == 2 &&
         (project.complete || active || status.can_start)) ||
        (research_filter_ == 3 && !project.complete))
      continue;
    topics.push_back(topic);
  }
  return topics;
}

int MapView::research_page_count() {
  return std::max(1, static_cast<int>((research_topics().size() + 2) / 3));
}

void MapView::sync_research_selection(const std::vector<assets::ResearchTopic>& topics) {
  research_page_ =
      std::clamp(research_page_, 0,
                 std::max(0, static_cast<int>((topics.size() + 2) / 3) - 1));
  const auto found = research_cursor_
                         ? std::ranges::find(topics, *research_cursor_)
                         : topics.end();
  if (found != topics.end()) {
    research_page_ = static_cast<int>(found - topics.begin()) / 3;
  } else if (!topics.empty())
    research_cursor_ = topics[std::min(
        topics.size() - 1, static_cast<std::size_t>(research_page_ * 3))];
  else
    research_cursor_.reset();
}

void MapView::reveal_research_topic(assets::ResearchTopic topic) {
  if (!assets::research_available(economy_.economy_rules, topic))
    return;
  auto topics = research_topics();
  if (std::ranges::find(topics, topic) == topics.end()) {
    research_filter_ = 0;
    topics = research_topics();
  }
  const auto found = std::ranges::find(topics, topic);
  if (found == topics.end())
    return;
  research_cursor_ = topic;
  research_page_ = static_cast<int>(found - topics.begin()) / 3;
  research_drawn_stamp_.reset();
}

SDL_FRect MapView::research_control(int index) const {
  const float s = layout_.scale, x = layout_.panel.x + 12 * s,
              width = layout_.panel.w - 24 * s;
  if (index < 2)
    return {x + index * (width + 4 * s) / 2, side_content_top() + 6 * s,
            (width - 4 * s) / 2, 26 * s};
  if (index == 6)
    return {x, research_arrow(1).y - 33 * s, width, 25 * s};
  const float w = (width - 12 * s) / 4;
  return {x + (index - 2) * (w + 4 * s), side_content_top() + 42 * s, w,
          24 * s};
}

SDL_FRect MapView::research_button(int row) const {
  const float s = layout_.scale;
  return {layout_.panel.x + 12 * s, side_content_top() + (122 + 88 * row) * s,
          layout_.panel.w - 24 * s, 25 * s};
}

SDL_FRect MapView::research_row_link(int row) const {
  auto box = research_button(row);
  box.y += 64 * layout_.scale;
  box.h = 20 * layout_.scale;
  return box;
}

SDL_FRect MapView::research_arrow(int direction) const {
  const float s = layout_.scale;
  return {direction < 0 ? layout_.panel.x + 12 * s
                        : layout_.panel.x + layout_.panel.w - 46 * s,
          layout_.panel.y + layout_.panel.h - 45 * s, 34 * s, 26 * s};
}

SDL_FRect MapView::research_university_button() const {
  const auto left = research_arrow(-1), right = research_arrow(1);
  const float gap = 4 * layout_.scale;
  return {left.x + left.w + gap, left.y, right.x - left.x - left.w - 2 * gap,
          left.h};
}

void MapView::draw_research(int city) {
  const auto topics = research_topics();
  sync_research_selection(topics);
  const float s = layout_.scale, body = s < .78f ? .98f : 1.45f * s;
  const auto selected = *selected_building_;
  const auto site =
      assets::research_site(world(), object_lookup(), selected.island,
                            selected.x, selected.y, selected.id);
  const auto general = assets::research_status_at(
      economy_, world(), object_lookup(), selected.island, selected.x,
      selected.y, selected.id, assets::ResearchTopic::StoneBridge);
  draw_panel_button(research_control(0), "Back to city");
  draw_panel_button(research_control(1), "Locate school");
  constexpr std::array filters{"All", "Ready", "Locked", "Done"};
  for (int i = 0; i < 4; ++i)
    draw_panel_button(research_control(i + 2),
                      filters[static_cast<std::size_t>(i)], true,
                      research_filter_ == i);
  const float x = layout_.panel.x + 12 * s, w = layout_.panel.w - 24 * s;
  const auto header = [&](float y, const std::string &value, SDL_Color colour) {
    draw_text(renderer_, x, side_content_top() + y * s, body, colour,
              fit_text(value, w, body));
  };
  header(77,
         !bgruppen_ ? "Knowledge data unavailable" :
         "Knowledge " + std::to_string(general.knowledge) + " / " +
             std::to_string(general.capacity) +
             (general.library_bonus ? " (+10)" : ""),
         kGold);
  header(99,
         site && site->is_university       ? "University research"
         : site && site->university_access ? "School: university in range"
                                           : "School: local research",
         kGrey);
  research_drawn_topics_.clear();
  research_drawn_stamp_ =
      std::tuple{selected.island, selected.x,       selected.y,
                 selected.id,     research_filter_, research_page_};
  for (int row = 0; row < 3; ++row) {
    const auto index = static_cast<std::size_t>(research_page_ * 3 + row);
    if (index >= topics.size())
      break;
    const auto topic = topics[index];
    research_drawn_topics_.push_back(topic);
    const auto status = assets::research_status_at(
        economy_, world(), object_lookup(), selected.island, selected.x,
        selected.y, selected.id, topic);
    const auto progress =
        assets::research_progress(economy_, world(), object_lookup(), topic);
    const auto &project = economy_.research(topic);
    const auto cost = assets::research_cost(topic);
    const auto button = research_button(row);
    draw_panel_button(button, assets::research_name(topic), status.can_start,
                      research_cursor_ == topic);
    if (progress.phase != assets::ResearchPhase::NotStarted) {
      const SDL_FRect bar{button.x + 2 * s, button.y + button.h - 3 * s,
                          (button.w - 4 * s) *
                              static_cast<float>(progress.percent) / 100,
                          2 * s};
      const auto colour =
          progress.phase == assets::ResearchPhase::Active || project.complete
              ? kGold
              : kGrey;
      SDL_SetRenderDrawColor(renderer_, colour.r, colour.g, colour.b, 255);
      SDL_RenderFillRect(renderer_, &bar);
    }
    const auto text = [&](float y, const std::string &value, SDL_Color colour) {
      draw_text(renderer_, button.x, button.y + y * s, body, colour,
                fit_text(value, button.w, body));
    };
    if (project.complete) {
      text(31, "Unlocked in all cities", kGold);
      text(51, "Research complete", kGrey);
      continue;
    }
    if (project.seconds_left > 0) {
      text(31,
           std::to_string(progress.percent) + "% | " +
               std::to_string(project.seconds_left) + " game s",
           kWhite);
      const auto reason = assets::research_pause_reason(progress.phase);
      if (*reason)
        text(49, reason, kRed);
      else {
        const auto place = project.city >= 0 && static_cast<std::size_t>(project.city) < cities_.size()
            ? "At " + cities_[static_cast<std::size_t>(project.city)].name : "Research city unavailable";
        text(49, project.city == city ? "Research in this city" : place, kGrey);
      }
      if (project.city != city)
        draw_panel_button(research_row_link(row), "Show research city",
                          owns_city(project.city));
      continue;
    }
    text(31,
         std::to_string(cost.knowledge) + " knowledge | " +
             std::to_string(cost.gold) + " gold",
         kWhite);
    if (!bgruppen_) {
      text(49, "Research data unavailable", kGrey);
    } else if (status.missing_prerequisite) {
      text(49,
           "Requires " +
               std::string(assets::research_name(*status.missing_prerequisite)),
           kGrey);
      draw_panel_button(research_row_link(row), "Show prerequisite");
    } else if (status.needs_university) {
      text(49,
           site && site->linked_university ? "University out of range"
                                           : "Requires a university",
           kGrey);
      if (site && site->linked_university)
        draw_panel_button(research_row_link(row), "Show university");
    } else if (status.busy) {
      text(49, "Another project in progress", kGrey);
      draw_panel_button(research_row_link(row), "Show active project");
    } else {
      text(49,
           status.capacity < cost.knowledge ? "Raise city knowledge limit"
           : status.missing_knowledge > 0
               ? "Need " + std::to_string(status.missing_knowledge) +
                     " more knowledge"
               : "Knowledge available",
           status.missing_knowledge > 0 ? kGrey : kGold);
      text(67,
           status.missing_gold > 0
               ? "Need " + std::to_string(status.missing_gold) + " more gold"
               : "Gold available",
           status.missing_gold > 0 ? kGrey : kGold);
    }
  }
  if (topics.empty()) {
    const auto b = research_button(0);
    draw_wrapped(b.x, b.y, b.w, body, kGrey,
                 research_filter_ == 1 ? "No research ready at this institution"
                 : research_filter_ == 2 ? "No locked research"
                 : research_filter_ == 3 ? "No completed research"
                                         : "No research available");
  }
  const bool active = std::ranges::any_of(economy_.projects, [&](const auto &p) {
    if (p.seconds_left <= 0 || p.complete || !owns_city(p.city)) return false;
    const int island = cities_[static_cast<std::size_t>(p.city)].island;
    return island >= 0 && static_cast<std::size_t>(island) < islands_.size();
  });
  draw_panel_button(research_control(6), "Show active research", active);
  const int pages = std::max(1, static_cast<int>((topics.size()+2)/3));
  draw_panel_button(research_arrow(-1), "<", research_page_ > 0);
  draw_panel_button(research_arrow(1), ">", research_page_ + 1 < pages);
  const auto label =
      std::to_string(research_page_ + 1) + " / " + std::to_string(pages);
  if (site && !site->is_university && site->linked_university)
    draw_panel_button(research_university_button(), "University " + label);
  else
    draw_text(renderer_, x + (w - text_width(label, s)) / 2,
              research_arrow(1).y + 7 * s, s, kGold, label);
}

void MapView::leave_research() {
  const int city = selected_research_city();
  if (city < 0)
    return;
  selected_building_.reset();
  building_picture_.reset();
  house_details_ = false;
  research_drawn_stamp_.reset();
  select_city(city);
}

bool MapView::click_research(float x, float y) {
  if (build_ || side_tab_ != SideTab::Info || selected_unit_ >= 0 ||
      save_browser_ || audio_page_ != AudioPage::None || house_details_ ||
      !contains(layout_.panel, x, y) || y < side_content_top())
    return false;
  const int city = selected_research_city();
  if (city < 0)
    return false;
  if (contains(research_control(0), x, y)) {
    leave_research();
    return true;
  }
  if (contains(research_control(1), x, y)) {
    const auto selected = *selected_building_;
    const auto &land = islands_[static_cast<std::size_t>(selected.island)];
    for (const auto &b : land.buildings)
      if (b.id == selected.id && b.x == selected.x && b.y == selected.y) {
        focus_building(land, b);
        break;
      }
    return true;
  }
  for (int i = 0; i < 4; ++i)
    if (contains(research_control(i + 2), x, y)) {
      research_filter_ = i;
      research_page_ = 0;
      research_cursor_.reset();
      research_drawn_stamp_.reset();
      return true;
    }
  if (contains(research_control(6), x, y)) {
    show_active_research();
    return true;
  }
  const auto site = assets::research_site(
      world(), object_lookup(), selected_building_->island,
      selected_building_->x, selected_building_->y, selected_building_->id);
  if (contains(research_university_button(), x, y) && site &&
      !site->is_university && site->linked_university) {
    show_research_university();
    return true;
  }
  const auto topics = research_topics();
  for (int direction : {-1, 1})
    if (contains(research_arrow(direction), x, y)) {
      research_page_ =
          std::clamp(research_page_ + direction, 0, std::max(0, static_cast<int>((topics.size()+2)/3)-1));
      research_cursor_ =
          topics.empty() ? std::nullopt
                         : std::optional{topics[std::min(
                               topics.size() - 1,
                               static_cast<std::size_t>(research_page_ * 3))]};
      research_drawn_stamp_.reset();
      return true;
    }
  const auto selected = *selected_building_;
  const auto stamp =
      std::tuple{selected.island, selected.x,       selected.y,
                 selected.id,     research_filter_, research_page_};
  if (research_drawn_stamp_ != stamp)
    return true;
  for (int row = 0; row < static_cast<int>(research_drawn_topics_.size());
       ++row) {
    const auto topic = research_drawn_topics_[static_cast<std::size_t>(row)];
    const auto status = assets::research_status_at(
        economy_, world(), object_lookup(), selected.island, selected.x,
        selected.y, selected.id, topic);
    const auto &project = economy_.research(topic);
    if (contains(research_row_link(row), x, y)) {
      if (project.seconds_left > 0 && project.city != city)
        show_active_research();
      else if (status.missing_prerequisite)
        reveal_research_topic(*status.missing_prerequisite);
      else if (status.needs_university)
        show_research_university();
      else if (status.busy)
        show_active_research();
      return true;
    }
    if (!contains(research_button(row), x, y))
      continue;
    research_cursor_ = topic;
    if (assets::start_research_at(economy_, world(), object_lookup(),
                                  selected.island, selected.x, selected.y,
                                  selected.id, topic)) {
      log_wait();
      assets::Action action;
      action.kind = assets::research_action(topic);
      action.city = city;
      actions_.push_back(action);
      research_drawn_stamp_.reset();
      if (save_path_)
        save_game(*save_path_);
    }
    return true;
  }
  return true;
}

bool MapView::show_research_university() {
  if (!selected_building_)
    return false;
  const auto selected = *selected_building_;
  const auto site =
      assets::research_site(world(), object_lookup(), selected.island,
                            selected.x, selected.y, selected.id);
  if (!site || site->is_university || !site->linked_university)
    return false;
  const auto [x, y, id] = *site->linked_university;
  const auto &land = islands_[static_cast<std::size_t>(selected.island)];
  const auto found = std::ranges::find_if(land.buildings, [&](const auto &b) {
    return b.id == id && b.x == x && b.y == y;
  });
  if (found == land.buildings.end())
    return false;
  select_city(site->city);
  selected_building_ =
      SelectedBuilding{selected.island, id, x, y, found->rotation};
  house_details_ = false;
  focus_building(land, *found);
  make_building_picture();
  research_drawn_stamp_.reset();
  return true;
}

bool MapView::show_active_research() {
  for (const auto topic : assets::kResearchTopics) {
    const auto &project = economy_.research(topic);
    if (project.seconds_left <= 0 || project.complete ||
        !owns_city(project.city))
      continue;
    const auto &city = cities_[static_cast<std::size_t>(project.city)];
    if (city.island < 0 ||
        static_cast<std::size_t>(city.island) >= islands_.size())
      return false;
    const auto &land = islands_[static_cast<std::size_t>(city.island)];
    std::optional<SelectedBuilding> best;
    bool access = false;
    for (const auto &b : land.buildings) {
      const auto site = assets::research_site(world(), object_lookup(),
                                              city.island, b.x, b.y, b.id);
      if (!site || site->city != project.city)
        continue;
      const bool supports =
          !assets::research_status_at(economy_, world(), object_lookup(),
                                      city.island, b.x, b.y, b.id, topic)
               .needs_university;
      if (!best || (supports && !access) ||
          (supports == access && std::tuple{b.x, b.y, b.id} <
                                     std::tuple{best->x, best->y, best->id})) {
        best = SelectedBuilding{city.island, b.id, b.x, b.y, b.rotation};
        access = supports;
      }
    }
    select_city(project.city);
    selected_building_ = best;
    house_details_ = false;
    research_filter_ = 0;
    if (best) {
      const auto found =
          std::ranges::find_if(land.buildings, [&](const auto &b) {
            return b.id == best->id && b.x == best->x && b.y == best->y;
          });
      focus_building(land, *found);
      make_building_picture();
      reveal_research_topic(topic);
    } else {
      building_picture_.reset();
      camera_.center = {static_cast<float>(city.x) + .5f,
                        static_cast<float>(city.y) + .5f};
      research_drawn_stamp_.reset();
    }
    return true;
  }
  return false;
}

bool MapView::handle_research_keys(const SDL_Event &event) {
  if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    research_escape_held_ = false;
  if (event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE &&
      research_escape_held_) {
    research_escape_held_ = false;
    return true;
  }
  if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
      research_escape_held_)
    return true;
  if ((event.type != SDL_EVENT_KEY_DOWN &&
       event.type != SDL_EVENT_MOUSE_WHEEL) ||
      !hud_active() || build_ || save_browser_ ||
      audio_page_ != AudioPage::None || house_details_ ||
      side_tab_ != SideTab::Info || selected_unit_ >= 0 ||
      selected_research_city() < 0)
    return false;
  if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
    research_escape_held_ = true;
    leave_research();
    return true;
  }
  const SDL_FPoint point =
      event.type == SDL_EVENT_MOUSE_WHEEL
          ? SDL_FPoint{event.wheel.mouse_x, event.wheel.mouse_y}
          : SDL_FPoint{mouse_x_, mouse_y_};
  if (!SDL_PointInRectFloat(&point, &layout_.panel) ||
      point.y < side_content_top())
    return false;
  const auto topics = research_topics();
  sync_research_selection(topics);
  if (event.type == SDL_EVENT_MOUSE_WHEEL) {
    if (event.wheel.integer_y != 0) {
      research_page_ = static_cast<int>(std::clamp(
          static_cast<long long>(research_page_) - event.wheel.integer_y, 0LL,
          static_cast<long long>(std::max(0, static_cast<int>((topics.size()+2)/3)-1))));
      research_cursor_ =
          topics.empty() ? std::nullopt
                         : std::optional{topics[std::min(
                               topics.size() - 1,
                               static_cast<std::size_t>(research_page_ * 3))]};
      research_drawn_stamp_.reset();
    }
    return true;
  }
  const auto key = event.key.key;
  if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
    if (!event.key.repeat && research_cursor_) {
      const auto found =
          std::ranges::find(research_drawn_topics_, *research_cursor_);
      if (found != research_drawn_topics_.end()) {
        const auto box = research_button(
            static_cast<int>(found - research_drawn_topics_.begin()));
        click_research(box.x + box.w / 2, box.y + box.h / 2);
      }
    }
    return true;
  }
  if (key != SDLK_UP && key != SDLK_DOWN && key != SDLK_HOME &&
      key != SDLK_END && key != SDLK_PAGEUP && key != SDLK_PAGEDOWN &&
      key != SDLK_LEFT && key != SDLK_RIGHT)
    return false;
  if (topics.empty())
    return true;
  const auto found = research_cursor_
                         ? std::ranges::find(topics, *research_cursor_)
                         : topics.end();
  const int index =
      found == topics.end() ? 0 : static_cast<int>(found - topics.begin());
  const int delta = key == SDLK_UP                           ? -1
                    : key == SDLK_DOWN                       ? 1
                    : key == SDLK_PAGEUP || key == SDLK_LEFT ? -3
                                                             : 3;
  const int next =
      key == SDLK_HOME ? 0
      : key == SDLK_END
          ? static_cast<int>(topics.size()) - 1
          : std::clamp(index + delta, 0, static_cast<int>(topics.size()) - 1);
  research_cursor_ = topics[static_cast<std::size_t>(next)];
  research_page_ = next / 3;
  research_drawn_stamp_.reset();
  return true;
}

} // namespace a1503::app
