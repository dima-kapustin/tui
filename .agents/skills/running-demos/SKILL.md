---
name: running-demos
description: Run the tui++ demo and probe executables - MenuBarDemo, WidgetDemo, ScrollPaneDemo, TextAreaDemo, PerfProbe and the interactive font tools - on the text or sixel backend, with the event log on, in a terminal that supports the backend. Use when a visual or interactive change has to be checked, when a demo needs its arguments, when sixel output looks wrong, or when the terminal must be restored after an abnormal exit.
---

# Running the demos

The demos are the interactive proof of a change; the tests cover the models and the screen buffer, but a
layout, a repaint or a translated label is checked here. Build first (`building-and-testing`), then run
from the repository root.

## The commands

Paths are for the Windows `.exe`; drop the suffix on other hosts.

| Program | Command | What it shows |
| --- | --- | --- |
| MenuBarDemo | `build/tui++MenuBarDemo/MenuBarDemo.exe [--log-events] [text\|sixel]` | a frame with a File/Edit menu bar over a content panel |
| WidgetDemo | `build/tui++WidgetDemo/WidgetDemo.exe [text\|sixel]` | toggles, check boxes, radio buttons, a switch, a shadowed button, combo boxes, dialogs, context menus and the Language menu |
| ScrollPaneDemo | `build/tui++ScrollPaneDemo/ScrollPaneDemo.exe [--log-events]` | a scroll pane over a 2000x132 synthetic log; both bars and all their interactions |
| TextAreaDemo | `build/tui++TextAreaDemo/TextAreaDemo.exe [--log-events] [file]` | the text-area editor, an in-memory document or a large file, search, invisibles |
| SymbolTest | `build/tui++SymbolTest/SymbolTest.exe [--log-events] [text\|sixel]` | the glyph coverage sheet: every toolkit symbol with its code point, UTF-8 bytes and name; Ctrl+A/Ctrl+C copies it, Ctrl+Q quits |
| PerfProbe | `build/tui++PerfProbe/PerfProbe.exe` | the text screen's emission numbers; results on stderr (see `measuring-render-performance`) |
| tests | `build/tui++tests/tui++tests.exe` | the regression pack, then exit |
| font visual test | `build/tui++tests/tui++tests.exe font` | every glyph in all styles (sixel) |
| font editor | `build/tui++tests/tui++tests.exe fontedit` | the 16x32 glyph editor (sixel) |

MenuBarDemo and WidgetDemo take `text` or `sixel`; `text` is the default and `sixel` draws through the
pixel backend. ScrollPaneDemo and TextAreaDemo run on the text backend only. `--log-events` (`-v`)
enables the event/resize/graphics logs on stderr; stdout stays the terminal's own escape stream, so
redirect them separately when you need one of them.

`SymbolTest` is the terminal-font check: its sheet draws every symbol the toolkit paints through the
selected backend and prints each code point and its UTF-8 bytes next to the glyph. The menu arrow and
the font coverage observed with Consolas and Cascadia Code are recorded in `doc/symbols.md`.

Quit the demos with Ctrl+C, or through the menus where they offer one (WidgetDemo's File > Quit,
TextAreaDemo's menu). SymbolTest takes Ctrl+C for copy (it calls `Terminal::set_ctrl_c_as_key(true)`),
so quit it with Ctrl+Q or File > Exit. The terminal restores on both the normal and the abnormal path.

## Terminal requirements

- **Use a real terminal.** The demos switch to the alternate screen, hide the cursor and read keys
  directly; an IDE run window or a redirected stdout does not provide a terminal and the screen will not
  paint. MSYS2's mintty, Windows Terminal and the standard console (VT100 enabled) all work.
- **Sixel needs a sixel-capable terminal.** If the `sixel` run paints garbage or only text, the terminal
  does not render sixel - check the same build with `text` before blaming the encoder. The text backend is
  the reference for layout and event behavior.
- **Terminal size matters.** A small window clips borders and popups; resize before starting, because some
  demos lay out once and follow resize only where the documentation says they do. TextAreaDemo's status
  line and the scroll demos are easier to read at 100x30 or larger.
- The executables link the GCC runtime statically on MinGW, so they run without the MSYS2 `bin` directory
  on `PATH`. `fontedit` and the sixel demos still need a capable terminal, not a DLL directory.

## What to check after a change

- **Text backend**: the default run. Check that the changed widget paints, measures and hit-tests, that a
  popup opens under its owner and closes without leaving damage, and that the focus ring moves where the
  tab order says.
- **Sixel backend**: the same component tree with `sixel`. A repaint or clipping change that passes on
  text can still leave stale pixels there, because the sixel screen keeps a pixel buffer and emits tiles.
- **Translations**: WidgetDemo's Language menu switches every live widget through `Messages::set_locale`.
  A label that does not change is either a missed bundle entry or a widget whose text is program data
  (`authoring-translations`).
- **Event log**: run with `--log-events` and read stderr. It is an ordered, timestamped history of what
  was dispatched, repainted and resized, with the cost of each dispatch - the first thing to compare when
  an interaction feels wrong.
- **Abnormal exit**: after a crash or Ctrl+C the terminal must return with the cursor, colors, wrap and
  the alternate screen restored. `tui++tests fontedit sigtest` exercises the SIGINT path on purpose; a
  shell left in raw mode after an external kill needs `reset`/`stty sane` (see `analyzing-crash-reports`).

Do not leave a demo running when you finish a check: it holds the terminal, and on Windows it can keep the
executable locked against the next build.
