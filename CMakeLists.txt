# a1503 - open-source engine for Anno 1503
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(a1503
    VERSION 0.33.0
    DESCRIPTION "Open-source engine reimplementation for Anno 1503"
    LANGUAGES C CXX)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not allowed. Use a build directory or a CMake preset.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "a1503 needs a 64-bit target.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(A1503_BUILD_GAME  "Build the game executable (needs SDL3)" ON)
option(A1503_BUILD_TOOLS "Build the command line tool a1503-tool" ON)
option(A1503_BUILD_TESTS "Build the unit tests"                   ON)
option(A1503_FETCH_SDL   "Download and build SDL3 when no installed SDL3 is found" ON)

set(A1503_OUTPUT_DIR "${PROJECT_BINARY_DIR}/bin" CACHE PATH "Folder the game and a1503-tool are built into")

function(a1503_set_output_dir target)
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${A1503_OUTPUT_DIR}$<0:>")
endfunction()

function(a1503_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    endif()
endfunction()

# zlib writes the PNG files of a1503-tool. macOS and most Linux systems bring it along.
find_package(ZLIB)

if(A1503_BUILD_GAME)
    find_package(SDL3 3.2 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        if(NOT A1503_FETCH_SDL)
            message(FATAL_ERROR "SDL3 3.2 or newer not found. Install it (brew install sdl3) or set A1503_FETCH_SDL=ON.")
        endif()
        message(STATUS "a1503: compatible SDL3 not installed, it is downloaded and built with the project")
        include(FetchContent)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.4.20
            GIT_SHALLOW TRUE
            SYSTEM)
        FetchContent_MakeAvailable(SDL3)
    endif()
endif()

add_subdirectory(engine)

if(A1503_BUILD_TOOLS)
    add_subdirectory(tools/a1503-tool)
endif()

if(A1503_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
