cmake_minimum_required(VERSION 3.25)

# tui++voice - the first call app of the extension. It is built by tui++chat,
# which already provides the library target and its dependencies.
project(tui++voice LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/TuiCommon.cmake)

if(NOT TARGET tui++chat)
    message(FATAL_ERROR
        "tui++voice is part of tui++chat; configure tui++chat instead.")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/VoiceApp.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE tui++chat)

# The libopus and FFmpeg DLLs load their support DLLs by name, and Windows
# resolves the whole tree before main() runs. Copy that closure beside the exe
# the way tui++demo does.
option(TUI_COPY_VOICE_RUNTIME "Copy the voice app runtime DLLs next to tui++voice on Windows" ON)

if(WIN32 AND TUI_COPY_VOICE_RUNTIME)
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
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/CopyRuntimeDependencies.cmake"
        COMMENT "Copying the voice app runtime DLLs next to ${PROJECT_NAME}"
        VERBATIM)
endif()

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
