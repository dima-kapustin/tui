cmake_minimum_required(VERSION 3.25)

# tui++demo - one browser for every component of tui++.
#
# A horizontal SplitPane holds a tree of components on the left and the demo of
# the selected component on the right. The menu bar follows the selection; the
# Look and Feel, Theme and Language menus are global.
#
#     tui++demo                       text screen, first page
#     tui++demo sixel                 sixel screen
#     tui++demo --page table          open a page directly
#     tui++demo --theme dark          load a named theme file
#     tui++demo --log-events          event/resize/graphics history on stderr
#
# The video page needs TUI_ENABLE_VIDEO; the microphone and sound pages need
# TUI_ENABLE_AUDIO. Both options are ON by default. In an audio-only build
# Sound decodes WAV/MP3/FLAC through miniaudio.
project(tui++demo LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists.
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/DemoApp.cpp
    src/DemoPage.cpp
    src/Catalog.cpp
    src/MenuUtil.cpp
    src/TextLine.cpp
    src/ThemeFiles.cpp
    src/Translations.cpp
    src/pages/BackgroundPage.cpp
    src/pages/ButtonPage.cpp
    src/pages/ColorChooserPage.cpp
    src/pages/FadePage.cpp
    src/pages/FileChooserPage.cpp
    src/pages/ImageViewPage.cpp
    src/pages/ListPage.cpp
    src/pages/MarkdownPage.cpp
    src/pages/MenuBarPage.cpp
    src/pages/MicrophonePage.cpp
    src/pages/ProgressBarPage.cpp
    src/pages/ScrollPanePage.cpp
    src/pages/SixelFontPage.cpp
    src/pages/SoundPage.cpp
    src/pages/StatusBarPage.cpp
    src/pages/SymbolsPage.cpp
    src/pages/TabbedPanePage.cpp
    src/pages/TablePage.cpp
    src/pages/TextAreaPage.cpp
    src/pages/TextEffectsPage.cpp
    src/pages/TreePage.cpp
    src/pages/VideoPage.cpp
    src/pages/WidgetsPage.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

# The markdown page draws mermaid fences through the tui++mermaid block plugin
# when the super-build carries it; without it the fences stay code blocks.
if(TARGET tui++mermaid)
    target_link_libraries(${PROJECT_NAME} PRIVATE tui++mermaid)
    target_compile_definitions(${PROJECT_NAME} PRIVATE TUI_DEMO_MERMAID=1)
endif()

# The Fade and Text effects pages drive the tui++effects extension when the
# super-build carries it; without it the pages are not registered.
if(TARGET tui++effects)
    target_link_libraries(${PROJECT_NAME} PRIVATE tui++effects)
    target_compile_definitions(${PROJECT_NAME} PRIVATE TUI_DEMO_EFFECTS=1)
endif()

# The FFmpeg DLLs need their own codec/support DLLs, and Windows resolves the
# whole tree before main() runs. Copy that closure beside the exe so a build
# tree started from Explorer works without the UCRT64 bin on PATH.
option(TUI_COPY_VIDEO_RUNTIME "Copy the FFmpeg runtime DLLs next to tui++demo on Windows" ON)

if(WIN32 AND TUI_ENABLE_VIDEO AND TUI_COPY_VIDEO_RUNTIME)
    get_filename_component(TUI_TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(TUI_RUNTIME_SEARCH_DIRS "${TUI_TOOLCHAIN_BIN}")

    find_file(TUI_LIBZ1_DLL NAMES libz-1.dll PATHS ENV PATH)
    if(TUI_LIBZ1_DLL)
        get_filename_component(TUI_LIBZ1_DIR "${TUI_LIBZ1_DLL}" DIRECTORY)
        list(APPEND TUI_RUNTIME_SEARCH_DIRS "${TUI_LIBZ1_DIR}")
    endif()

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DEXECUTABLE=$<TARGET_FILE:${PROJECT_NAME}>
            -DDESTINATION=$<TARGET_FILE_DIR:${PROJECT_NAME}>
            "-DSEARCH_DIRS=${TUI_RUNTIME_SEARCH_DIRS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../cmake/CopyRuntimeDependencies.cmake"
        COMMENT "Copying the FFmpeg runtime DLLs next to tui++demo"
        VERBATIM)
endif()

# The Markdown sample names its image relatively; keep the asset directory
# beside the executable as well as in the source tree.
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
    COMMENT "Copying the demo assets next to tui++demo"
    VERBATIM)

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
