---
name: building-extra-tu
description: Compile and run a throwaway translation unit against the tui++ headers - for proving a layout, printing sizeof or a bit layout, checking a character/color conversion, or reproducing a diagnostic without a full build. Use when a proof or a quick check needs its own main(), whenever compiling a single file fails on a missing include or an unknown member, and when you need to know which compiler and include paths a file that no CMake target owns should be built with.
---

# Building an extra translation unit

## When this is the right tool

A throwaway `main()` is right for a **proof or a measurement that will not be kept**: printing what a
struct costs, showing that a UTF-8 sequence decodes as expected, reproducing a diagnostic in isolation.
The moment the check is worth keeping it stops being a scratch file and becomes a test in `tui++tests` -
see the `building-and-testing` skill's "Make tests means".

## Where the file goes

**Never in the repository.** Use the OS temp directory, e.g.
`C:/Users/Dima/AppData/Local/Temp/<topic>/proof.cpp` (MSYS path `/c/Users/Dima/AppData/Local/Temp/<topic>/`),
compile `proof.exe` beside it, and delete the directory when the check has served its purpose. A scratch
file in the tree ends up in a diff sooner or later.

## Which compiler and which flags

Take them from the build system; do not guess them.

| Source of truth | Where | Gives |
| --- | --- | --- |
| `build/compile_commands.json` | the super-build directory | the exact command line of any tui++ or test TU, with the full `-I`/`-D`/`-std` set |
| `cmake -S tui++ -B build-extra` | a standalone build of the library | a fresh database when no super-build exists |

The common case - a proof that only includes tui++ headers - is this command:

```
C:/Users/Dima/msys64/ucrt64/bin/c++.exe -std=c++26 -DUNICODE -static \
  -I tui++/Inc \
  -o /c/Users/Dima/AppData/Local/Temp/<topic>/proof.exe \
  /c/Users/Dima/AppData/Local/Temp/<topic>/proof.cpp
```

- `-I tui++/Inc` is the only include path the library's public headers need.
- `-DUNICODE` matches the library's Windows build; omit it on non-Windows.
- `-static` lets the exe run without the MSYS2 runtime on `PATH`. Without it, run it as
  `env PATH=/c/Users/Dima/msys64/ucrt64/bin:/c/Windows/System32:/c/Windows <exe>`.
- A proof that constructs a `Screen`, a `Frame` or any other object with an out-of-line definition must
  link the built library: add `-L build/tui++ -ltui++`. A proof that needs a live terminal is not a scratch
  TU - use a demo or a test instead (see `running-demos`).

`tui++` is compiled as C++26. A scratch TU compiled at an older standard will fail on the library headers
before it reaches your code; take `-std=c++26` from the database rather than guessing.

## Shape of a proof

Print the numbers, decide at the end, return a status:

```cpp
auto const is_broken = decoded.length != expected || decoded.codepoints != expected_codepoints;
std::printf("%s\n", is_broken ? "BROKEN: the decoder drops a continuation byte" : "ok: ...");
return is_broken ? 1 : 0;
```

Run it against the unfixed tree first (expect the numbers, `BROKEN` and a non-zero exit), apply the fix, run
the same recompiled file again (expect `ok` and 0), and put both outputs in the report. A proof that "fails"
as intended also exits non-zero - read the exit code together with the lines above it, or you will read a
successful proof as a broken compile.

## Traps

1. **A stale idea of the header.** The working tree may have moved under the check. Run
   `git --no-optional-locks status --short` and `git --no-pager log --oneline -3` first, and re-read the
   region whenever the compiler names something you do not recognise - do not "fix" the call to whatever
   compiled last time.
2. **Guessed includes.** A `fatal error: tui++/...: No such file or directory` is a lost round: take the
   flag set from `compile_commands.json` instead of adding one path at a time.
3. **The check outliving its welcome.** A scratch TU proves what it printed on the machine it ran on;
   nothing keeps it true. Move the assertions into `tui++tests/Src/test_*.cpp` if they should stay true.
4. **A proof nobody can re-run.** If the numbers matter to the change, the same check belongs in a test,
   because the temp directory will be gone.
