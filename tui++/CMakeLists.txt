cmake_minimum_required(VERSION 3.25)
project(tui++ VERSION 1.0 LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

find_package(Threads REQUIRED)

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

#install ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
install(TARGETS ${PROJECT_NAME} DESTINATION lib)
install(FILES ${HEADERS} DESTINATION include/${PROJECT_NAME})
