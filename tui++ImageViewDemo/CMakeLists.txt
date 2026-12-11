cmake_minimum_required(VERSION 3.25)

# ImageViewDemo - one image in an ImageView on either terminal backend.
#
#     ImageViewDemo                 a synthesized test image, text screen
#     ImageViewDemo text            same as the default
#     ImageViewDemo sixel           sixel screen (pixel-based graphics)
#     ImageViewDemo [text|sixel] path.png
#
# Arrows pan, `+`/`-` zoom, `0`/Home fit, `q` quits (Ctrl+Q and Escape too).
project(ImageViewDemo LANGUAGES CXX)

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
