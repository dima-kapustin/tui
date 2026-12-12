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
add_subdirectory(tui++AudioProbe)
add_subdirectory(tui++themes)
