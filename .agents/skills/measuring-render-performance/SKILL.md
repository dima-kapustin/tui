---
name: measuring-render-performance
description: Measure a tui++ emission or repaint change with tui++PerfProbe - bytes written, flush count and milliseconds per scenario on the text backend - instead of adding counters or clock reads to the library. Use whenever a repaint, damage merge, scroll or flush strategy is proposed or changed, when a demo feels slow, when comparing two emission strategies, and whenever a change would carry a start/end timestamp pair or an elapsed-millis field in production code to report timing.
---

# Measuring render performance

The emission path is `TextScreen::print_rows_region` plus the terminal flush. `tui++PerfProbe` replaces
stdout with a counting sink and replays MenuBarDemo-style scenarios, reporting per scenario the bytes
emitted, the number of flushes (`pubsync`) and the elapsed milliseconds:

```
S2 full refresh, nothing changed                       1234 B     1 flush     0.012 ms
S5 pointer moved, digits-only damage                     48 B     1 flush     0.004 ms
```

Those three numbers decide the perceived latency. The byte count says whether the screen re-emits content
that did not change; the flush count says how many round trips a pass costs; the milliseconds say how
long the pass took, which is usually small beside a ConPTY flush (tens of milliseconds in the demo logs). A
strategy that halves the bytes but keeps two flushes per pass may still be slower than one that emits a
little more in one flush.

## Rules

1. **Measure with `tui++PerfProbe`, not with counters in the library.** The probe already owns the sink,
   the scenario driver and the timing. A `started_at` field, a millis counter or a second number carried
   through a repaint costs the code and reports less.
2. **One scenario per question.** Add or extend a scenario in `tui++PerfProbe/src/main.cpp` when the
   question is new; do not add logging to `Screen` or `TextScreen` to answer it. The existing scenarios
   cover first paint, unchanged refresh, region damage, panel-wide and digits-only damage, popup open and
   close, menu rollover, two regions in one pass, both changed in one pass, and a final full refresh.
3. **Warm up first.** The probe builds the tree, opens and closes a popup, refreshes and damages once, then
   re-shows the frame so every measured scenario starts from the same visible state. A measured first
   iteration includes allocation, first layout and terminal setup that no later repaint pays.
4. **Average the repeats, do not cherry-pick.** Repainting scenarios run `N = 300` iterations and divide
   bytes, flushes and time by `N`; single-shot scenarios (first show, popup open/close) run once. Compare
   the same `N`, the same terminal size and the same build type before and after.
5. **Compare like with like.** Run the baseline and the change at the same optimisation level
   (`BUILD_TYPE=Release` for a realistic number, `Debug` only for a relative check on the same tree), on
   the same terminal and with the same scenario list. Report the build type and the terminal size with the
   numbers.
6. **Keep stdout clean.** The probe leaves the terminal's own escape stream on stdout and writes the
   results to stderr:

   ```sh
   build/tui++PerfProbe/PerfProbe.exe 2> perf.log
   ```

   Redirect both when the console is noisy; read the `S<n>` lines from `perf.log`.
7. **Do not log per cell, per row or per repaint in a loop you are measuring.** The probe's sink counts
   writes, but a log line inside the emission path adds a formatting and write cost that the measurement
   then reports. Enable `--log-events` only to understand an interaction, not while taking numbers.

## Reading the scenario list

| Scenario | What it isolates |
| --- | --- |
| S1 first `set_visible(true)` | the whole first paint: layout, theme, full emission |
| S2 `screen.refresh()`, nothing changed | duplicate emission: the shadow and the damage set should make this cheap |
| S3 region repaint, unchanged content | the per-region overhead without changed cells |
| S4 pointer moved, panel-wide damage | a damage rectangle larger than the changed cells |
| S5 pointer moved, digits-only damage | the same change with a tight damage rectangle |
| S6/S7 popup open/close | `show_window`/`hide_window` and the refresh they force |
| S8 menu rollover | an arm highlight toggling one menu row |
| S9 two unchanged regions in one pass | damage merge overhead |
| S10 menu and pointer changed in one pass | flush coalescing: two regions, one pass |
| S11 full refresh after churn | shadow consistency after all previous scenarios |

S4 against S5 is the damage-precision question; S9 against S10 is the merge/flush question; S2 against S11
is the shadow-staleness question. A change to `RepaintManager`, `Screen::add_damage`,
`Screen::repaint_damaged`, `TextScreen::print_rows_region` or the terminal flush should move one of these
and leave the others alone.

## The sixel side

The sixel screen keeps a pixel buffer and emits tiles; it logs `tile(s) emitted, ... skipped (... B)` from
`SixelScreen`. There is no sixel probe yet. Measure it by running the sixel demo with `--log-events` and
reading the tile/byte line, or add a sixel scenario to `tui++PerfProbe` if the change is in the sixel
emission path. Do not compare sixel tile counts with text byte counts; they answer different questions.

## Verify

- Correctness first: extend the covering test in `tui++tests/Src/test_*.cpp` (the text-screen repaint tests
  already cover scrolling, popups, clipping and unchanged-content repaint) and run the regression pack.
- Then run the probe before and after the change and report the per-scenario bytes, flushes and
  milliseconds, with the build type and terminal size. A performance claim without the probe output is a
  guess.
- A change that only moves numbers in the probe but is not covered by a test is not verified: add the test
  in the same change.
