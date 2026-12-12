cmake_minimum_required(VERSION 3.25)

# VideoDemo - plays a video file into an ImageView, decoded through FFmpeg;
# its audio track plays through AudioPlayer when the build has audio support.
#
#     VideoDemo [text|sixel] [--loop] file.mp4
#
# Space pauses, Left/Right seek 5 seconds, Up/Down pan, +/- zoom, 0 fits,
# `l` toggles looping, and `q`, Ctrl+Q or Escape quit.
project(VideoDemo LANGUAGES CXX)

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

# The FFmpeg DLLs need their own codec/support DLLs, and Windows resolves the
# whole tree before main() runs. Copy that closure beside the exe so a build
# tree started from Explorer works without the UCRT64 bin on PATH. The copy
# is a development convenience; distribute the FFmpeg DLLs with the exe.
option(TUI_COPY_VIDEO_RUNTIME "Copy the FFmpeg runtime DLLs next to VideoDemo on Windows" ON)

if(WIN32 AND TUI_ENABLE_VIDEO AND TUI_COPY_VIDEO_RUNTIME)
    get_filename_component(TUI_TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(TUI_RUNTIME_SEARCH_DIRS "${TUI_TOOLCHAIN_BIN}")

    # The MSYS2 FFmpeg DLLs import zlib as libz-1.dll, while the UCRT64 zlib
    # package ships zlib1.dll; the compatibility name usually comes from
    # another UCRT64 distribution on PATH. Add its directory to the copy
    # search when it is found.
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
            -P "${CMAKE_CURRENT_SOURCE_DIR}/CopyRuntimeDependencies.cmake"
        COMMENT "Copying the FFmpeg runtime DLLs next to VideoDemo"
        VERBATIM)
endif()

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
