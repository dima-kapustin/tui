cmake_minimum_required(VERSION 3.25)

# tui++effects-tests - the extension's automated regression pack.
project(tui++effects-tests LANGUAGES CXX)

if(NOT TARGET tui++effects)
    message(FATAL_ERROR
        "tui++effects-tests is part of tui++effects; configure tui++effects instead.")
endif()

file(GLOB SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
)

add_executable(${PROJECT_NAME} ${SOURCES})
target_link_libraries(${PROJECT_NAME} PRIVATE tui++effects)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /UNDEBUG)
else()
    target_compile_options(${PROJECT_NAME} PRIVATE -UNDEBUG)
endif()

option(TUI_RUN_EFFECTS_TESTS_ON_BUILD "Run the tui++effects regression tests when the tests executable is rebuilt" ON)

if(TUI_RUN_EFFECTS_TESTS_ON_BUILD)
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

install(TARGETS ${PROJECT_NAME} DESTINATION bin)
