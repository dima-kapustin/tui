cmake_minimum_required(VERSION 3.25)

# MicLevelDemo - the microphone level in a LevelBar, with a gain fader.
#
#     MicLevelDemo [text|sixel] [--vertical]
#
# `v` switches the bar and the fader between horizontal and vertical, the
# fader sets the microphone gain, and `q`, Ctrl+Q or Escape quit.
project(MicLevelDemo LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists.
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
