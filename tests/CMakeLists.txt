# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(a1503_tests test_main.cpp ${PROJECT_SOURCE_DIR}/engine/app/src/game_folder.cpp)
target_include_directories(a1503_tests PRIVATE ${PROJECT_SOURCE_DIR}/engine/app/src)
target_link_libraries(a1503_tests PRIVATE a1503_assets)
a1503_warnings(a1503_tests)

add_test(NAME unit COMMAND a1503_tests)

# Tests against the original data run when the game is found: A1503_DATA, or the copy beside
# the sources. Without it they skip themselves.
set(A1503_TEST_DATA "$ENV{A1503_DATA}")
if(NOT A1503_TEST_DATA AND EXISTS "${PROJECT_SOURCE_DIR}/Anno 1503 - History Edition/ToolGfx/Startup.tex")
    set(A1503_TEST_DATA "${PROJECT_SOURCE_DIR}/Anno 1503 - History Edition")
endif()
if(A1503_TEST_DATA)
    set_tests_properties(unit PROPERTIES ENVIRONMENT "A1503_DATA=${A1503_TEST_DATA}")
endif()
