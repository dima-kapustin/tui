cmake_minimum_required(VERSION 3.25)

# tui++graph - the graph drawing extension: graph model, layered layout,
# orthogonal edge routing, DOT loader and the tui++graph viewer app. It is a
# standalone CMake project that depends on tui++; the core library never
# includes a tui++/graph/ header.
#
#     cmake -S tui++graph -B build-graph -G Ninja
#     cmake --build build-graph --parallel 16
project(tui++graph LANGUAGES CXX)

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
add_subdirectory(apps/tui++graph)
