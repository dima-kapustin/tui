cmake_minimum_required(VERSION 3.25)
project(tui LANGUAGES CXX)

# The shared environment (C++26, UNICODE, static MinGW runtime, compile
# commands) lives in one module used by the super-build and by every project
# configured on its own.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/TuiCommon.cmake)

add_subdirectory(tui++)
add_subdirectory(tui++tests)
add_subdirectory(tui++demo)
add_subdirectory(tui++PerfProbe)
if(NOT TUI_ENABLE_VIDEO)
    # The audio app is the miniaudio-only consumer; a video build would make
    # Sound decode through FFmpeg and require its runtime DLLs.
    add_subdirectory(tui++audio)
endif()
if(TUI_ENABLE_VIDEO AND TUI_ENABLE_CAMERA AND TUI_ENABLE_AUDIO)
    add_subdirectory(tui++video)
endif()
add_subdirectory(tui++themes)
