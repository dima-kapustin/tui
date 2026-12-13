cmake_minimum_required(VERSION 3.25)

# tui++audio - record a short clip from the microphone, play it back, or open
# an audio file. This is the audio-only consumer of the library: a standalone
# configure defaults TUI_ENABLE_VIDEO to OFF, so Sound decodes through miniaudio
# and the executable needs no FFmpeg.
#
#     tui++audio [text|sixel] [--theme FILE] [--log-events] [FILE]
project(tui++audio LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists.
    set(TUI_ENABLE_VIDEO OFF CACHE BOOL "Build the FFmpeg-backed VideoView")
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

# The app is deliberately audio-only: with FFmpeg linked into the library,
# Sound would decode through it and the executable would need the FFmpeg
# runtime. Skip the target in a video build instead.
if(TUI_ENABLE_VIDEO OR NOT TUI_ENABLE_AUDIO)
    message(STATUS "tui++audio: skipped (audio-only app; configure with -DTUI_ENABLE_VIDEO=OFF and TUI_ENABLE_AUDIO=ON)")
    return()
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/AudioApp.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
