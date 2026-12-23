cmake_minimum_required(VERSION 3.25)

# tui++effects - the effect runtime and its plugins: EffectManager drives
# EffectPlugin instances on a 16 ms timer, the TTE-style CellGrid and
# TextEffectView animate text cells, and the built-in plugins cover component
# opacity (fade, cross-fade), all 37 TTE-style cell effects listed by
# text_effect_names(), and the MarkdownView effect block plugin. It is a
# standalone CMake project that depends on tui++; the core library never
# includes a tui++/effects/ header.
#
#     cmake -S tui++effects -B build-effects -G Ninja
#     cmake --build build-effects --parallel 16
project(tui++effects LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
)
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Inc/*.h"
)

add_library(${PROJECT_NAME} ${SOURCES} ${HEADERS})
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Inc)
target_link_libraries(${PROJECT_NAME} PUBLIC tui++)

add_subdirectory(tests)
