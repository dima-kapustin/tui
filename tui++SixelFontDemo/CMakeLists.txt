cmake_minimum_required(VERSION 3.25)

# SixelFontDemo - the interactive visual test for the sixel font.
#
# Shows the current letter of the 95 printable ASCII glyphs, rendered at a
# large size in every style (plain, bold, italic, bold+italic), plus an
# overview strip of all letters in their rated color. The user rates each
# letter and the program prints the rating summary on quit. Runs on the sixel
# backend only.
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically:
#
#     cmake -S tui++SixelFontDemo -B tui++SixelFontDemo/build
#     cmake --build tui++SixelFontDemo/build --parallel
#     tui++SixelFontDemo/build/SixelFontDemo
#
# It can also be built as part of the tui super-build (see the top-level
# CMakeLists.txt), where the tui++ target already exists. The canonical build
# is ./build.sh from the repository root, which gives every project the same
# environment and one compile_commands.json for clangd.
project(SixelFontDemo LANGUAGES CXX)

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
