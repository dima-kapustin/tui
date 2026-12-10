cmake_minimum_required(VERSION 3.25)

# MarkdownDemo - exercises the MarkdownView component inside a ScrollPane on
# the text or sixel backend (the Look and Feel menu switches between them live).
#
#     MarkdownDemo [text|sixel] [--theme NAME] [--log-events] [file]
#
# text is the default backend. `file` replaces the built-in sample document;
# `--theme NAME` loads .tui/laf/<backend>/NAME.tui (the built-in theme when
# omitted); `--log-events` writes the event/resize/graphics history to stderr.
#
# The window shows the document in a ScrollPane under a File/View menu bar,
# with a one-line status panel that follows the last activated link target.
# The built-in sample exercises headings, inline styles, links, role classes,
# a GitHub callout, bullet and task lists, nested quotes, a fenced code block,
# a thematic break, a wrapping GFM table, basic HTML and a local image
# (assets/example.bmp). Try the wheel, the arrow/Page keys, a drag selection
# with Ctrl+Insert to copy, a click on a link and View > Look and Feel.
#
# This is a self-contained CMake project: when configured on its own it pulls
# in the sibling tui++ library automatically (see TableDemo for the same
# arrangement). It can also be built as part of the tui super-build.
project(MarkdownDemo LANGUAGES CXX)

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
