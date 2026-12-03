// SPDX-License-Identifier: GPL-3.0-or-later
// The map viewer: a single island (Scenes/Islands/*.scp) or a scenario's whole world (*.sze) with
// its terrain (Textures/Felder.tex), relief (HEIGHT) and objects (Anlagen.dat). Isometric or
// top-down view, camera with mouse and keyboard.
#pragma once

#include "camera.hpp"
#include "a1503/assets/bgruppen_file.hpp"
#include "a1503/assets/construction.hpp"
#include "a1503/assets/economy.hpp"
#include "a1503/assets/game.hpp"
#include "hud.hpp"
#include "music.hpp"
#include "speech.hpp"
#include "draw.hpp"
#include "object_layer.hpp"
#include "a1503/assets/island_file.hpp"
#include "a1503/assets/scenario_file.hpp"
#include "a1503/assets/shipyards.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace a1503::app {

enum class MapSource { Islands, Scenarios };

struct MapViewSettings {
    bool isometric = true;
    bool relief = true;
    bool objects = true;
    std::optional<float> zoom;    // --zoom
    std::optional<Point> center;  // --center X,Y (fields)
    int rotation = 0;             // --turn N: quarter turns of the view
    std::optional<std::uint64_t> time_ms;  // --time MS: animations stand still at this moment
    std::optional<std::string> city;       // --city NAME: select this city and look at it
    std::optional<std::array<int, 3>> build;  // --build TAB,BUTTON,TURN: open the build menu there
    std::optional<std::filesystem::path> save;  // --save FILE: the savegame (F5/F9, and kept after each action)
    bool play = false;                          // --game (and Singleplayer): game time runs in scenarios
    std::optional<int> play_seconds;            // --play-seconds N: run N seconds of game time once loaded
};

class MapView {
public:
    MapView(SDL_Renderer* renderer, SDL_Window* window, const std::filesystem::path& game_folder);

    ~MapView();
    void configure(const MapViewSettings& settings);
    // `start_file`: relative to Scenes/Islands (islands) or to the game folder (scenarios).
    void enter(MapSource source, const std::string& start_file = {});
    Screen handle(const SDL_Event& event);
    void draw();
    void update_audio(bool active);
    // Savegames (see a1503/assets/game.hpp): the player's actions in the open scenario.
    bool save_game(const std::filesystem::path& file);
    // Whether game time runs (a game rather than the scenario viewer).
    void set_playing(bool playing);
    // Singleplayer: the first single player scenario (a file name starting with "single"), as a game.
    void enter_game();
    bool load_game(const std::filesystem::path& file);
    // Moves the picture by (dx, dy) pixels (for --benchmark).
    void pan(float dx, float dy) { camera_.pan(dx, dy); }

private:
    void draw_city_names(float ui, float lift);
    void build_borders();
    void draw_borders(float ui, float lift);
    assets::MountainResource placing_mountain_resource() const;
    std::string draw_mining_survey(float ui, float lift, bool placement);
    std::string draw_building_access(float ui, float lift);
    std::string draw_city_records(float ui, float lift);
    std::string draw_waterway_records(float ui, float lift);
    bool waterway_records_on_ = false;
    bool city_records_on_ = false;
    void draw_city_panel(float ui, float top);
    // The game's screen frame around the map (key U): bars, world map, the city in the side bar.
    bool hud_active() const { return hud_on_ && hud_.loaded(); }
    void build_world_map();
    void draw_hud(float lift);
    void draw_city_side_panel();
    std::string class_name(const std::string& people) const;
    std::string english_classes(std::string text) const;
    // Whether a city of the player has the inhabitants building `id` needs (cached).
    bool unlocked(std::uint16_t id);
    std::map<std::uint16_t, bool> unlocked_;
    std::pair<std::int64_t, std::size_t> unlocked_stamp_{-1, 0};
    enum class CityPage { Overview, Warehouse, Trade, Production };
    CityPage city_page_ = CityPage::Overview;
    int city_ware_first_ = 0;
    int city_ware_ = -1;
    int city_ware_sort_ = 0;
    std::string city_ware_query_;
    bool city_ware_searching_ = false;
    bool city_ware_query_selected_ = false;
    bool city_ware_escape_held_ = false;
    SDL_FRect city_ware_search_control(int control) const;
    const std::string& city_ware_name(int ware) const;
    bool city_ware_matches(int ware) const;
    void finish_city_ware_search();
    void change_city_ware_query();
    void append_city_ware_query(std::string_view text);
    bool handle_city_ware_search(const SDL_Event& event);
    void draw_city_ware_search();
    enum class CityWareFilter { All, Stock, Trade };
    CityWareFilter city_ware_filter_ = CityWareFilter::All;
    using CityWareStamp = std::tuple<int, CityPage, CityWareFilter, int, std::string>;
    CityWareStamp city_ware_view_stamp() const;
    std::optional<CityWareStamp> city_ware_drawn_stamp_;
    std::vector<int> city_ware_drawn_;
    int city_ware_drawn_first_ = 0;
    SDL_FRect city_filter_button(int index) const;
    SDL_FRect city_ware_chain_button(bool consumers) const;
    bool open_city_ware(int ware, bool trade, bool keep_query = false);
    bool handle_city_ware_keys(const SDL_Event& event);
    void reveal_city_ware();
    bool open_production_chain(int ware, bool consumers);
    void cycle_owned_city(int direction);
    bool set_city_trade(int ware, bool buy, int amount);
    bool adjust_city_trade(bool buy, int direction);
    struct SideList {
        SDL_FRect area, previous, next;
        float row_height;
        int rows;
    };
    void select_city(int city);
    bool owns_city(int city) const;
    bool city_panel_visible() const;
    bool click_city_panel(float x, float y, bool right);
    bool scroll_city_panel(float x, float y, int steps);
    bool handle_city_list_keys(const SDL_Event& event);
    bool change_city_trade(int ware, bool buy);
    SDL_FRect city_page_tab(CityPage page) const;
    SideList side_list(float top, float row_height) const;
    SideList city_ware_list() const;
    std::vector<int> city_wares() const;
    void draw_city_overview(const assets::City& city);
    void draw_city_wares(const assets::City& city);
    int production_filter_ = 0;
    int production_first_ = 0;
    bool production_problems_only_ = false;
    int production_sort_ = 0;
    int production_ware_filter_ = -1;
    bool production_consumers_ = false;
    SDL_FRect production_ware_filter_button() const;
    SDL_FRect production_supplier_button(int line) const;
    bool open_production_suppliers(int ware);
    std::string production_collection_text(const assets::IslandObject& site, int line) const;
    bool production_details_ = false;
    int production_resource_line_ = -1;
    int production_collection_line_ = -1;
    std::optional<std::tuple<int, int, int>> production_collection_depot(const assets::IslandObject& site, int line) const;
    SDL_FRect production_collection_button(int line) const;
    bool toggle_production_collection(int line);
    void draw_production_collection(float lift);
    SDL_FRect production_resource_button(int action) const;
    void draw_production_resources();
    const assets::IslandObject* production_growth_target() const;
    std::optional<std::pair<int, int>> production_resource_plant_choice();
    bool start_production_resource_planting();
    bool click_production_resources(float x, float y, bool right);
    SDL_FRect production_details_button() const;
    SDL_FRect production_detail_action(int action) const;
    SDL_FRect production_detail_card(int line) const;
    const assets::IslandObject* selected_production_site() const;
    void draw_production_details();
    SDL_FRect production_detail_ware(int line, bool input) const;
    bool open_production_ware(int ware, bool trade);
    bool click_production_details(float x, float y, bool right);
    std::optional<std::tuple<int, int, std::uint16_t>> production_cursor_;
    SDL_FRect production_sort_button() const;
    int production_cursor_index(const std::vector<std::size_t>& sites) const;
    bool handle_production_keys(const SDL_Event& event);
    void keep_production_cursor_visible();
    void open_city_production(std::size_t index);
    std::string production_site_name(const assets::IslandObject& site) const;
    SDL_FRect production_problems_button() const;
    std::string production_status_text(const assets::AnlageInfo& info, const assets::IslandObject& site) const;
    SDL_FRect production_filter_button(int index) const;
    SDL_FRect production_bulk_button(bool paused) const;
    int set_filtered_production_paused(bool paused);
    SideList city_production_list() const;
    std::vector<std::size_t> city_production_sites() const;
    void draw_city_production();
    bool click_city_production(float x, float y, bool right);
    bool apply_production_policy(int island, const assets::IslandObject& site, assets::ProductionPolicy policy, bool persist = true);
    std::string need_label(const std::string& name) const;
    void draw_building_side_panel();
    bool house_details_ = false;
    int house_need_first_ = 0;
    SDL_FRect house_details_button() const;
    bool click_house_details(float x, float y);
    bool scroll_house_details(float x, float y, int steps);
    SideList house_need_list() const;
    void draw_house_details(const assets::HouseholdStatus& status, const std::string& title);
    void draw_production_controls(const assets::AnlageInfo& info, const assets::IslandObject& site);
    bool click_production_controls(float x, float y);
    SDL_FRect production_button(int line) const;
    SDL_FRect ore_upgrade_button() const;
    assets::BuildCheck check_selected_ore_upgrade(int island, const assets::IslandObject& site);
    void draw_paused_production(float lift);
    void draw_fire_incidents(float lift);
    void focus_fire();
    void focus_illness();
    void focus_depleted_mine();
    void focus_next_building(std::optional<std::tuple<int, int, int>>& cursor,
                             const std::function<bool(int, const assets::IslandObject&)>& matches);
    bool is_depleted_mine(const assets::Island& island, const assets::IslandObject& building) const;
    std::optional<std::tuple<int, int, int>> last_mine_focus_;
    std::int64_t ore_alert_until_ = 0;
    void focus_building(const assets::Island& island, const assets::IslandObject& building);
    std::optional<std::tuple<int, int, int>> last_illness_focus_;
    // The building whose fields hold the ground under (sx, sy) in map coordinates.
    struct SelectedBuilding {
        int island = -1;
        std::uint16_t id = 0;
        int x = 0;  // its first field on the island
        int y = 0;
        int rotation = 0;
    };
    std::optional<SelectedBuilding> building_at(float sx, float sy) const;
    void refresh_selected_building();
    void make_building_picture();
    void hud_click(Hud::Button button);
    void turn_view(int quarters);

    // Building (key C): the building's footprint follows the mouse; roads can be drawn in a stroke.
    struct Build {
        int tab = 0;
        int button = -1;        // in the tab, -1 none
        std::uint16_t id = 0;   // the building chosen
        int rotation = 0;
        int scroll = 0;         // first visible row of the tab's list
        bool demolish = false;  // key X: clicks demolish instead
        bool road = false;
        bool plant = false;
    };
    struct Hover {
        int island = -1;
        int x = 0;  // the building's first field on the island
        int y = 0;
        int rotation = 0;  // the building's there: the chosen one, or the one facing the sea
    };
    struct RoadDrag {
        Hover start;
        Hover end;
        bool alternate_turn = false;
        assets::RoadLine preview{};
        std::int64_t preview_second = -1;
    };
    struct AreaDrag {
        Hover start;
        Hover end;
        bool moved = false;
        std::vector<assets::ClearTarget> targets{};
        assets::PlantArea planting{};
        std::vector<int> fertility{};
        std::optional<assets::CropSiteSurvey> fertility_summary{};
        int infertile_fields = 0;
        std::int64_t preview_second = -1;
        assets::Footprint area() const;
    };
    struct PanelItem {
        SDL_FRect rect;
        int tab = -1;     // a tab's icon
        int button = -1;  // a row of the list
    };
    static constexpr int kBuildColumns = 4;
    struct BuildGrid {
        float top = 0, tabs_left = 0, tab_w = 0, tab_h = 0, left = 0, cell = 0, gap = 0, info_top = 0;
        int rows = 1;  // of icons that fit
    };
    // The side panel's tabs (MAINTAB, in the game's order) and pages.
    enum class SideTab { Build, Player, Info, Options };
    SideTab side_tab_ = SideTab::Info;
    enum class OptionAction { Save, Load, Pause, Speed1, Speed2, Speed4, Speed8, Menu, Settings, Balance, Statistics, ActiveHelp, EdgeScroll, EdgeSpeed, Names, Borders, Shadows, WaterEffects };
    SDL_FRect side_tab_rect(int k) const;
    float side_content_top() const;
    void draw_side_page(const std::string& title, SDL_Color colour);
    void draw_side_heading(SDL_FRect heading, const std::string& title, SDL_Color colour, const char* plank = "PLANKEGROSS");
    void draw_side_tabs();
    void draw_player_page();
    void draw_player_balance();
    enum class PlayerPage { Balance, Cities, Fleet };
    PlayerPage player_page_ = PlayerPage::Balance;
    int city_sort_ = 0;
    int fleet_filter_ = 0;
    int fleet_sort_ = 0;
    std::array<std::optional<int>, 3> player_cursor_{};
    std::vector<std::pair<SDL_FRect, int>> player_drawn_rows_;
    std::optional<std::tuple<PlayerPage, int, int, int>> player_drawn_stamp_;
    SDL_FRect fleet_control(int index) const;
    void sync_player_selection(const std::vector<int>& entries);
    std::array<int, 3> player_first_{};
    std::array<int, 3> player_selected_{};
    SDL_FRect player_tab(int index) const;
    SDL_FRect player_page_button(int index) const;
    SideList player_list() const;
    double city_population(int city);
    std::vector<int> player_entries();
    void open_player_entry(int index);
    void open_player_route(int index);
    bool handle_player_panel(const SDL_Event& event);
    int selected_research_city();
    bool handle_research_keys(const SDL_Event& event);
    SDL_FRect research_university_button() const;
    bool show_research_university();
    int research_page_ = 0;
    int research_page_count();
    int research_filter_ = 0;
    std::optional<assets::ResearchTopic> research_cursor_;
    std::vector<assets::ResearchTopic> research_drawn_topics_;
    std::optional<std::tuple<int, int, int, std::uint16_t, int, int>> research_drawn_stamp_;
    bool research_escape_held_ = false;
    std::vector<assets::ResearchTopic> research_topics();
    void sync_research_selection(const std::vector<assets::ResearchTopic>& topics);
    void reveal_research_topic(assets::ResearchTopic topic);
    SDL_FRect research_control(int index) const;
    SDL_FRect research_row_link(int row) const;
    bool show_active_research();
    void leave_research();
    SDL_FRect research_button(int row) const;
    SDL_FRect research_arrow(int direction) const;
    void draw_research(int city);
    bool click_research(float x, float y);
    std::optional<assets::Shipyard> selected_shipyard();
    SDL_FRect shipyard_button(int row) const;
    SDL_FRect shipyard_type_button(int index, int count) const;
    SDL_FRect shipyard_cost_row(int row) const;
    std::optional<std::tuple<int, int, int>> shipyard_view_key_;
    std::uint32_t shipyard_figure_ = 0;
    std::optional<std::tuple<int, int, int, std::uint32_t, bool>> shipyard_drawn_;
    bool shipyard_escape_held_ = false;
    void sync_shipyard_choice(const assets::Shipyard& yard);
    bool handle_shipyard_keys(const SDL_Event& event);
    bool building_frame_visible();
    void leave_shipyard();
    std::optional<SelectedBuilding> shipyard_research_site();

    void draw_shipyard(const assets::Shipyard& yard);
    bool click_shipyard(float x, float y);
    struct ShipNameEdit {
        int unit = -1;
        std::string text;
    };
    std::optional<ShipNameEdit> ship_name_edit_;
    bool ship_name_escape_held_ = false;
    int overboard_confirm_ = -1;  // the ship whose cargo goes overboard with the next click
    bool ship_orders_available() const;
    SDL_FRect ship_route_button() const;
    SDL_FRect ship_overboard_button() const;
    SDL_FRect ship_name_box() const;
    void finish_ship_name(bool apply);
    bool handle_ship_orders(const SDL_Event& event);
    SDL_FRect warehouse_upgrade_button() const;
    void draw_warehouse_upgrade(const assets::WarehouseUpgrade& check);
    bool click_warehouse_upgrade(float x, float y);
    void draw_options_page();
    void open_music();
    void draw_music();
    bool handle_music(const SDL_Event& event);
    SDL_FRect music_play_button() const;
    SDL_FRect audio_slider() const;
    bool handle_audio_slider(const SDL_Event& event);
    void draw_audio_slider(float volume, bool enabled);
    void close_audio_page();
    void draw_audio_row(SDL_FRect row, std::string_view title, bool enabled, bool checked, bool selected = false);
    bool audio_slider_drag_ = false;
    bool settings_page_ = false;
    int music_selection_ = -1;
    SideList music_list() const;
    int music_first_ = 0;
    std::filesystem::path preferences_file_;
    bool preferences_dirty_ = false;
    Uint64 preferences_changed_at_ = 0;
    std::string preferences() const;
    void load_preferences();
    void store_preferences();
    void preferences_changed();
    enum class AudioPage { None, Music, Speech };
    AudioPage audio_page_ = AudioPage::None;
    SDL_FRect speech_row(std::size_t index) const;
    void draw_speech();
    bool handle_speech(const SDL_Event& event);
    std::vector<std::pair<SDL_FRect, OptionAction>> option_buttons() const;
    Screen option_clicked(OptionAction action);
    std::vector<std::pair<SDL_FRect, OptionAction>> status_time_buttons() const;
    bool click_status_bar(float x, float y);
    SDL_FRect status_help_rect() const;
    void draw_status_bar(std::string title, const std::string& short_title, std::size_t fires, std::size_t sick, bool ore);
    void draw_crop_meter(SDL_FRect icon, int percent);
    bool hud_help_ = false;
    std::array<SDL_FRect, 4> status_alerts_{};
    int status_island_ = -1;
    int status_city_ = -1;
    std::optional<std::tuple<int, std::int64_t, std::size_t>> status_population_stamp_;
    double status_population_ = 0;

    struct SaveEntry {
        std::filesystem::path file;
        std::filesystem::file_time_type modified;
        std::string detail;
        bool loadable = false;
    };
    struct SaveBrowser {
        std::vector<SaveEntry> entries;
        int selected = -1;
        int first = 0;
        std::optional<std::string> name;
        std::string message;
        bool save_mode = true;
        std::optional<std::filesystem::path> pending_delete;
        std::optional<SaveEntry> pending_overwrite;
    };
    struct SaveLayout {
        std::array<SDL_FRect, 5> tabs;
        SDL_FRect create, erase, prev, next, load, list, selected_heading;
        float row_height;
        int rows;
    };
    std::optional<SaveBrowser> save_browser_;
    SaveLayout save_layout() const;
    bool over_option_tabs(SDL_FPoint point) const;
    bool handle_option_tabs(const SDL_Event& event);
    void draw_option_tabs();
    void refresh_saves();
    void close_save_browser();
    void draw_save_browser();
    bool handle_save_browser(const SDL_Event& event);
    void store_named_save();
    bool quick_load_game();
    void autosave_if_due();
    std::int64_t autosave_period_ = 0;
    bool scenario_available(const std::string& name) const;
    bool write_save(const std::filesystem::path& file, bool replace);
    BuildGrid build_grid() const;
    void draw_founding_hint();
    void load_build_menu();
    float draw_wrapped(float x, float y, float width, float scale, SDL_Color colour, const std::string& text) const;
    float mouse_x_ = -1;  // the mouse in render coordinates
    float mouse_y_ = -1;
    void toggle_build();
    void toggle_demolition();
    SDL_FRect demolition_button() const;
    std::vector<PanelItem> build_panel_items() const;
    void draw_build_panel();
    void draw_build_ghost(float lift);
    std::optional<assets::CropSiteSurvey> hover_fertility_;
    void draw_fertility_preview(float lift);
    void update_hover(float mx, float my);
    std::uint16_t menu_build_id(const assets::BuildButton& button) const;
    void select_build_button(int tab, int button);
    void place_hovered();
    void update_road_drag(float x, float y);
    void finish_road_drag(float x, float y);
    void update_area_drag(float x, float y);
    void finish_area_drag(float x, float y);
    std::optional<Hover> drag_field_at(float x, float y) const;
    std::optional<Hover> field_at(float mx, float my) const;
    void update_hover_at_mouse();
    void set_build_preview(assets::BuildCheck check);
    std::optional<assets::Costs> status_construction_cost() const;
    void after_change(int island, bool territory_changed = false, bool persist = true);
    std::filesystem::path default_save_path() const;
    assets::World world() {
        return assets::World{islands_,  cities_, players_, ware_types_, texts_ ? texts_->section("STAEDTE") : nullptr, &units_,
                             bgruppen_ ? &*bgruppen_ : nullptr, &object_ids_, &economy_, world_width_, world_height_,
                             &ship_types_, texts_ ? texts_->section("SHIPS") : nullptr};
    }
    assets::DemolishResult demolish_check_;
    // Ships: the one selected (index into units_, -1 none), where the units stood a game second
    // ago (drawn between that and now while sailing).
    int selected_unit_ = -1;
    std::vector<assets::Waypoint> units_before_;
    std::vector<assets::ShipType> ship_types_;
    int unit_at(float mx, float my) const;
    void draw_ship_page();
    struct TradeRouteEditor {
        int unit;
        assets::ShipTradeOrder draft;
        assets::TradePlan plan{};  // rules 25, with the stop, action and goods shown
        int stop = 0, action = 0, slot = 0;
    };
    std::optional<TradeRouteEditor> trade_route_editor_;
    bool plan_editor() const;
    bool pick_plan_port(float mx, float my);
    const assets::TradePlan& shown_plan() const;
    SDL_FRect ship_plan_row(int row) const;
    SDL_FRect ship_plan_half(int row, bool right) const;
    int ship_plan_row_at(float x, float y) const;
    void clamp_plan_cursor();
    void open_plan_editor();
    void draw_ship_plan(const assets::Unit& unit);
    void cycle_ship_plan(int row, int direction);
    void edit_plan_stops(bool remove);
    bool click_ship_plan(float x, float y);
    bool open_plan_stock();
    bool owns_selected_ship() const;
    void cycle_owned_ship(int direction);
    SDL_FRect ship_route_stock_button(bool destination) const;
    SDL_FRect ship_route_swap_button() const;
    bool handle_ship_route_keys(const SDL_Event& event);
    bool ship_route_escape_held_ = false;
    bool open_ship_route_stock(bool destination);
    SDL_FRect ship_route_row(int row) const;
    void draw_panel_button(SDL_FRect rect, const std::string& label, bool enabled = true, bool active = false);
    void draw_ship_trade_route(const assets::Unit& unit);
    bool click_ship_trade_route(float x, float y);
    bool scroll_ship_trade_route(float x, float y, int direction);
    void cycle_ship_trade_route(int row, int direction);
    void apply_ship_trade_route(bool erase = false);
    bool focus_route_warning();
    void draw_sailing_ships(float lift);
    void draw_collection_carts(float lift);
    void draw_tavern_porters(float lift);
    void sail_selected_to(float mx, float my);
    struct ShipCargoPanel {
        bool warehouse = false;
        int first_hold = 0;
        int first_ware = 0;
        int dock = -1;
        int count = 0;
        std::vector<std::pair<SDL_FRect, int>> transfer_rows;
        int& first() { return warehouse ? first_ware : first_hold; }
    };
    ShipCargoPanel ship_cargo_;
    bool ship_cargo_visible() const;
    int ship_cargo_dock();
    SDL_FRect ship_cargo_tab(bool warehouse) const;
    SideList ship_cargo_list() const;
    void scroll_ship_cargo_rows(int delta);
    bool scroll_ship_cargo(float x, float y, int steps);
    bool click_ship_trade(float x, float y, bool right);
    std::vector<assets::Action> actions_;             // the player's actions since the scenario was opened
    assets::StepReport last_step_;                    // the economy's last second
    std::set<int> plant_islands_changed_;              // refresh the affected maps once after a frame's ticks
    std::vector<std::uint16_t> object_ids_;           // all objects (Anlagen.dat and .addon)
    std::optional<std::filesystem::path> save_path_;  // --save
    assets::ObjectLookup object_lookup() const;
    std::optional<Build> build_;
    std::vector<assets::BuildTab> build_menu_;
    std::optional<Hover> hover_;
    assets::PlacementCheck hover_check_;
    std::uint16_t hover_building_id_ = 0;
    std::string build_message_;
    int placed_ = 0;
    // Where the hovered building would stand: the human player's city that owns its ground (-1
    // none), and what is missing to pay for it.
    int hover_city_ = -1;
    int hover_funding_ship_ = -1;
    bool hover_founds_ = false;  // a warehouse there founds a city
    std::string hover_missing_;
    std::vector<assets::TerritoryBlock> hover_market_territory_;
    std::vector<assets::IslandObject> hover_bridge_;
    assets::Costs hover_bridge_cost_{};
    int human_player() const;  // index into players_ of the human player, -1 none
    std::optional<RoadDrag> road_drag_;   // left button held with a road selected
    std::optional<AreaDrag> area_drag_; // left button held for clearing or planting
    std::optional<std::array<int, 3>> pending_build_;  // --build, applied once the map is loaded
    // Game time (see a1503/assets/economy.hpp).
    void tick();
    void advance_one_second();
    void log_wait();  // the seconds since the last action, as a wait action
    assets::Economy economy_;
    bool paused_ = false;
    int speed_ = 1;              // game seconds per real second
    double clock_carry_ = 0;     // game seconds not yet run
    Uint64 last_tick_ = 0;
    int unlogged_seconds_ = 0;
    std::optional<int> pending_play_;  // --play-seconds
    // World point <-> point on the world map's diamond.
    MinimapDiamond minimap_diamond() const;
    SDL_FRect minimap_window() const;
    std::optional<Point> from_world_map(float sx, float sy, bool clamp_to_edge = false) const;
    void scroll_at_edges(double seconds);
    // The city whose territory holds the ground under (sx, sy), or -1.
    int city_at(float sx, float sy) const;
    int city_colour(const assets::City& city) const;  // index into assets::kPlayerColours

    struct Slot {
        float u = 0;  // top-left of the texture in the atlas, 0..1
        float v = 0;
    };
    struct WaterSample {
        std::size_t vertex;
        SDL_FPoint uv;
        float shore_alpha = 0;
    };
    struct RiverSample {
        std::size_t vertex;
        SDL_FPoint uv;
        Point downstream;
        float opacity;
        bool second;
        bool foam;
    };
    // A piece of an island's terrain, 32x32 fields: only pieces on the screen are computed and drawn.
    struct Chunk {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // world bounds in fields
        std::vector<SDL_Vertex> vertices;
        std::vector<float> world;              // per vertex: x, y, height
        std::vector<int> indices;
        std::vector<WaterSample> sea;
        std::vector<WaterSample> surf;
        std::vector<RiverSample> river;
        std::uint64_t generation = 0;          // camera generation the screen positions belong to
    };
    // One island's terrain, its chunks in back-to-front order.
    struct Mesh {
        int x = 0;  // position in the world
        int y = 0;
        int width = 0;
        int height = 0;
        std::vector<Chunk> chunks;
        int island = 0;                // index into islands_
        // Far away the island is drawn as one picture rendered once (with its objects).
        TexturePtr impostor;
        std::string impostor_key;      // view settings the picture was made for
        float impostor_w = 0;
        float impostor_h = 0;
        Point impostor_anchor;         // where the island's middle lies in the picture
    };
    struct Files {
        std::vector<std::filesystem::path> paths;  // relative to `root`
        std::filesystem::path root;
        std::size_t current = 0;
        bool loaded = false;
    };

    void load_textures();
    Files& files() { return source_ == MapSource::Islands ? island_files_ : scenario_files_; }
    void open_current();
    void step(int delta);
    void build_meshes();
    void build_mesh(const assets::Island& island, Mesh& mesh);
    // Draws a mesh's terrain with `camera`; `cache`: keep the screen positions for the next frame.
    void draw_terrain(Mesh& mesh, const Camera& camera, float lift, bool cache, std::uint64_t time = 0);
    SDL_FPoint water_uv(float u, float v) const;
    void build_impostor(Mesh& mesh, const std::string& key);
    bool playing_scenario() const { return source_ == MapSource::Scenarios && settings_.play; }
    Camera::ZoomRange zoom_range() const { return playing_scenario() ? Camera::kGameZoom : Camera::kViewerZoom; }
    void fit(bool keep_game_center = false);
    void update_screen_size();
    float lift_per_height() const;

    SDL_Renderer* renderer_;
    SDL_Window* window_;
    std::filesystem::path game_folder_;
    Music music_;
    Speech speech_;
    MapSource source_ = MapSource::Islands;
    Files island_files_;
    Files scenario_files_;
    bool textures_loaded_ = false;

    // All Felder.tex textures in one atlas.
    TexturePtr atlas_;
    std::map<std::uint16_t, Slot> slots_;
    float slot_size_ = 0;
    Slot moving_water_;
    Slot water_foam_;
    float water_period_ = 0;
    SDL_FColor sea_color_{0.12f, 0.27f, 0.45f, 1};  // average of the sea texture, for the open world

    std::vector<assets::Island> islands_;
    std::vector<assets::Unit> units_;
    std::vector<assets::City> cities_;     // refer to islands_ by index (the embedded islands come first)
    std::vector<assets::Player> players_;
    bool names_on_ = true;
    bool edge_scroll_on_ = true;
    int edge_scroll_speed_ = 720;
    Hud hud_;
    bool hud_on_ = true;
    Hud::Layout layout_;          // valid when hud_active()
    SDL_FRect map_rect_{};        // where the map is drawn, in render coordinates
    TexturePtr world_map_;        // one pixel per field
    int world_map_zoom_ = 1;      // 1, 2, 4: the world map shows 1/zoom of the world, around the view
    std::optional<SDL_FRect> minimap_drag_window_;  // the visible world region held fixed during a drag
    std::optional<SelectedBuilding> selected_building_;
    TexturePtr building_picture_;
    float building_picture_w_ = 0;
    float building_picture_h_ = 0;
    std::optional<assets::BGruppen> bgruppen_;  // prices, house capacities
    std::map<std::uint16_t, assets::Rgba> mean_colours_;  // of the Felder.tex textures, by id
    std::vector<int> ware_icon_;  // per ware id: the icon index (Texte.dat order), -1 none
    // The edges of the cities' territories: field corners (world) and their HEIGHT.
    struct Border {
        float x0, y0, h0, x1, y1, h1;
        int city;
    };
    std::vector<Border> borders_;
    std::size_t borders_cities_ = 0;  // how many cities borders_ was made for
    bool borders_on_ = true;
    bool mining_survey_on_ = false;
    bool ambient_routes_on_ = false;
    std::optional<assets::AmbientKind> ambient_route_filter_;
    std::optional<std::uint64_t> preview_time_ms_;
    assets::MountainResource survey_resource_ = assets::MountainResource::None;
    bool entrance_overlay_ = false;
    int selected_city_ = -1;
    float press_x_ = 0;  // where the mouse button went down: a click selects a city
    float press_y_ = 0;
    // What stands in a city: its houses by class, the other buildings by name.
    struct CitySummary {
        std::array<int, 5> houses{};  // pioneers, settlers, citizens, merchants, aristocrats
        std::vector<std::pair<std::string, int>> buildings;  // most first
        int warehouses = 0;
        int total = 0;
    };
    std::vector<CitySummary> summaries_;  // per city
    void summarise_cities();
    std::vector<std::string> ware_names_;
    std::vector<std::string> ware_types_;  // WARETYPE names (German), by ware id  // of the open scenario, in the installation's language
    std::optional<assets::TextFile> texts_;
    std::vector<Mesh> meshes_;
    int world_width_ = 0;
    int world_height_ = 0;
    bool whole_world_ = false;  // scenario: draw the sea of the whole world
    // The textured open sea around the islands, rebuilt when the camera moves (generation_).
    void draw_open_sea(std::uint64_t time);
    std::vector<SDL_Vertex> sea_vertices_;
    std::vector<WaterSample> sea_samples_;
    std::vector<int> sea_indices_;
    std::uint64_t sea_generation_ = 0;
    int substituted_ = 0;
    int missing_ = 0;
    std::uint64_t generation_ = 1;
    Camera drawn_camera_{};
    float drawn_lift_ = -1;

    std::string info_;
    std::string error_;

    Camera camera_;
    MapViewSettings settings_;
    bool relief_ = true;
    bool objects_on_ = true;
    ObjectLayer objects_;
    float relief_scale_ = 1.0f;
    bool dragging_ = false;
};

}  // namespace a1503::app
