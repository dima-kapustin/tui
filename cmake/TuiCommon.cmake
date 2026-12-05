# Shared build environment for every project in the tui tree.
#
# Every CMakeLists.txt includes this module, so the super-build and any
# standalone configuration (cmake -S tui++MenuBarDemo -B ...) use exactly the
# same language level, platform definitions and link options.

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Eclipse CDT's CMake nature and build.sh both configure Release. Give a plain
# cmake invocation the same default so every entry point produces one flag set.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Export compile_commands.json from every build tree. clangd picks it up
# through the .clangd file at the repository root (or its own search when a
# project is configured standalone).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Options that must be attached to every target without repeating them in
# each project. It is created once and inherited by the whole tree.
if(NOT TARGET tui_build_options)
    add_library(tui_build_options INTERFACE)

    if(WIN32)
        # The tui++ sources use the wide-character Win32 APIs.
        target_compile_definitions(tui_build_options INTERFACE UNICODE)
    endif()

    if(MINGW)
        # Link the GCC runtime statically into every executable that uses the
        # library. A Windows shell's PATH may put another MinGW toolchain first
        # (Git's /mingw64/bin is the common one), and Windows resolves
        # libstdc++-6.dll, libgcc_s_seh-1.dll and libwinpthread-1.dll by name
        # from the PATH -- so a binary built with one toolchain loads the
        # other's C++ runtime and two incompatible implementations of
        # iostreams, exceptions and allocation meet in one process. The release
        # test run used to die in the first std::ofstream it constructed for
        # exactly this reason. A static runtime makes a binary self-contained
        # whatever the PATH holds.
        target_link_options(tui_build_options INTERFACE -static)
    endif()
endif()
