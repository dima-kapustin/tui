#!/usr/bin/env bash
#
# Configure and build the whole tui tree with one shared environment.
#
# Every project (the tui++ library, the tests and the demos) is configured
# from the repository root, so they all use the same compiler, flags and
# dependency binaries. The build exports compile_commands.json, which is what
# clangd reads (see .clangd).
#
# The defaults match Eclipse CDT's CMake nature (Ninja, Release), so an IDE
# build and this script compile the same sources with the same flags; only the
# build directory differs (CDT appends its build-configuration name to build/).
#
#   ./build.sh                    Release build of everything into ./build
#   BUILD_TYPE=Debug ./build.sh   choose a CMake build type
#   BUILD_DIR=build-dbg ./build.sh
#   JOBS=8 ./build.sh             override the number of parallel jobs (default
#                                 is three quarters of the available cores)
#   CMAKE_ARGS="-DCMAKE_CXX_COMPILER=clang++" ./build.sh   choose a compiler
#   BUILD_DIR=build-audio CMAKE_ARGS="-DTUI_ENABLE_VIDEO=OFF" ./build.sh
#                                 audio-only build (miniaudio; builds tui++audio)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
# Leave a quarter of the cores for the editor, tests and the OS: a compile can
# use over a gigabyte, so saturating every core makes the build swap.
CORES="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"
CORES="${CORES:-4}"
JOBS="${JOBS:-$((CORES * 3 / 4))}"
if [[ "$JOBS" -lt 1 ]]; then
    JOBS=1
fi

cmake_args=(-S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE")
if [[ -n "${CMAKE_ARGS:-}" ]]; then
    # Intentionally word-split so CMAKE_ARGS="-DFOO=ON -DBAR=OFF" works.
    cmake_args+=(${CMAKE_ARGS})
fi

cmake "${cmake_args[@]}"
cmake --build "$BUILD_DIR" --parallel "$JOBS"
