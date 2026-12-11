cmake_minimum_required(VERSION 3.25)

# FileChooserDemo - the FileChooser/PathField demo for tui++.
#
# Builds a Frame with two buttons that open a modal FileChooser over a real
# directory (file mode and directories-only mode), a list/table view switch and
# an extension filter, and runs it on either terminal backend:
#
#     FileChooserDemo              text screen  (cell-based escape sequences)
#     FileChooserDemo text         same as the default
#     FileChooserDemo sixel        sixel screen (pixel-based graphics)
#
# The dialog's path field completes filesystem paths: one match fills the
# field, several list their candidates. Favourite/recent places come from the
# home and current directories.
project(FileChooserDemo LANGUAGES CXX)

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
