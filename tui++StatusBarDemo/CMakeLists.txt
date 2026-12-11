cmake_minimum_required(VERSION 3.25)

# StatusBarDemo - the StatusBar demo for tui++.
#
# Builds a Frame with a one-row StatusBar at the bottom: the start slot follows
# a text field live, the end slot a check box, and five buttons post info,
# warning, error and sticky messages or clear them. The bar owns its timeout
# timer, so a message clears itself after three seconds:
#
#     StatusBarDemo              text screen  (cell-based escape sequences)
#     StatusBarDemo text         same as the default
#     StatusBarDemo sixel        sixel screen (pixel-based graphics)
project(StatusBarDemo LANGUAGES CXX)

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
