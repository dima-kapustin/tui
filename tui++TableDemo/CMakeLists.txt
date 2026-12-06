cmake_minimum_required(VERSION 3.25)

# TableDemo - exercises the Table and TreeTable components (models, column
# models, per-column cell renderers, sorting, header focus and reordering, the
# in-place editor and the Scrollable contract) inside a ScrollPane, on the
# text or sixel backend (the Look and Feel menu switches between them live).
#
#     TableDemo [text|sixel]        text screen is the default
#     TableDemo --log-events        ... with the event/resize/graphics log on
#
# The window shows a 24-row file table or an 18-node project tree table, with
# a one-line status panel under it that follows the selected cell, the sort
# key, the header focus, the tree expansion state and the backend. The Size
# column is right-aligned by the demo's renderer; the Type column uses a
# colorizing one. Try the arrow keys, header clicks and gestures, the in-place
# editor, View > Table/Tree table, Columns > Wider/Narrower, View > Grid and
# the live Look and Feel switch.
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically (see TreeDemo for the same
# arrangement). It can also be built as part of the tui super-build.
project(TableDemo LANGUAGES CXX)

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
