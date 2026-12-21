---
name: building-and-testing
description: Build and run the tui tree - the tui++ library, its tests and the demo/probe projects - through the shared ./build.sh super-build or a standalone CMake project. Load before reporting a change as built or tested, when running cmake/ninja, when deciding what to build after a change, and when a Windows MinGW build fails with exit code 1 and no diagnostics. A change stays uncommitted unless the user asks for a commit.
---

# Building and testing

## When to use

This skill covers the builds of this tree. For a throwaway TU see `building-extra-tu`; for translation
bundles see `authoring-translations`; for a crash see `analyzing-crash-reports`; for emission measurements
see `measuring-render-performance`.

| You are... | Use | Runs tests |
| --- | --- | --- |
| checking a code change | the project that covers it (the super-build covers all) | `tui++tests` and `tui++themes-tests` when they relink |
| producing a release build, or the user asked for a run | `./build.sh` (or `BUILD_TYPE=Release ./build.sh`) | yes, through the tests target |
| proving something that will not be kept | a throwaway TU (`building-extra-tu`) | no |

## The canonical build

From the repository root:

```sh
./build.sh                          # Release build into ./build
BUILD_TYPE=Debug ./build.sh        # build type
BUILD_DIR=build-dbg ./build.sh      # another build directory
```

`build.sh` configures the super-build from the root `CMakeLists.txt`, builds every project (the `tui++`
library, `tui++tests`, `tui++themes-tests`, and every demo/probe executable) with one compiler, one flag
set and one dependency tree, and exports `build/compile_commands.json` for clangd (see the root `.clangd`).
The shared environment lives in `cmake/TuiCommon.cmake`: C++26, `UNICODE` on Windows, and the static
MinGW runtime. Do not repeat those flags in a project's `CMakeLists.txt`.

Every project is also a self-contained CMake project that pulls in the sibling `tui++` library when it is
configured on its own:

```sh
cmake -S tui++demo -B tui++demo/build
cmake --build tui++demo/build --parallel 18
```

Use the standalone form only when the change is confined to that project; the super-build is what proves
that the library and all consumers still agree.

## Eclipse CDT

Eclipse's CMake nature configures the same root `CMakeLists.txt`, but in its own directory:
`build/<build-configuration>`, e.g. `build/cmake.run.win32.x86_64.Local` for the local Run target. CDT
defaults that configuration to Ninja and Release, so `build.sh` uses the same defaults and both compile the
same sources with the same flags. The object trees are not shared - that directory split is Eclipse's, not
CMake's - so a build in one does not reuse objects or the compilation database of the other. For a debug
build, switch the IDE configuration to Debug (its Debug launch mode) and pass `BUILD_TYPE=Debug` here.

## Parallelism

- **Use three quarters of the available cores, rounded down and at least one**, as the total
  build-thread budget. `build.sh` computes that default (24 cores -> 18 jobs); pass `JOBS=N` to
  override. A manual `cmake --build` gets the same number: `cmake --build build --parallel 18`.
- **Split that budget among simultaneous builds.** Two builds started together get half each, four a
  quarter each - not the full budget each. Oversubscribing the host makes every build slower and
  leaves the machine unresponsive while they compile.

```sh
JOBS=9 ./build.sh   # one of two builds on a 24-core host
```

## What to build after a change

| Change is in | Build |
| --- | --- |
| `tui++/Src` or `tui++/Inc` | the super-build; `tui++tests` links the library and every demo compiles against it |
| a public header | the super-build - every demo and the tests include it |
| `tui++tests/Src` | the super-build, or `cmake --build build --target tui++tests` |
| one page of `tui++demo` | `tui++demo`, standalone or through the super-build |
| the theme editor (`tui++themes`) | `tui++themes`, `tui++themes-tests`, or the super-build |
| `cmake/TuiCommon.cmake`, `CMakeLists.txt`, `build.sh` | reconfigure the super-build (`./build.sh`) |
| a translation bundle or lookup (`Messages`) | `tui++demo` (`--page text-style`) plus `tui++tests` |
| the emission/repaint path | `tui++perf` and `tui++tests` (see `measuring-render-performance`) |

The test executables are built and run by the super-build. Each regression pack runs as a POST_BUILD
step of its target (`tui++tests`, `tui++themes-tests`), so it runs only when that executable actually
relinks. A no-op build or a build that touched only a demo skips it. To run one by hand:

```sh
cmake --build build --target tui++tests_regression
cmake --build build --target tui++themes-tests_regression
# Redirect stdout for a direct run: the screen sizes itself from the console
# on stdout, and the paint suites assume the 80x24 fallback a non-console
# stdout selects. stderr keeps the suite diagnostics.
build/tui++tests/tui++tests.exe | cat           # .exe on Windows; keeps PASS lines
build/tui++themes/tests/tui++themes-tests.exe > /dev/null
```

The suites are assert-based and re-enable `NDEBUG` with `-UNDEBUG` in every configuration, so a Release
build still checks. To keep a suite out of a build loop, configure with
`-DTUI_RUN_REGRESSION_ON_BUILD=OFF` (the library's) or `-DTUI_RUN_THEMES_TESTS_ON_BUILD=OFF` (the theme
editor's) - `CMAKE_ARGS=-DTUI_RUN_REGRESSION_ON_BUILD=OFF ./build.sh` passes either to the configure.

The interactive tools are separate programs now; the component browser hosts the demos and the
font visual tests as pages:

```sh
build/tui++demo/tui++demo.exe
build/tui++demo/tui++demo.exe sixel --page sixel-font
build/tui++themes/tui++themes.exe
```

## "Make tests" means

Extend or add a test in `tui++tests/Src/test_*.cpp` - the file of the class or type under test - and wire
it into `tui++tests/Src/main.cpp` with a declaration and a call. The theme editor's tests follow the same
rule in `tui++themes/tests/Src/` and are wired into `tui++themes/tests/Src/main.cpp`. Do not leave a
scratch program in the repository and do not add a test that only `#include`s a source. A throwaway TU is
for a proof that will not be kept (`building-extra-tu`); move its assertions into a test once they should
stay true.

## Windows notes

- The tree is built with the MSYS2 UCRT64 toolchain (`C:/Users/Dima/msys64/ucrt64/bin`). `build.sh`
  uses the `cmake` and compiler on `PATH`; keep another toolchain (Git's `/mingw64/bin`) behind it.
- `tui_build_options` links the GCC runtime statically into every executable on MinGW, so the binaries
  run without the MSYS2 DLLs on `PATH`. Do not add a second `-static` in a project.
- **Exit code 1 with no compiler diagnostics is a PATH problem, not code.** `g++.exe --version` works,
  but `cc1plus` cannot load the DLLs of its own `bin` directory unless that directory is on `PATH` (a bare
  `ninja` started from outside the MSYS2 shell is the usual case). Build through `./build.sh` or put the
  toolchain's `bin` first.
- CMake reads a toolchain file only at the first configure of a build directory. After changing compiler
  settings or the environment, use a fresh build directory (or wipe the old one).
- **A running tui++ app blocks its own relink.** On Windows the linker fails with `cannot open output
  file ...: Permission denied` while `tui++demo.exe`, `tui++themes.exe` or another tui++ executable is
  still running. Stop (kill) the obstructing app (`taskkill //F //IM tui++demo.exe`) and finish the
  build - do not leave the build incomplete or ask the user to close it.

## Clangd

`build/compile_commands.json` is the compilation database for the whole tree. The root `.clangd` points
clangd at `build`, and `cmake/TuiCommon.cmake` exports the database on every configure. If the editor
shows no flags, run `./build.sh` once and check that `build/compile_commands.json` exists.

## Commits

Build, test, report, and leave the tree as it is: files changed, nothing committed. Commit only when the
user asks, then follow the personal `AGENTS.md`: an imperative subject, with a body only for what the
subject cannot carry. The uncommitted change is what the user reviews, amends or drops.
