cmake_minimum_required(VERSION 3.25)
project(tui LANGUAGES CXX)

# The shared environment (C++26, UNICODE, static MinGW runtime, compile
# commands) lives in one module used by the super-build and by every project
# configured on its own.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/TuiCommon.cmake)

add_subdirectory(tui++)
add_subdirectory(tui++tests)

# The graph drawing extension: model, layout, edge routing and the viewer app.
option(TUI_ENABLE_GRAPH "Build the tui++graph extension" ON)
if(TUI_ENABLE_GRAPH)
    add_subdirectory(tui++graph)
endif()

# The mermaid block plugin for MarkdownView (parses mermaid fences into graph
# scenes and diagram scenes; depends on tui++graph). Added before the demo so
# the demo's page can link it when it is on.
option(TUI_ENABLE_MERMAID "Build the tui++mermaid block plugin" ON)
if(TUI_ENABLE_MERMAID AND TUI_ENABLE_GRAPH)
    add_subdirectory(tui++mermaid)
endif()

# The animation/effect plugin extension: the effect runtime and the
# TTE-style text and component effects. Added before the demo so its pages can
# link it when it is on.
option(TUI_ENABLE_EFFECTS "Build the tui++effects animation extension" ON)
if(TUI_ENABLE_EFFECTS)
    add_subdirectory(tui++effects)
endif()

add_subdirectory(tui++demo)
add_subdirectory(tui++perf)
if(NOT TUI_ENABLE_VIDEO)
    # The audio app is the miniaudio-only consumer; a video build would make
    # Sound decode through FFmpeg and require its runtime DLLs.
    add_subdirectory(tui++audio)
endif()
if(TUI_ENABLE_VIDEO AND TUI_ENABLE_CAMERA AND TUI_ENABLE_AUDIO)
    add_subdirectory(tui++video)
endif()

# The voice/video call extension. It is skipped when its own dependencies
# (libopus, the miniaudio core) are unavailable; the chat CMake prints why.
option(TUI_ENABLE_CHAT "Build the tui++chat extension when its dependencies are available" ON)
if(TUI_ENABLE_CHAT AND TUI_ENABLE_AUDIO)
    add_subdirectory(tui++chat)
endif()
add_subdirectory(tui++themes)
