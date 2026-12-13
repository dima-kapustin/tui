cmake_minimum_required(VERSION 3.25)

# tui++themes - a WYSIWYG editor for the text and sixel theme files.
#
# The theme file's block/property tree is the Object column, the middle column
# edits values and the third column paints a live component sample. An edit
# refreshes the sample column from the edited document; Theme > Apply Edited
# Theme installs that document as the editor's own theme.
#
#     tui++themes                   text screen, light theme
#     tui++themes sixel             sixel screen, light theme
#     tui++themes text dark         a named theme file
#
# The project is also part of the tui super-build (see the root
# CMakeLists.txt).
project(tui++themes LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    # Standalone configuration: build the tui++ library from the sibling
    # directory. In the tui super-build the target already exists and this
    # block is skipped.
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/ThemeEditor.cpp
    src/ThemeEditors.cpp
    src/ThemePreviews.cpp
    src/ThemeTreeModel.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)

# The model tests compile the tree model and the row actions without the UI.
add_subdirectory(tests)
