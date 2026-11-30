# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(o1503_tests test_main.cpp ${PROJECT_SOURCE_DIR}/engine/app/src/game_folder.cpp)
target_include_directories(o1503_tests PRIVATE ${PROJECT_SOURCE_DIR}/engine/app/src)
target_link_libraries(o1503_tests PRIVATE o1503_assets)
o1503_warnings(o1503_tests)

add_test(NAME unit COMMAND o1503_tests)

# Tests against the original data run when the game is found: A1503_DATA, else the copy beside
# the sources. Without it they skip themselves.
set(O1503_TEST_DATA "$ENV{A1503_DATA}")
if(NOT O1503_TEST_DATA)
    set(O1503_TEST_DATA "$ENV{OPEN1503_DATA}")
endif()
if(NOT O1503_TEST_DATA AND EXISTS "${PROJECT_SOURCE_DIR}/Anno 1503 - History Edition/ToolGfx/Startup.tex")
    set(O1503_TEST_DATA "${PROJECT_SOURCE_DIR}/Anno 1503 - History Edition")
endif()
if(O1503_TEST_DATA)
    set_tests_properties(unit PROPERTIES ENVIRONMENT "A1503_DATA=${O1503_TEST_DATA}")
endif()
