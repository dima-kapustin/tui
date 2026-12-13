cmake_minimum_required(VERSION 3.25)

# tui++chat-tests - the extension's automated regression pack. It is built and
# run by the tui++chat project, not configured on its own: every suite is
# device- and network-free.
project(tui++chat-tests LANGUAGES CXX)

if(NOT TARGET tui++chat)
    message(FATAL_ERROR
        "tui++chat-tests is part of tui++chat; configure tui++chat instead.")
endif()

file(GLOB SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
)

add_executable(${PROJECT_NAME} ${SOURCES})
target_link_libraries(${PROJECT_NAME} PRIVATE tui++chat)

# The libopus import library loads libopus-0.dll by name, and Windows resolves
# the import tree before main() runs. Copy that closure beside the exe the way
# tui++demo does, so a build tree started from Explorer works without the
# UCRT64 bin on PATH.
option(TUI_COPY_CHAT_RUNTIME "Copy the libopus runtime DLLs next to tui++chat-tests on Windows" ON)

if(WIN32 AND TUI_COPY_CHAT_RUNTIME)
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
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/CopyRuntimeDependencies.cmake"
        COMMENT "Copying the libopus runtime DLLs next to ${PROJECT_NAME}"
        VERBATIM)
endif()

# Release builds define NDEBUG, which would compile the assertions out and make
# the pack pass vacuously; re-enable them like the core tests do.
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /UNDEBUG)
else()
    target_compile_options(${PROJECT_NAME} PRIVATE -UNDEBUG)
endif()

# Run the pack whenever the executable relinks, so a regression fails the build
# where it was introduced instead of waiting for a manual run.
option(TUI_RUN_CHAT_TESTS_ON_BUILD "Run the tui++chat regression tests when the tests executable is rebuilt" ON)

if(TUI_RUN_CHAT_TESTS_ON_BUILD)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND $<TARGET_FILE:${PROJECT_NAME}>
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Running the ${PROJECT_NAME} regression tests"
        VERBATIM)

    add_custom_target(${PROJECT_NAME}_regression
        COMMAND $<TARGET_FILE:${PROJECT_NAME}>
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Running the ${PROJECT_NAME} regression tests"
        VERBATIM)
    add_dependencies(${PROJECT_NAME}_regression ${PROJECT_NAME})
endif()
