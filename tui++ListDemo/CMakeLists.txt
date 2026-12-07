cmake_minimum_required(VERSION 3.25)

# ListDemo - the List widget demo for tui++.
#
# Builds a Frame with a File/List/Look&Feel MenuBar over a scroll pane holding
# a 200-row List, and runs it on either terminal backend:
#
#     ListDemo              text screen  (cell-based escape sequences)
#     ListDemo text         same as the default
#     ListDemo sixel        sixel screen (pixel-based graphics)
#
# Mouse/keyboard: click selects a row, Shift+click extends the interval from
# the anchor and Ctrl+click toggles; Up/Down/Page/Home/End move the selection,
# Shift extends it, Ctrl+A selects everything and Enter reports the pick.
# The List menu picks the selection mode; the status line summarizes the
# selection. The Look & Feel menu switches between the text and sixel
# backends without restarting (File > Quit, Ctrl+Q, exits).
project(ListDemo LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists and this
    # block is skipped.
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
