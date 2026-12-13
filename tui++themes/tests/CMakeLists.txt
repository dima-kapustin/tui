cmake_minimum_required(VERSION 3.25)

# tui++themes-tests - the editor's model and paint tests.
#
# The tree model is checked without a screen: a document loaded from text, the
# view nodes the model builds, and the actions a hovered row offers. The paint
# and row-action tests build the editor's real components on a text screen.
project(tui++themes-tests LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists.
    add_subdirectory(../../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

file(GLOB SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.cpp"
)

add_executable(${PROJECT_NAME}
    ${SOURCES}
    ../src/ThemeEditor.cpp
    ../src/ThemeEditors.cpp
    ../src/ThemePreviews.cpp
    ../src/ThemeTreeModel.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE ../src)

target_link_libraries(${PROJECT_NAME} PRIVATE tui++)

# The suites assert() their way through; Release builds define NDEBUG, which
# would compile the assertions out. Re-enable them in every configuration.
if(MSVC)
  target_compile_options(${PROJECT_NAME} PRIVATE /UNDEBUG)
else()
  target_compile_options(${PROJECT_NAME} PRIVATE -UNDEBUG)
endif()

# Run the pack when the executable is relinked, so a regression fails the build
# where it was introduced. A no-op build skips the suite.
option(TUI_RUN_THEMES_TESTS_ON_BUILD "Run the editor model tests when their executable is rebuilt" ON)

if(TUI_RUN_THEMES_TESTS_ON_BUILD)
  add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
      COMMAND $<TARGET_FILE:${PROJECT_NAME}>
      COMMENT "Running the ${PROJECT_NAME} regression tests"
      VERBATIM)

  add_custom_target(${PROJECT_NAME}_regression
      COMMAND $<TARGET_FILE:${PROJECT_NAME}>
      COMMENT "Running the ${PROJECT_NAME} regression tests"
      VERBATIM)
  add_dependencies(${PROJECT_NAME}_regression ${PROJECT_NAME})
endif()

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} DESTINATION bin)
