cmake_minimum_required(VERSION 3.25)

# tui++video - record the camera plus the microphone to a short Matroska file,
# then play it back through VideoView. It is the video counterpart of
# tui++audio and needs the FFmpeg-backed Camera and the miniaudio microphone.
#
#     tui++video [text|sixel] [--theme FILE] [--log-events] [--camera SPEC] [FILE]
project(tui++video LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists.
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

if(NOT TUI_ENABLE_VIDEO OR NOT TUI_ENABLE_CAMERA OR NOT TUI_ENABLE_AUDIO)
    message(STATUS "tui++video: skipped (needs TUI_ENABLE_VIDEO, TUI_ENABLE_CAMERA and TUI_ENABLE_AUDIO)")
    return()
endif()

# The recorder encodes video and audio through FFmpeg; Camera hides
# libavdevice in the library, so the app needs the other libraries only.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(TUI_VIDEO_FFMPEG QUIET IMPORTED_TARGET
        libavformat libavcodec libavutil libswscale libswresample)
endif()
if(NOT TUI_VIDEO_FFMPEG_FOUND)
    find_path(TUI_VIDEO_FFMPEG_INCLUDE_DIR libavformat/avformat.h)
    find_library(TUI_VIDEO_AVFORMAT_LIBRARY avformat)
    find_library(TUI_VIDEO_AVCODEC_LIBRARY avcodec)
    find_library(TUI_VIDEO_AVUTIL_LIBRARY avutil)
    find_library(TUI_VIDEO_SWSCALE_LIBRARY swscale)
    find_library(TUI_VIDEO_SWRESAMPLE_LIBRARY swresample)
    if(TUI_VIDEO_FFMPEG_INCLUDE_DIR AND TUI_VIDEO_AVFORMAT_LIBRARY AND TUI_VIDEO_AVCODEC_LIBRARY
       AND TUI_VIDEO_AVUTIL_LIBRARY AND TUI_VIDEO_SWSCALE_LIBRARY AND TUI_VIDEO_SWRESAMPLE_LIBRARY)
        set(TUI_VIDEO_FFMPEG_FOUND TRUE)
        set(TUI_VIDEO_FFMPEG_INCLUDE_DIRS "${TUI_VIDEO_FFMPEG_INCLUDE_DIR}")
        set(TUI_VIDEO_FFMPEG_LIBRARIES
            "${TUI_VIDEO_AVFORMAT_LIBRARY}"
            "${TUI_VIDEO_AVCODEC_LIBRARY}"
            "${TUI_VIDEO_AVUTIL_LIBRARY}"
            "${TUI_VIDEO_SWSCALE_LIBRARY}"
            "${TUI_VIDEO_SWRESAMPLE_LIBRARY}")
    endif()
endif()
if(NOT TUI_VIDEO_FFMPEG_FOUND)
    message(FATAL_ERROR
        "tui++video needs the FFmpeg encoder libraries.\n"
        "  MSYS2:  pacman -S mingw-w64-ucrt-x86_64-ffmpeg\n"
        "  macOS:  brew install ffmpeg pkg-config\n"
        "  Debian: apt install libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev pkg-config")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/VideoApp.cpp
    src/CameraRecorder.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)
if(TARGET PkgConfig::TUI_VIDEO_FFMPEG)
    target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::TUI_VIDEO_FFMPEG)
else()
    target_include_directories(${PROJECT_NAME} PRIVATE ${TUI_VIDEO_FFMPEG_INCLUDE_DIRS})
    target_link_libraries(${PROJECT_NAME} PRIVATE ${TUI_VIDEO_FFMPEG_LIBRARIES})
endif()

# The FFmpeg DLLs need their own support DLLs, and Windows resolves the whole
# tree before main() runs. Copy that closure beside the exe, the way the demo
# does.
option(TUI_COPY_VIDEO_RUNTIME "Copy the FFmpeg runtime DLLs next to tui++video on Windows" ON)

if(WIN32 AND TUI_COPY_VIDEO_RUNTIME)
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
        COMMENT "Copying the FFmpeg runtime DLLs next to tui++video"
        VERBATIM)
endif()

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
