cmake_minimum_required(VERSION 3.25)
project(tui++ VERSION 1.0 LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

find_package(Threads REQUIRED)

# VideoView decodes through the FFmpeg libraries; Sound uses that decoder in
# a video build and miniaudio's decoder in an audio-only build. The option is
# ON by default: a build without FFmpeg fails with an explicit message instead
# of silently producing a VideoView that cannot open anything.
option(TUI_ENABLE_VIDEO "Build the FFmpeg-backed VideoView" ON)

if(TUI_ENABLE_VIDEO)
    # Camera captures through FFmpeg's libavdevice. It needs the video build
    # and adds libavdevice to the FFmpeg find; the tui++video app is skipped
    # when this is OFF.
    option(TUI_ENABLE_CAMERA "Build the FFmpeg libavdevice-backed Camera" ON)

    set(TUI_FFMPEG_MODULES libavformat libavcodec libavutil libswscale libswresample)
    if(TUI_ENABLE_CAMERA)
        list(APPEND TUI_FFMPEG_MODULES libavdevice)
    endif()

    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(FFMPEG QUIET IMPORTED_TARGET ${TUI_FFMPEG_MODULES})
    endif()
    if(NOT FFMPEG_FOUND)
        find_path(FFMPEG_INCLUDE_DIR libavformat/avformat.h)
        find_library(AVFORMAT_LIBRARY avformat)
        find_library(AVCODEC_LIBRARY avcodec)
        find_library(AVUTIL_LIBRARY avutil)
        find_library(SWSCALE_LIBRARY swscale)
        find_library(SWRESAMPLE_LIBRARY swresample)
        if(TUI_ENABLE_CAMERA)
            find_library(AVDEVICE_LIBRARY avdevice)
        endif()
        if(FFMPEG_INCLUDE_DIR AND AVFORMAT_LIBRARY AND AVCODEC_LIBRARY AND AVUTIL_LIBRARY AND SWSCALE_LIBRARY AND SWRESAMPLE_LIBRARY
           AND (NOT TUI_ENABLE_CAMERA OR AVDEVICE_LIBRARY))
            set(FFMPEG_FOUND TRUE)
            set(FFMPEG_INCLUDE_DIRS "${FFMPEG_INCLUDE_DIR}")
            set(FFMPEG_LIBRARIES "${AVFORMAT_LIBRARY}" "${AVCODEC_LIBRARY}" "${AVUTIL_LIBRARY}" "${SWSCALE_LIBRARY}" "${SWRESAMPLE_LIBRARY}")
            if(TUI_ENABLE_CAMERA)
                list(APPEND FFMPEG_LIBRARIES "${AVDEVICE_LIBRARY}")
            endif()
        endif()
    endif()
    if(NOT FFMPEG_FOUND)
        message(FATAL_ERROR
            "TUI_ENABLE_VIDEO is ON but the FFmpeg development libraries were not found.\n"
            "  MSYS2:  pacman -S mingw-w64-ucrt-x86_64-ffmpeg\n"
            "  macOS:  brew install ffmpeg pkg-config\n"
            "  Debian: apt install libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev libavdevice-dev pkg-config\n"
            "Configure with -DTUI_ENABLE_VIDEO=OFF to build without VideoView; Sound then decodes WAV/MP3/FLAC through miniaudio.\n"
            "Configure with -DTUI_ENABLE_CAMERA=OFF to build without Camera and the video app.")
    endif()
endif()

# AudioPlayer and Microphone do device I/O through miniaudio; in a build
# without FFmpeg, Sound also decodes WAV/MP3/FLAC through it. The option is ON
# by default: a build without the library fails with an explicit message
# instead of silently producing audio types that cannot open a device.
#
# A consumer that pins its own miniaudio (pda builds the library with clang-cl)
# may define a `miniaudio` target before adding tui++. That target is linked as
# is and the pkg-config/find search is skipped, so a system package cannot
# replace the pinned one.
option(TUI_ENABLE_AUDIO "Build the miniaudio-backed playback, capture and WAV/MP3/FLAC decoding" ON)

if(TUI_ENABLE_AUDIO)
    if(NOT TARGET miniaudio)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(MINIAUDIO QUIET IMPORTED_TARGET miniaudio)
        endif()
        if(NOT MINIAUDIO_FOUND)
            find_path(MINIAUDIO_INCLUDE_DIR NAMES miniaudio/miniaudio.h)
            find_library(MINIAUDIO_LIBRARY NAMES miniaudio)
            if(MINIAUDIO_INCLUDE_DIR AND MINIAUDIO_LIBRARY)
                set(MINIAUDIO_FOUND TRUE)
                set(MINIAUDIO_INCLUDE_DIRS "${MINIAUDIO_INCLUDE_DIR}")
                set(MINIAUDIO_LIBRARIES "${MINIAUDIO_LIBRARY}")
            endif()
        endif()
        if(NOT MINIAUDIO_FOUND)
            message(FATAL_ERROR
                "TUI_ENABLE_AUDIO is ON but miniaudio was not found.\n"
                "  MSYS2:  pacman -S mingw-w64-ucrt-x86_64-miniaudio\n"
                "  macOS:  brew install miniaudio pkg-config\n"
                "  Debian: apt install libminiaudio-dev pkg-config\n"
                "Define a miniaudio target before adding tui++ to link a pinned build.\n"
                "Configure with -DTUI_ENABLE_AUDIO=OFF to build without AudioPlayer, Microphone and the miniaudio decoder.")
        endif()
    endif()
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*/*.cpp"
)

file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Inc/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/Inc/*/*.h"
)

add_library(${PROJECT_NAME} ${SOURCES} ${HEADERS})

# SixelFont.cpp embeds the font with #embed: recompile it when the asset
# changes, whether or not the compiler records the embedded file itself.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Src/terminal/sixel/SixelFont.cpp"
    PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts/DejaVuSansMono.ttf")
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Inc)
target_link_libraries(${PROJECT_NAME}
    PUBLIC
        tui_build_options
    PRIVATE
        Threads::Threads
)

if(TUI_ENABLE_VIDEO)
    # PUBLIC: a consumer's demo or test may need to know whether the build
    # carries the FFmpeg-backed types (see VideoView.h and Sound.h).
    target_compile_definitions(${PROJECT_NAME} PUBLIC TUI_ENABLE_VIDEO=1)
    if(TUI_ENABLE_CAMERA)
        # PUBLIC for the same reason: Camera::is_available() reflects it.
        target_compile_definitions(${PROJECT_NAME} PUBLIC TUI_ENABLE_CAMERA=1)
    endif()
    if(TARGET PkgConfig::FFMPEG)
        target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::FFMPEG)
    else()
        target_include_directories(${PROJECT_NAME} PRIVATE ${FFMPEG_INCLUDE_DIRS})
        target_link_libraries(${PROJECT_NAME} PRIVATE ${FFMPEG_LIBRARIES})
    endif()
endif()

if(TUI_ENABLE_AUDIO)
    # PUBLIC for the same reason as TUI_ENABLE_VIDEO.
    target_compile_definitions(${PROJECT_NAME} PUBLIC TUI_ENABLE_AUDIO=1)
    if(TARGET miniaudio)
        target_link_libraries(${PROJECT_NAME} PRIVATE miniaudio)
    elseif(TARGET PkgConfig::MINIAUDIO)
        target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::MINIAUDIO)
    else()
        target_include_directories(${PROJECT_NAME} PRIVATE ${MINIAUDIO_INCLUDE_DIRS})
        target_link_libraries(${PROJECT_NAME} PRIVATE ${MINIAUDIO_LIBRARIES})
    endif()
endif()

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
# PaintSnapshot is a headless test/diagnostic utility, not part of the
# installed surface.
list(FILTER HEADERS EXCLUDE REGEX "/util/PaintSnapshot\\.h$")
install(TARGETS ${PROJECT_NAME} DESTINATION lib)
install(FILES ${HEADERS} DESTINATION include/${PROJECT_NAME})
