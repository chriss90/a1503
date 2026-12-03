# SPDX-License-Identifier: GPL-3.0-or-later
# The game: a1503 (Linux, Windows) or a1503.app (macOS).
add_executable(a1503 WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/app.cpp
    src/gallery.cpp
    src/game_folder.cpp
    src/draw.cpp
    src/map_view.cpp
    src/save_browser.cpp
    src/ship_plan.cpp
    src/ship_route.cpp
    src/ship_cargo.cpp
    src/shipyard_panel.cpp
    src/settlement_panels.cpp
    src/research_panel.cpp
    src/ware_navigation.cpp
    src/ware_search.cpp
    src/player_panels.cpp
    src/production_overview.cpp
    src/production_details.cpp
    src/production_collection.cpp
    src/hud.cpp
    src/music.cpp
    src/music_panel.cpp
    src/preferences.cpp
    src/speech.cpp
    src/speech_panel.cpp
    src/object_layer.cpp)
target_link_libraries(a1503 PRIVATE a1503_assets SDL3::SDL3)
target_compile_definitions(a1503 PRIVATE A1503_VERSION="${PROJECT_VERSION}")
a1503_warnings(a1503)
a1503_set_output_dir(a1503)

if(APPLE)
    set_target_properties(a1503 PROPERTIES
        OUTPUT_NAME a1503
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME a1503
        MACOSX_BUNDLE_GUI_IDENTIFIER org.a1503.a1503
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
endif()
