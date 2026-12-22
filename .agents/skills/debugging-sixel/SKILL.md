---
name: debugging-sixel
description: Root-cause tui++ sixel rendering defects - stale or grey bands, text bleeding through an opaque popup, a missing caret or blink, one-pixel scroll bars, wrong damage, colour drift - by capturing the emitted sixel stream, decoding it per image, and comparing it with SixelScreen::debug_pixels() and the repaint log. Use when a sixel artifact is reported, when a change touches SixelScreen, SixelGraphics, SixelEncoder, SixelFont or the sixel look-and-feel, or when a demo must be checked on the sixel backend.
---

# Debugging sixel issues

A sixel defect is rarely where it looks: the terminal shows the last emitted tiles, the framebuffer is
what the tree painted, and the repaint log is what the damage path thought it had to paint. Separate
those three layers before changing code.

## When to use

- a grey/stale band or rectangle, text "that should not be visible", a separator drawn together with the
  text below it;
- artifacts that depend on input speed (fast hover, drag) or on partial repaints;
- a caret or any animation/timer that works on text but not on sixel;
- cell-sized things drawn one pixel thin or thick (scroll bars, arrows, thumb, status rows);
- colours that drift from the requested colour, or palette/tile problems;
- validating any change under `tui++/Src/terminal/sixel/`, `lookandfeel/sixel/`, or in a sixel demo.

For crashes use `analyzing-crash-reports`, for build/test mechanics `building-and-testing`, for emission
timing `measuring-render-performance`, for demo arguments `running-demos`.

## Mental model

```
widget.paint(Graphics)
  -> SixelGraphics rasterizes into SixelScreen::pixels        (framebuffer)
repaint damage -> repaint_region(cell_aligned(rect))
  -> clear the region, paint every window bottom-to-top      (Screen::paint)
repaint_pass_end -> write_images: one tile per merged rect
  -> sent_matches skip -> SixelEncoder::encode -> terminal
```

- `SixelScreen` lays the tree out in **pixels**: its size is `terminal cells * cell size`, minus the last
  terminal row.
- Cell-oriented state (lines, columns) is fine, but every boundary converts through the screen metrics
  (`get_char_width('M')`, `get_line_height()`): bounds, view positions, damage rects, paint coordinates
  and mouse reports.
- `Screen::paint` paints `windows` in list order, the last on top. Each window translates the graphics to
  its origin; `Window::paint_children` clips to the window.
- `repaint_region` clears the **cell-aligned** rect and repaints the tree clipped to it. A glyph cell that
  straddles the region edge must be clipped by the glyph primitive, or its ink lands outside the damage.
- The sixel loop paints on a 16 ms frame clock and waits at most 30 ms; its tail is
  `run_timers_and_repaint()` (timers first, then the due repaint). A loop that forgets the timers leaves
  every `Timer` dead: caret blink, text-field caret, animations.
- The screen mirrors what was sent (`sent`, `sent_valid`); `sent_matches` skips a tile the terminal already
  shows. The stream shows the last emitted image, not necessarily the current framebuffer.

## Evidence ladder

Collect these in order; each one rules out a layer:

1. **Stream** - capture the sixel bytes and decode the images with their cursor placement.
   `tools/render_sixel.py` composes the final screen; `tools/decode_sixel.py` exposes per-image pixels.
   This is what the user sees.
2. **Framebuffer** - `static_cast<SixelScreen&>(screen).debug_pixels()` (RGB, with `get_pixel_width()` /
   `get_pixel_height()`). This is what the tree painted.
3. **Repaint log** - `util::event_log = &std::cerr` plus `--log-events`: `repaint: <source>: region
   (x, y w x h)`, `fill_rect` / `blit_glyph` / `draw_hline` with coordinates, `N tile(s) emitted,
   M skipped`.
4. **Widget geometry** - `convert_point_to_screen(0, 0, component)`, `component->get_width()/height()`;
   for a popup, `get_containing_window()->get_location_on_screen()`.

| Framebuffer | Stream | Meaning |
| --- | --- | --- |
| wrong | wrong | paint bug: clip, units, z-order, missing fill |
| wrong | clean | paint leaked outside the damage, or a tile was skipped wrongly; the terminal never got it |
| clean | wrong | stale emitted tile: an image was never overwritten, or cursor placement/tile order is wrong |

## Procedure

1. **Reproduce the smallest case.** Capture the real demo first; if input is needed, write a probe that
   builds the same widget tree and posts events through the path the terminal uses.
2. **Wait for the paint.** The frame clock is 16 ms and a pass can take tens of ms; sample at least 100 ms
   after the last event. For a fast-input bug, post a **burst** (moves every ~2 ms), then wait 200-300 ms
   and sample once - do not sample between the moves.
3. **Locate the artifact in absolute pixels** and map it to the owning widget/popup. The repaint log says
   which regions were painted and which draws happened.
4. **Check units before logic.** Is the widget cell-based? Did it size itself in cells and paint in pixels
   (1-px bars, rows 1 px apart, a 4022-px-tall view)? Convert the layout, paint, damage and mouse
   coordinates with the cell metrics.
5. **Check the clip.** Every pixel writer must clamp to the graphics clip: `fill_rect`, `fill_pixels`,
   `blend_rect`, and `SixelScreen::blit_glyph` (the whole glyph box, including `glyph.left/top`). A glyph
   cell straddling a cell-aligned region edge must not write the part outside.
6. **Check the z-order and the faces.** A damaged region paints the windows below the top one too; an
   opaque popup must fill its face before its rows. A menu row must fill its own background on every
   partial repaint: selection colours when armed, otherwise the item/parent background.
7. **Check timers and the frame clock** for anything animated. The sixel loop must call
   `run_timers_and_repaint()`, not only `repaint_if_due()`.
8. **Check emit versus paint** with the table above: `sent_matches`, rect merging (`add_pass_rect`),
   cursor row/column placement, palette.
9. **Fix the layer that is wrong**, normally the sixel screen/graphics/look-and-feel, not the widget caller
   (`authoring-concise-code` rule 14). Add a probe or a test only if the check should stay true.
10. **Re-run the same capture** and compare per frame; then `./build.sh` and the tests.

## Casebook (all observed in this tree)

| Symptom | Root cause | Fix |
| --- | --- | --- |
| Grey line/rect above the status row spanning a few cells; text visible through an opaque popup; separator drawn through the text below it | `SixelScreen::blit_glyph` composited the full glyph box, ignoring the graphics clip; a text cell straddling the cell-aligned damage edge wrote its ink above the region | pass the clip to `blit_glyph`, clamp the box and the dirty mark |
| Stale grey menu row, worse with fast hover | the menu row UI did not fill its own row; a partial repaint left the old highlight in the margins/indicator column | fill the row with selection colours or the item/parent background before the label; align damage to cells |
| Scroll bars 1 px thin, thumb invisible, arrows/rows 1 px apart, view 4002 px tall | widgets sized in terminal cells while the screen lays out in pixels | convert with `TextMetrics` in `ScrollPane`, `ScrollBar`, `TextArea`; minimum thumb one cell; mouse / cell size |
| Caret missing on sixel | `SixelGraphics` ignored `INVERSE`/`UNDERLINE` | implement both in `draw_char`/`blit_glyph` (block = fg fill + bg glyph; underline = bottom row) |
| Caret visible but never blinks on sixel | `SixelScreen::event_loop_iteration` never called `run_pending_timers()` | shared `Screen::run_timers_and_repaint()` in both loops |
| Text-to-sixel switch leaves the terminal black | the new screen re-entered the alternate buffer after the pre-loop reattach repaint, then trusted the stale sent mirror and emitted nothing | reset the buffer only when the display was already taken over; after the reset `forget_terminal_content()` and `refresh()` |
| Split divider cannot be grabbed in sixel | the divider band is one cell, but the frame's pixel inset makes a child overlap the reported cell edge; the deeper child wins the whole cell | `SplitPane::find_mouse_event_target` claims a cell centred on the divider (plus half a cell of margin) before recursing into the children |
| Colours a few steps off | encoder palette truncated instead of rounded | `(v*100+127)/255` |
| A click near a cell edge does nothing (the switch reacts only in the upper half of its track); a modal dialog flashes instead of resizing when its grip cell is dragged | the terminal reports a whole cell, `convert_mouse_point` maps it to the cell centre, and the hit test used only that point; the pixel layout's boxes straddle cells (pixel margins, borders, shadows) | hit-test the whole reported cell: the deepest accepting component overlapping it wins (`Component::get_mouse_event_target(Rectangle)`), and window lookup tests the same cell (`Screen::get_window_at`, `Screen::get_mouse_cell`) |
| After a backend switch a dialog resized from its grip jumps to the old width/height on the first drag | a leaf's minimum is its current size, `BoxLayout`/`OverlayLayout` cached child requirements measured before placing them, and `minimum_size`/`maximum_size` shared explicit overrides with computed values | keep explicit sizes separate from the computed caches, reset them on `invalidate()`/`set_*_size()`, and drop layout requirement caches after `Component::do_layout()` places the children |
| "The 6-pixel band must be the problem" | partial sixel bands encode correctly; the artifact was never in the encoder | reproduce and decode before touching `SixelEncoder` |

## Probes and commands

Capture and render the real demo (it writes sixel to stdout):

```sh
# Use a Windows-visible path: render_sixel.py runs under Windows Python and
# cannot see an MSYS /tmp path.
mkdir -p C:/Users/Dima/AppData/Local/Temp/sixel-study
timeout 3 ./build/tui++demo/tui++demo.exe sixel --page text-area \
    > C:/Users/Dima/AppData/Local/Temp/sixel-study/out.bin \
    2> C:/Users/Dima/AppData/Local/Temp/sixel-study/out.log
python tools/render_sixel.py C:/Users/Dima/AppData/Local/Temp/sixel-study/out.bin out.png
```

The demo reads the Windows console, so piping stdin does not drive it. For input, use a probe modeled on
`tools/probe_menu_hover.cpp`:

- `Terminal::Singleton`, then `terminal.set_type("sixel")` **before** building the tree (the screen,
  theme and metrics are created there);
- `frame->set_size(screen.get_size())`, `frame->set_visible(true)`, run `terminal.run_event_loop()` on a
  thread, sleep ~600 ms, then post events;
- `Terminal::new_mouse_event` / `new_mouse_move_event` are private: replicate their conversion
  (`screen.convert_mouse_point`, `get_window_at`, `convert_point_from_screen`) as the probe does;
- sample `debug_pixels()` after a wait; send the probe's own output to stderr and `freopen` stdout to the
  stream file;
- compile against the built library:

```sh
g++ -g -std=gnu++26 -DUNICODE -Itui++/Inc probe.cpp build/tui++/libtui++.a \
    -lkernel32 -luser32 -lgdi32 -lwinspool -lshell32 -lole32 -loleaut32 \
    -luuid -lcomdlg32 -ladvapi32 -o probe.exe
```

Per-frame analysis: `from render_sixel import extract_images` returns `(row, col, img)` in stream order;
compose the canvas up to a frame to see the caret/selection phase that frame shows (`cw, ch = 16, 32` in
the 80x24 pty).

Other tools: `tools/bench_encode.cpp` (encoder cost/palette), `tools/probe_sixel.cpp` (terminal scroll and
max-image behaviour), `tools/probe_shadow.cpp` (framebuffer sampling), `tools/decode_sixel.py` (decode).
Delete `tools/__pycache__` after running them.

To shrink a reproduction, temporarily edit `SIXEL_CELL_WIDTH/HEIGHT` in
`tui++/Inc/tui++/terminal/sixel/SixelCell.h` (restore afterwards); the fallback is 16x32.

## Sixel protocol facts worth keeping

- DCS `ESC P 0;1;0 q`, raster attributes `"1;1;W;H`, palettes `#Pc;2;R;G;B` with components 0..100.
- Rows are encoded in 6-pixel bands (`?` = empty, `$` = carriage return, `-` = next band); a partial last
  band is correct.
- Damage tiles use P2=1 (transparent background).
- Cursor placement is on the terminal cell lattice: `row = ty/cell_height + 1`, `col = tx/cell_width + 1`;
  the screen excludes the last terminal row so an image never scrolls the buffer.
- xterm truncates images above `maxGraphicSize` (default 1000x1000); `write_images` tiles to it.

## Traps

- Sampling mid-pass gives phantom artifacts; wait, or rely on the log ordering. A probe that sleeps 5 ms
  after each move samples before the 16 ms frame clock.
- `debug_pixels()` is a probe accessor; do not add clocks or counters to production code for a measurement
  - use `tui++perf`.
- Tests: do not create a `SixelScreen` in `tui++tests` (alternate buffer, terminal queries). Pure
  encoder/font tests stay; sixel paint behaviour is verified with a capture or a probe.
- A repair that only fills the damaged rect can leave changed pixels outside it; keep every writer inside
  the clip and keep `mark_dirty` on what was actually written.
- Sixel has no terminal attributes: bold/italic/underline/inverse are whatever the backend implements.
- Text and sixel share the widget code; after a cell-unit fix run the demo on **text** too.

## Done criteria

- The reported interaction was reproduced, fixed and re-captured; the framebuffer and the decoded stream
  agree.
- Fast bursts and partial repaints are clean, not only slow hover.
- `./build.sh` passes (the POST_BUILD runs `tui++tests`); demos compile against the public headers.
- The final answer names the layer (paint/clip/units/emit/timer) and the evidence, not just the symptom.
