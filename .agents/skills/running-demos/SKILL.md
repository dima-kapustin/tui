---
name: running-demos
description: Run the tui++ demo and probe executables - MenuBarDemo, WidgetDemo, SymbolTest, ScrollPaneDemo, TextAreaDemo, ButtonDemo, SixelFontDemo and PerfProbe - on the text or sixel backend, with the event log on, in a terminal that supports the backend. Use when a visual or interactive change has to be checked, when a demo needs its arguments, when a live Look-and-Feel switch has to be exercised, when sixel output looks wrong, or when the terminal must be restored after an abnormal exit.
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
| WidgetDemo | `build/tui++WidgetDemo/WidgetDemo.exe [--log-events] [text\|sixel]` | toggles, check boxes, radio buttons, a switch, a shadowed button, combo boxes, dialogs, context menus and the Language menu |
| ScrollPaneDemo | `build/tui++ScrollPaneDemo/ScrollPaneDemo.exe [--log-events] [text\|sixel]` | a scroll pane over a 2000x132 synthetic log; both bars and all their interactions |
| TextAreaDemo | `build/tui++TextAreaDemo/TextAreaDemo.exe [--log-events] [text\|sixel] [file]` | the text-area editor, an in-memory document or a large file, search, invisibles |
| SymbolTest | `build/tui++SymbolTest/SymbolTest.exe [--log-events] [text\|sixel]` | the glyph coverage sheet: every toolkit symbol with its code point, UTF-8 bytes and name; Ctrl+A/Ctrl+C copies it, Ctrl+Q quits |
| ButtonDemo | `build/tui++ButtonDemo/ButtonDemo.exe [--log-events] [text\|sixel]` | one Button and the controls that restyle it live: label, colors via the ColorChooser, Enabled/Default/FocusPainted/BorderPainted/Shadow |
| FileChooserDemo | `build/tui++FileChooserDemo/FileChooserDemo.exe [--log-events] [text\|sixel]` | the modal FileChooser over the real filesystem: list/table modes, places, an extension filter and path completion |
| StatusBarDemo | `build/tui++StatusBarDemo/StatusBarDemo.exe [--log-events] [text\|sixel]` | the StatusBar's start/center/end slots and its info/warning/error messages with the owned timeout |
| SixelFontDemo | `build/tui++SixelFontDemo/SixelFontDemo.exe` | every font glyph in all styles, with rating (sixel only) |
| PerfProbe | `build/tui++PerfProbe/PerfProbe.exe` | the text screen's emission numbers; results on stderr (see `measuring-render-performance`) |
| tests | `build/tui++tests/tui++tests.exe` | the regression pack, then exit |

MenuBarDemo, WidgetDemo, SymbolTest, ScrollPaneDemo, TextAreaDemo, ButtonDemo, FileChooserDemo and
StatusBarDemo take `text` or `sixel`; `text` is the default and `sixel` draws through the pixel
backend. The menu-bar demos (the first six) also have a Look and Feel menu (Text / Sixel radio
items) that switches the backend live without restarting the program: the frame is reattached and
the tree re-themed in place (ButtonDemo tears its tree down and rebuilds it from a settings
object). FileChooserDemo and StatusBarDemo open no menu bar; quit with their Quit button (or
Ctrl+C). SixelFontDemo runs on the sixel backend only and has no Look and Feel menu. `--log-events`
(`-v`) enables the event/resize/graphics logs on stderr; stdout stays the terminal's own escape
stream, so redirect them separately when you need one of them.

`SymbolTest` is the terminal-font check: its sheet draws every symbol the toolkit paints through the
selected backend and prints each code point and its UTF-8 bytes next to the glyph. The menu arrow and
the font coverage observed with Consolas and Cascadia Code are recorded in `doc/symbols.md`.

Quit the demos with Ctrl+C, or through the menus where they offer one (WidgetDemo's File > Quit,
TextAreaDemo's File > Exit, ButtonDemo's File > Quit). SymbolTest takes Ctrl+C for copy (it calls
`Terminal::set_ctrl_c_as_key(true)`), so quit it with Ctrl+Q or File > Exit. The terminal restores on
both the normal and the abnormal path.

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
  on `PATH`. The sixel demos still need a capable terminal, not a DLL directory.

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
- **Live Look and Feel switch**: pick the other backend in the Look and Feel menu, then back. The frame
  must reattach on the new screen with the tree re-themed (and re-measured: ScrollPaneDemo and
  TextAreaDemo scale their cell-based geometry); ButtonDemo rebuilds its whole tree and must carry every
  setting across. The window state survives in place (a known exception: popup shadows keep the offset
  of the look-and-feel they were created under).
- **Abnormal exit**: after a crash or Ctrl+C the terminal must return with the cursor, colors, wrap and
  the alternate screen restored. Ctrl+C in a sixel demo (e.g. `SixelFontDemo`) exercises the SIGINT
  path on purpose; a shell left in raw mode after an external kill needs `reset`/`stty sane` (see
  `analyzing-crash-reports`).

Do not leave a demo running when you finish a check: it holds the terminal, and on Windows it can keep the
executable locked against the next build.
