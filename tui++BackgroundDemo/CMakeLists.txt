cmake_minimum_required(VERSION 3.25)

# BackgroundDemo - a component face painted with an image, behind ordinary
# widgets, on either terminal backend.
#
#     BackgroundDemo            text screen (cell-based escape sequences)
#     BackgroundDemo text       same as the default
#     BackgroundDemo sixel      sixel screen (pixel-based graphics)
#     BackgroundDemo [text|sixel] path.png
#
# `f` cycles FILL/FIT/STRETCH; `q`, Ctrl+Q and Escape quit.
project(BackgroundDemo LANGUAGES CXX)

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

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
