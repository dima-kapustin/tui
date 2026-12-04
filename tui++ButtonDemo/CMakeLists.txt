cmake_minimum_required(VERSION 3.25)

# ButtonDemo - the Button properties demo for tui++.
#
# Builds ONE component tree (a Frame with a File/LookAndFeel MenuBar over a
# panel of controls that restyle a single Button live: its label, its
# foreground and background colors, and its Enabled/Default/FocusPainted/
# BorderPainted/Shadow flags) and runs it on either terminal backend:
#
#     ButtonDemo            text screen  (cell-based escape sequences)
#     ButtonDemo text       same as the default
#     ButtonDemo sixel      sixel screen (pixel-based graphics)
#
# Mouse/keyboard: the check boxes toggle the button's flags, the label field
# renames it (Enter focuses it), the Choose... buttons open the color chooser,
# and the Look&Feel menu switches between the text and sixel backends without
# restarting (File > Quit, Ctrl+Q, exits).
project(ButtonDemo LANGUAGES CXX)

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
