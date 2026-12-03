cmake_minimum_required(VERSION 3.25)

# SymbolTest - the glyph coverage sheet for tui++.
#
# Builds one component tree (a Frame with a read-only TextArea holding every
# symbol the toolkit paints, one line per glyph with its code point, UTF-8
# bytes and name) and runs it on either terminal backend:
#
#     SymbolTest             text screen  (cell-based escape sequences)
#     SymbolTest text        same as the default
#     SymbolTest sixel       sixel screen (pixel-based graphics)
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically:
#
#     cmake -S tui++SymbolTest -B tui++SymbolTest/build
#     cmake --build tui++SymbolTest/build --parallel
#     tui++SymbolTest/build/SymbolTest [text|sixel]
#
# It can also be built as part of the tui super-build (see the top-level
# CMakeLists.txt), where the tui++ target already exists. The canonical build
# is ./build.sh from the repository root, which gives every project the same
# environment and one compile_commands.json for clangd.
project(SymbolTest LANGUAGES CXX)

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
