cmake_minimum_required(VERSION 3.25)

# SixelFontEditor - the interactive 16x32 glyph editor for the sixel font.
#
# Shows a 16x32 pixel grid of the current glyph: clicking a cell toggles its
# pixel, the arrows navigate glyphs, and the current glyph or the whole font
# dumps as the C hex rows SixelGraphics::blit_glyph renders from. Runs on the
# sixel backend only.
#
#     SixelFontEditor              interactive editor
#     SixelFontEditor bench        repaint benchmark
#     SixelFontEditor scrollbench  wheel-scroll coalescing check
#     SixelFontEditor sigtest      SIGINT terminal-restore check
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically:
#
#     cmake -S tui++SixelFontEditor -B tui++SixelFontEditor/build
#     cmake --build tui++SixelFontEditor/build --parallel
#     tui++SixelFontEditor/build/SixelFontEditor [bench|scrollbench|sigtest]
#
# It can also be built as part of the tui super-build (see the top-level
# CMakeLists.txt), where the tui++ target already exists. The canonical build
# is ./build.sh from the repository root, which gives every project the same
# environment and one compile_commands.json for clangd.
project(SixelFontEditor LANGUAGES CXX)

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
