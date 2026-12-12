---
name: analyzing-crash-reports
description: Analyze the crash report the tui++ diagnostics print to stderr - the "[tui++ fatal]" block with the exception or signal, the event and component that were live, and raw backtrace addresses - and turn every address into a function and a source file. Use whenever a demo, probe or test process died, a crash line or backtrace arrived, a fault has to be reproduced, or the terminal was left in a broken state after an abnormal exit.
---

# Analyzing a crash report

The terminals install the process-wide handlers in `tui++/Src/util/diagnostics.cpp`, so an uncaught
exception, a fatal signal or a Windows hardware fault prints a report before the process dies:

| Report | Written by | What it carries |
| --- | --- | --- |
| uncaught exception | `on_terminate` | `what()`, then a backtrace |
| signal | `log_fatal_signal` | signal name and number, then a backtrace |
| Windows exception | `unhandled_exception_filter` | exception code, faulting address, then a backtrace |
| dispatch context | `log_uncaught_in_dispatch` (`Screen.cpp`) | the event, its source component, the mouse position, the focus owner |

All of it goes to **stderr**, not to a file. When the process was started by a test script or a build, the
report precedes the failing command's usual output; when it was started from an editor terminal, stderr is
in that terminal's scrollback.

## 1. Capture the report

Redirect stderr when the run is not interactive, so the report survives the process:

```sh
build/tui++tests/tui++tests.exe 2> crash.log
build/tui++PerfProbe/PerfProbe.exe 2> perf.log
```

The suite already runs with unbuffered stdout/stderr (`tui++tests/Src/main.cpp`), so the line that failed
an `assert` is not lost either.

A report looks like:

```
[tui++ fatal] uncaught exception: std::terminate called
  what(): bad_weak_ptr
  backtrace:
    #0 0x00007ff6...
    #1 0x00007ff6...
```

```
[tui++ fatal] unhandled exception 0xC0000005 at 0x00007ff6...
  backtrace:
    ...
```

The dispatch block, when present, names what was being dispatched:

```
[tui++ fatal] uncaught exception while dispatching:
  event: MouseMoveEvent  source=Panel[id=3]  at (40,12)
  focus owner: TextField[id=7]
  (the exception follows below)
```

## 2. Symbolize the addresses

The backtrace is raw return addresses because nothing in the logging path allocates. Use the **exe of
that build** and its `addr2line` (the ucrt64 toolchain carries one):

```sh
addr2line -e build/tui++tests/tui++tests.exe -f -C 0x00007ff6...
```

- `-f` prints the function name, `-C` demangles it.
- A frame may resolve to a line inside an inlined or cloned function (`.isra.*`, `.constprop.*`); that is
  the same written function, optimized.
- PIE/ASLR does not change the addresses printed by the backtrace: they are the runtime addresses of this
  process, and `addr2line` needs the same image. If the report came from another build, only the
  module-relative offset would survive - rebuild that source revision before believing any name.
- `objdump -d` around the resolved function shows the instruction at the fault when a frame is ambiguous.

The faulting frame is where the delete or write landed, not where the bug is: read on through the
backtrace for the frame that owns the object being destroyed or written to. A `std::bad_weak_ptr` or a
use-after-free usually shows the `shared_ptr`/`weak_ptr` call site first and the real owner a frame or two
higher.

## 3. Reproduce it

1. Build Debug (`BUILD_TYPE=Debug ./build.sh`) so the frames and locals are readable.
2. Run the smallest target that reaches the fault: a single test by running the tests executable, the demo
   with the same arguments and terminal size, or `tui++PerfProbe` for an emission-path fault.
3. If the fault needs a terminal event, drive the same interaction by hand (see `running-demos`); if it
   needs a size, set the terminal to that size before starting.
4. Under a debugger, when one is installed. MSYS2's `mingw-w64-ucrt-x86_64-gdb` package puts `gdb.exe`
   on the toolchain's `bin`; the report and `addr2line` above already work without it.

```sh
gdb --args build/tui++tests/tui++tests.exe
run
bt
frame <n>
info locals
```

On Windows, gdb reports a hardware fault as `SIGSEGV` and stops in the faulting thread; `bt` and
`info registers` are the same. `handle SIGINT nostop noprint pass` keeps Ctrl+C behaviour out of the way
when the program installs its own handlers.

## 4. Terminal left in a broken state

The terminal's crash routine restores the console (alternate screen, cursor, wrap, `termios`/console modes)
before the process dies. Ctrl+C in a sixel demo exercises that path:

```sh
build/tui++demo/tui++demo.exe sixel --page sixel-font
```

Press Ctrl+C after the first frame and check that the cursor, colors, wrap and the alternate screen come
back.

If a process was killed from outside (Task Manager, `kill -9`), the handler never ran. Restore the shell
with `reset` or `stty sane`; on Windows open a fresh terminal tab. A crash that prints no report at all
means the process was terminated externally or the fault happened before the terminal installed the
handlers (very early startup).

## Pitfalls

- **A plausible backtrace from the wrong exe is the classic mistake.** Symbolize with the executable in
  the build directory that produced the report, not a `Release` copy from another tree.
- **The report is on stderr.** A pipeline that redirects only stdout loses it; a build log that captures
  only stdout shows "exit code 1" with no report.
- **`assert` output is not a crash report.** An assertion prints `file:line: assertion failed` and aborts;
  read that line first, then the SIGABRT report the fatal-signal handler adds after it.
- **The dispatch context names the live objects, not the owner of the bug.** Its source component is the
  widget whose handler ran; the invalidated object is often a model, a popup or a callback that outlived
  its owner.
- **A crash in a demo may be the demo's bug.** Reproduce with a minimal component tree or with the
  covering test in `tui++tests/Src/test_*.cpp` before changing the library.
