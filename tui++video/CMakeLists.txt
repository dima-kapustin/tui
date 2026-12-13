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

# The camera and the recorder hide FFmpeg in the library; the app links tui++
# alone and gets the FFmpeg binaries through it.
add_executable(${PROJECT_NAME}
    src/main.cpp
    src/VideoApp.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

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
