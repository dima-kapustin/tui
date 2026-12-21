---
name: running-demos
description: Run the tui++ component browser (tui++demo), the theme editor (tui++themes) and the probes on the text or sixel backend, with the event log on, in a terminal that supports the backend. Use when a visual or interactive change has to be checked, when a page needs its arguments, when a live Look-and-Feel switch has to be exercised, when sixel output looks wrong, or when the terminal must be restored after an abnormal exit.
---

# Running the demos

The demos are the interactive proof of a change; the tests cover the models and the screen buffer, but a
layout, a repaint or a translated label is checked here. Build first (`building-and-testing`), then run
from the repository root.

## The commands

Paths are for the Windows `.exe`; drop the suffix on other hosts.

| Program | Command | What it shows |
| --- | --- | --- |
| tui++demo | `build/tui++demo/tui++demo.exe [--log-events] [--record FILE] [text\|sixel] [--theme NAME] [--page ID]` | the component browser: a tree on the left, the selected page on the right; the menu bar follows the page |
| tui++themes | `build/tui++themes/tui++themes.exe [--log-events] [text\|sixel] [theme-name]` | the WYSIWYG theme editor |
| tui++themes-tests | `build/tui++themes/tests/tui++themes-tests.exe` | the theme editor's model, paint and preview tests, then exit |
| tui++audio | `build-audio/tui++audio/tui++audio.exe [text\|sixel] [--theme FILE] [--log-events] [FILE]` | the audio-only app: record a short mic clip, play it back, open WAV/MP3/FLAC; built only with `-DTUI_ENABLE_VIDEO=OFF` |
| tui++video | `build/tui++video/tui++video.exe [text\|sixel] [--theme FILE] [--log-events] [--log-ffmpeg] [--preview W[:B]] [--camera SPEC] [FILE]` | record the camera and microphone into a short Matroska clip, then play it back; needs `TUI_ENABLE_VIDEO`, `TUI_ENABLE_CAMERA` and `TUI_ENABLE_AUDIO`; use `sixel` for video; `--preview` scales the live preview only (default `640:6`) and trades size and color depth for frame rate |
| tui++perf | `build/tui++perf/tui++perf.exe` | the text screen's emission numbers; results on stderr (see `measuring-render-performance`) |
| tests | `build/tui++tests/tui++tests.exe` | the regression pack, then exit |

The test executables (`tests`, `tui++themes-tests`, `tui++graph-tests`, `tui++mermaid-tests`) size the
screen from the console on stdout; when launching one by hand, pipe or redirect stdout (`| cat`,
`> /dev/null`) so it takes the 80x24 fallback the paint suites assume. stderr keeps the diagnostics
visible.

`tui++demo` takes `text` or `sixel`; `text` is the default and `sixel` draws through the pixel
backend. Its pages are: `text-style`, `alignment`, `snapping`, `combo-boxes`, `text-field`,
`switch`, `dialogs`, `color-chooser`, `button`, `list`, `progress-bar`, `tabbed-pane`, `tree`,
`table`, `tree-table`, `cell-spans`, `text-area`, `markdown`, `scroll-pane`, `menu-bar`, `status-bar`,
`file-chooser`, `background`, `image-view`, `symbols`, `sixel-font`, and - when the library was
built with the media options -
`video` (needs `TUI_ENABLE_VIDEO`), `microphone` and `sound` (need `TUI_ENABLE_AUDIO`). In an
audio-only build the sound page decodes WAV/MP3/FLAC through miniaudio; a video build adds
OGG/M4A through FFmpeg. The `Table` node in the tree is itself the file table and carries the
`tree-table` and `cell-spans` pages as children. `--page ID` opens a page
directly; without it the tree opens on its first leaf in tree order (`file-chooser`). The Look and Feel menu (Text / Sixel radio items) switches the backend live without
restarting: the frame is reattached and the tree re-themed in place. File > Open appears only on a
page that reads files and runs the FileChooser with that page's filter. `--log-events` (`-v`)
enables the event/resize/graphics logs on stderr; stdout stays the terminal's own escape stream, so
redirect them separately when you need one of them. `--record FILE` records the terminal bytes.

The `symbols` page is the terminal-font check: its sheet draws every symbol the toolkit paints
through the selected backend and prints each code point and its UTF-8 bytes next to the glyph. The
menu arrow and the font coverage observed with Consolas and Cascadia Code are recorded in
`doc/symbols.md`. The `sixel-font` page inspects the raster font and needs the sixel backend.

Quit `tui++demo` with Ctrl+C, File > Exit or Ctrl+Q; the terminal restores on both the normal and
the abnormal path. Copy in a text page with Ctrl+Insert (Ctrl+C stays the interrupt key). The media
pages open their device only while selected and close it when the selection moves away.

## Terminal requirements

- **Use a real terminal.** The demos switch to the alternate screen, hide the cursor and read keys
  directly; an IDE run window or a redirected stdout does not provide a terminal and the screen will not
  paint. MSYS2's mintty, Windows Terminal and the standard console (VT100 enabled) all work.
- **Sixel needs a sixel-capable terminal.** If the `sixel` run paints garbage or only text, the terminal
  does not render sixel - check the same build with `text` before blaming the encoder. The text backend is
  the reference for layout and event behavior.
- **Terminal size matters.** A small window clips borders and popups; resize before starting, because some
  pages lay out once and follow resize only where the documentation says they do. The `text-area`
  status line and the scroll pages are easier to read at 100x30 or larger.
- The executables link the GCC runtime statically on MinGW, so they run without the MSYS2 `bin` directory
  on `PATH`. The sixel demos still need a capable terminal, not a DLL directory.

## What to check after a change

- **Text backend**: the default run. Check that the changed widget paints, measures and hit-tests, that a
  popup opens under its owner and closes without leaving damage, and that the focus ring moves where the
  tab order says.
- **Sixel backend**: the same component tree with `sixel`. A repaint or clipping change that passes on
  text can still leave stale pixels there, because the sixel screen keeps a pixel buffer and emits tiles.
- **Translations**: `tui++demo --page text-style` and its Language menu switch every live widget through
  `Messages::set_locale`. A label that does not change is either a missed bundle entry or a widget
  whose text is program data (`authoring-translations`).
- **Event log**: run with `--log-events` and read stderr. It is an ordered, timestamped history of what
  was dispatched, repainted and resized, with the cost of each dispatch - the first thing to compare when
  an interaction feels wrong.
- **Live Look and Feel switch**: pick the other backend in the Look and Feel menu, then back. The frame
  must reattach on the new screen with the tree re-themed (and re-measured: the scroll-pane, tree,
  table, text-area and markdown pages scale their cell-based geometry); the button and list pages
  rebuild their trees and must carry every setting across. The window state survives in place (a known
  exception: popup shadows keep the offset of the look-and-feel they were created under).
- **Abnormal exit**: after a crash or Ctrl+C the terminal must return with the cursor, colors, wrap and
  the alternate screen restored. Ctrl+C in a sixel run (e.g. `--page sixel-font`) exercises the SIGINT
  path on purpose; a shell left in raw mode after an external kill needs `reset`/`stty sane` (see
  `analyzing-crash-reports`).

Do not leave a demo running when you finish a check: it holds the terminal, and on Windows it can keep the
executable locked against the next build.
