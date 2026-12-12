cmake_minimum_required(VERSION 3.25)

# PerfProbe - measures the text screen's emission path.
#
# Replaces stdout with a counting sink and replays menu-bar-style
# scenarios (full refresh, region repaints, popup open/close, multi-region
# passes) reporting, per scenario, the bytes emitted, the flush count and
# the CPU time. Used to evaluate emission-strategy proposals (shadow-diffed
# rows, single flush per pass) with measured numbers.
#
# Self-contained like the demo browser: standalone or via the tui super-build.
project(PerfProbe LANGUAGES CXX)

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

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
