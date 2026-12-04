cmake_minimum_required(VERSION 3.25)

# TextAreaDemo - the JTextArea-style editor demo of tui++ (text or sixel
# backend; the Look and Feel menu switches between them live).
#
#     TextAreaDemo [text|sixel]             open an in-memory demo document
#     TextAreaDemo [text|sixel] <file>      open a (huge) file read+editable in RAM
#     TextAreaDemo [text|sixel] --log-events [...] with the event/resize/graphics log on
#
# The window hosts one ScrollPane whose viewport shows a TextArea bound to a
# TextBuffer (memory-mapped, lazily indexed). This is the test bed for viewing
# and editing very large files with bounded memory:
#
#   - arrows/Home/End/Ctrl+Home/Ctrl+End/PageUp/PageDown move the caret
#   - typing edits; the buffer is memory-mapped, only edited pages are copied
#   - F3 opens the search line, typing + Enter jumps to the next match
#     (F3 again repeats the last search), F4 toggles regexp search
#   - Edit > Show Invisibles (F5) toggles visible whitespace (space dots,
#     tab arrows, pilcrows at line ends)
#   - the wheel and the scroll bar move through the file
#
# Self-contained CMake project (see MenuBarDemo). Quit with Ctrl+C.
project(TextAreaDemo LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/TuiCommon.cmake)

if(NOT TARGET tui++)
    add_subdirectory(../tui++ "${CMAKE_CURRENT_BINARY_DIR}/tui++")
endif()

add_executable(${PROJECT_NAME}
    src/main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    tui++
)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
