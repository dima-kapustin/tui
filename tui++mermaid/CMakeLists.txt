cmake_minimum_required(VERSION 3.25)

# tui++mermaid - the mermaid block plugin for MarkdownView: the mermaid lexer,
# one parser per diagram family, the diagram scene and its view. It is a
# standalone CMake project that depends on tui++ and the tui++graph extension
# (graph model, layered layout and edge routing for the graph-family
# diagrams); the core library never includes a tui++/mermaid/ header.
#
#     cmake -S tui++mermaid -B build-mermaid -G Ninja
#     cmake --build build-mermaid --parallel 16
project(tui++mermaid LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()
if(NOT TARGET tui++graph)
    add_subdirectory(../tui++graph "${CMAKE_CURRENT_BINARY_DIR}/tui++graph")
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
)
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Inc/*.h"
)

add_library(${PROJECT_NAME} ${SOURCES} ${HEADERS})
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Inc)
target_link_libraries(${PROJECT_NAME} PUBLIC tui++ tui++graph)

add_subdirectory(tests)
