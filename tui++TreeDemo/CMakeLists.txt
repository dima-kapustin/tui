cmake_minimum_required(VERSION 3.25)

# TreeDemo - exercises the Tree component (model, selection, expansion, the
# Scrollable contract and a custom cell renderer) inside a ScrollPane, on the
# text or sixel backend (the Look and Feel menu switches between them live).
#
#     TreeDemo [text|sixel]        text screen is the default
#     TreeDemo --log-events        ... with the event/resize/graphics log on
#
# The window shows a 30+ node project hierarchy in a ScrollPane, with a
# one-line status panel under it that follows the selection, the expansion
# state and the backend. Branch nodes carry a filled-square marker drawn by
# the demo's renderer. Try the arrow keys, Home/End, PgUp/PgDn, Enter, mouse
# clicks on rows and handles, double-clicks, the wheel, Tab to the menu bar
# and the live Look and Feel switch.
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically (see ScrollPaneDemo for the same
# arrangement). It can also be built as part of the tui super-build.
project(TreeDemo LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
