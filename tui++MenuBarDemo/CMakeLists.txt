cmake_minimum_required(VERSION 3.25)

# MenuBarDemo - the interactive MenuBar demo for tui++.
#
# Builds ONE component tree (a Frame with a File/Edit MenuBar over a content
# panel) and runs it on either terminal backend:
#
#     MenuBarDemo            text screen  (cell-based escape sequences)
#     MenuBarDemo text       same as the default
#     MenuBarDemo sixel      sixel screen (pixel-based graphics)
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically:
#
#     cmake -S tui++MenuBarDemo -B tui++MenuBarDemo/build
#     cmake --build tui++MenuBarDemo/build --parallel
#     tui++MenuBarDemo/build/MenuBarDemo [text|sixel]
#
# It can also be built as part of the tui super-build (see the top-level
# CMakeLists.txt), where the tui++ target already exists. The canonical build
# is ./build.sh from the repository root, which gives every project the same
# environment and one compile_commands.json for clangd.
project(MenuBarDemo LANGUAGES CXX)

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
