cmake_minimum_required(VERSION 3.25)
project(tui LANGUAGES CXX)

# The shared environment (C++26, UNICODE, static MinGW runtime, compile
# commands) lives in one module used by the super-build and by every project
# configured on its own.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/TuiCommon.cmake)

add_subdirectory(tui++)
add_subdirectory(tui++tests)
add_subdirectory(tui++MenuBarDemo)
add_subdirectory(tui++SymbolTest)
add_subdirectory(tui++WidgetDemo)
add_subdirectory(tui++PerfProbe)
add_subdirectory(tui++ScrollPaneDemo)
add_subdirectory(tui++TreeDemo)
add_subdirectory(tui++TableDemo)
add_subdirectory(tui++TextAreaDemo)
add_subdirectory(tui++ButtonDemo)
add_subdirectory(tui++ListDemo)
add_subdirectory(tui++MarkdownDemo)
add_subdirectory(tui++FileChooserDemo)
add_subdirectory(tui++StatusBarDemo)
add_subdirectory(tui++SixelFontDemo)
add_subdirectory(tui++BackgroundDemo)
add_subdirectory(tui++ImageViewDemo)
add_subdirectory(tui++VideoDemo)
add_subdirectory(tui++ThemeEditor)
