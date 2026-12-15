cmake_minimum_required(VERSION 3.25)

# tui++graph - the graph viewer app of the extension. It is built by
# tui++graph, which already provides the library target.
project(tui++graph-app LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/TuiCommon.cmake)

if(NOT TARGET tui++graph)
    message(FATAL_ERROR
        "tui++graph-app is part of tui++graph; configure tui++graph instead.")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/GraphApp.cpp
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME tui++graph
    RUNTIME_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:tui++graph>"
)
target_link_libraries(${PROJECT_NAME} PRIVATE tui++graph)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
