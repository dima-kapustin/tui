cmake_minimum_required(VERSION 3.25)

# tui++chat - the voice/video call extension. It is a project of its own that
# depends on tui++; the core library never includes a tui++/chat/ header and
# never links libopus.
#
#     cmake -S tui++chat -B build-chat -G Ninja
#     cmake --build build-chat --parallel 16
project(tui++chat LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. Voice needs no FFmpeg, so the default is an audio-only core;
    # pass -DTUI_ENABLE_VIDEO=ON for the video-chat phase.
    set(TUI_ENABLE_VIDEO OFF CACHE BOOL "Build the FFmpeg-backed VideoView")
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

if(NOT TUI_ENABLE_AUDIO)
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        message(FATAL_ERROR
            "tui++chat needs the miniaudio-backed core (TUI_ENABLE_AUDIO=ON): "
            "VoiceSession composes AudioDuplex.\n"
            "Configure the sibling tui++ with -DTUI_ENABLE_AUDIO=ON.")
    endif()
    message(STATUS "tui++chat: skipped (TUI_ENABLE_AUDIO is OFF)")
    return()
endif()

# libopus is required: every testable behaviour of this extension is
# Opus-backed and there is no fallback codec. A missing package fails with the
# install command instead of building a seam that returns 0.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(OPUS QUIET IMPORTED_TARGET opus)
endif()
if(NOT OPUS_FOUND)
    find_path(OPUS_INCLUDE_DIR NAMES opus.h PATH_SUFFIXES opus)
    find_library(OPUS_LIBRARY NAMES opus)
    if(OPUS_INCLUDE_DIR AND OPUS_LIBRARY)
        set(OPUS_FOUND TRUE)
    endif()
endif()
if(NOT OPUS_FOUND)
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        message(FATAL_ERROR
            "tui++chat needs libopus, and it was not found.\n"
            "  MSYS2:  pacman -S mingw-w64-ucrt-x86_64-opus\n"
            "  macOS:  brew install opus pkg-config\n"
            "  Debian: apt install libopus-dev pkg-config")
    endif()
    message(STATUS "tui++chat: skipped (libopus not found)")
    return()
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
)
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Inc/*.h"
)

add_library(${PROJECT_NAME} ${SOURCES} ${HEADERS})
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Inc)
target_link_libraries(${PROJECT_NAME} PUBLIC tui++)
if(TARGET PkgConfig::OPUS)
    target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::OPUS)
else()
    target_include_directories(${PROJECT_NAME} PRIVATE ${OPUS_INCLUDE_DIR})
    target_link_libraries(${PROJECT_NAME} PRIVATE ${OPUS_LIBRARY})
endif()

# UdpSocket uses Winsock directly; the core stays free of sockets.
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32)
endif()

add_subdirectory(tests)
add_subdirectory(apps/tui++voice)
