#pragma once

#include <vector>
#include <memory>
#include <optional>

#include <tui++/Char.h>
#include <tui++/Color.h>
#include <tui++/Hyperlink.h>
#include <tui++/Screen.h>
#include <tui++/Attributes.h>

#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextColor.h>

namespace tui {

class Terminal;
class TextGraphics;

class TextScreen: public Screen {
  using base = Screen;

  struct CharView {
    Char ch = ' ';
    Attributes attributes = Attributes::NONE;
    TextColor foreground_color = { };
    TextColor background_color = { };
    std::shared_ptr<Hyperlink const> hyperlink;
  };

  static CharView EMPTY_CHAR_VIEW;

  // One nested push_opacity() group: the cells of `rect` as they were before
  // the group started, mixed with the painted cells when the group ends.
  struct OpacityGroup {
    Rectangle rect;
    double opacity = 1.0;
    std::vector<CharView> snapshot;
  };

  std::vector<OpacityGroup> opacity_groups;

  std::vector</* rows */std::vector</* columns */CharView>> view;

  // The content of every cell as the terminal last saw it. A flush of a
  // region first compares the view against this shadow: rows whose damaged
  // span is unchanged emit nothing, and changed rows emit only their
  // differing runs, so repaints cost the actual difference and no-op
  // repaints cost nothing at all.
  std::vector</* rows */std::vector</* columns */CharView>> shadow;

  // True once a row has been emitted in full (its shadow cells are then
  // authoritative). Before that the whole row is compared and emitted, e.g.
  // after a resize that left the terminal content unknown.
  std::vector<bool> row_sent;

  // The SGR state the terminal is currently in (the last emitted cell, or
  // the empty state after a flush). Emitting switches from it to the target
  // state by deltas, so unchanged attributes emit no escapes even across
  // rows and repaint passes.
  CharView last_state;

  // Whether the current flush emitted any cell; the flush of the pass runs
  // only then (a repaint that changed nothing must not touch the terminal).
  bool emitted_any = false;

  std::shared_ptr<laf::LookAndFeel> look_and_feel;
  std::shared_ptr<TextMetrics> text_metrics;

private:
  TextScreen();

  // Emits the damaged span of every row `region` touches, comparing the view
  // against the shadow first: identical rows are skipped, and a row with
  // changes emits only its differing runs (each positioned absolutely,
  // carrying the SGR state from the previous emission). Does not flush.
  // A damaged band that is the terminal content shifted by a whole number of
  // rows is handled by flush_rows_by_terminal_scroll instead of the per-run
  // loop, so a wheel notch costs the rows that entered the band, not the
  // whole band.
  void flush_rows(Rectangle const &region);

  // Emits the differing runs of view row `y` over [first_column, last_column),
  // comparing against the shadow (which must hold the terminal's current
  // content for that row). Unchanged cells emit nothing; each changed run is
  // positioned absolutely and recorded in the shadow (see flush_rows).
  void emit_row(int y, int first_column, int last_column);

  // Emits the damaged span [first, last) of view row `y` as one contiguous
  // run, without the per-run shadow diff. Used when the whole span changed:
  // an edit that shifts a line's tail (typing at the start of a line) can
  // make many cells equal their shadow by chance (e.g. a repeated digit),
  // which the per-run diff would split into several cursor moves -- a visual
  // "snake". A single run redraws the row cleanly; the caller guarantees at
  // least one cell of the span changed.
  void emit_whole_row(int y, int first, int last);

  // Prints [first, last) of view row `y` from the cursor (already positioned)
  // and records what the terminal now shows in the shadow. See emit_cell for
  // the double-width glyphs the span ends on.
  void emit_span(int y, int first, int last);

  // Handles a damaged band of whole rows [first_row, last_row) by scrolling
  // the terminal's own buffer: when the band's view content is the shadow
  // shifted vertically by a whole number of rows (the typical scroll), a
  // scroll-region delete/insert moves the terminal's content, and only the
  // rows that entered the band (and the few rows that disagree with a pure
  // shift) are emitted. Returns true when the whole band was handled by the
  // scroll; false leaves the band to the per-run emission of flush_rows.
  // [first_column, last_column) is the damaged column span: the blank the
  // terminal paints on the revealed edge must match it cell for cell, or the
  // scroll is refused (see the uniformity check inside).
  bool flush_rows_by_terminal_scroll(int first_row, int last_row, int first_column, int last_column);

  static bool row_equals(std::vector<CharView> const &a, std::vector<CharView> const &b, int width);

  // Ends the current flush: leaves the terminal with default attributes and
  // flushes it, but only when something was actually emitted.
  void end_flush();

  void escape_to(CharView const &cv);

  static bool same_cell(CharView const &a, CharView const &b);

  // The cell a double-width glyph paints beside itself: a blank in the glyph's
  // own colors and attributes. The terminal draws it when the glyph is
  // printed, so the shadow must hold it for the cell after the glyph.
  static CharView continuation_cell(CharView const &cv);

  // Prints `cv` at the cursor and records what the terminal now shows in
  // `shadow_cell`. Returns true when the cell after it must be skipped as the
  // glyph's continuation.
  //
  //   - `next` is the cell the terminal shows to its right: the row's cell
  //     inside the span, the shadow's content past the span's end, null at the
  //     row's end.
  //   - A double-width glyph paints that cell as a blank in its own colors.
  //     When `next` does not already look like that blank -- another
  //     component's cell, e.g. the scroll bar beside a viewport whose last
  //     column holds the glyph -- the glyph is printed as a blank instead, so
  //     it cannot overwrite a cell the span never reprints and the shadow
  //     would then keep claiming the overwritten content. `cv` (the view's
  //     cell) becomes that blank too: the view, the shadow and the terminal
  //     agree on what the cell shows.
  bool emit_cell(CharView &cv, CharView const *next, CharView &shadow_cell);

  // Writes a cell's glyph bytes, without the control characters a Char can
  // span: the text iterator folds the code points it skips (see
  // util::next_c32) into the next glyph's bytes, and a folded tab sent as
  // itself moves the terminal's cursor to a tab stop -- the rest of the run,
  // the scroll bar and the frame border included, would land outside what the
  // shadow records. A cell left with nothing printable is written as a space,
  // so the cursor always advances by its one cell.
  void write_glyph(Char const &ch);

  friend class Terminal;

private:
  void resize_view();

  TextColor to_terminal(Color const& c);

  void draw_char(Char ch, int x, int y, std::optional<Color> const &foreground_color, std::optional<Color> const &background_color, std::optional<Attributes> const &attributes, std::shared_ptr<Hyperlink const> const &hyperlink = { }) {
    // A window may be larger than the terminal (a frame laid out at a fixed
    // size, a component painted past the screen edge): a draw outside the
    // view is dropped, never indexed.
    if (x < 0 or y < 0 or x >= get_width() or y >= get_height()) {
      return;
    }
    auto &cv = this->view[y][x];
    cv.ch = ch;
    if (attributes) {
      cv.attributes = attributes.value();
    }
    if (foreground_color) {
      cv.foreground_color = to_terminal(foreground_color.value());
    }
    if (background_color) {
      cv.background_color = to_terminal(background_color.value());
    }
    cv.hyperlink = hyperlink;
  }

  // Shifts the colors of every cell of `rect` towards `color` by `opacity`:
  // the cells keep their content -- the glyphs, the layout, the background --
  // and only darken (or lighten, with a light color). A cell color the
  // program never set is the terminal's own default (see set_default_colors),
  // which can only be shaded when the terminal told the screen what it is;
  // until then such a cell is left as it is. The primitive drop shadows are
  // painted with (see TextGraphics::blend_rect).
  void blend_rect(Rectangle const &rect, Color const &color, double opacity);

  // Starts a compositing group over `rect`: saves the cells the group will
  // paint over. An empty rect or an opacity of 1 still pushes a snapshot-less
  // entry so push and pop always pair (see TextGraphics::push_opacity).
  void push_opacity(Rectangle const &rect, double opacity);

  // Ends the innermost group, mixing its saved cells with the painted cells.
  // See the composite rule in TextScreen.cpp.
  void pop_opacity();

  void composite_opacity_cell(CharView const &backdrop, CharView &cell, double opacity);

  // The colors the terminal shows for a cell the program never painted (its
  // OSC 10/11 answers, asked for when the event loop starts).
  std::optional<Color> default_foreground;
  std::optional<Color> default_background;

  // The palette every painted color is emitted in (see to_terminal).
  Terminal::ColorDepth color_depth = Terminal::ColorDepth::TRUECOLOR;

  friend class TextGraphics;

  // Only the terminal starts the main loop (it takes the display over first;
  // see Screen::run_event_loop). The modal pump below stays public: it only
  // runs inside a loop that is already started.
  void run_event_loop() override;

public:
  void move_cursor_to(int line, int column);
  void move_cursor_by(int lines, int columns);

  // Tells the screen what the terminal shows for a cell the program never
  // painted; the shadows blend such cells against these colors (see
  // blend_rect). run_event_loop fills them from the terminal's own OSC 10/11
  // answers; a program that drives the screen itself can set them here.
  void set_default_colors(std::optional<Color> const &foreground, std::optional<Color> const &background) {
    this->default_foreground = foreground;
    this->default_background = background;
  }

  // Changes the palette the screen emits and repaints the whole view in it:
  // the stored cells hold the old depth's TextColors until they are painted
  // again. A sixel screen has no depth of its own (it is always truecolor).
  void set_color_depth(Terminal::ColorDepth depth);

  virtual void run_modal_event_loop(const std::shared_ptr<Window> &modal_window) override;

  // One turn of the event loop: reads the terminal's input, dispatches the
  // pending events, fires the due timers and paints what the turn damaged.
  // run_event_loop and the nested modal pump share it, so both behave the
  // same way.
  void event_loop_iteration();

  virtual std::unique_ptr<Graphics> get_graphics() override;
  virtual std::unique_ptr<Graphics> get_graphics(Rectangle const &clip) override;

  virtual std::shared_ptr<laf::LookAndFeel> get_look_and_feel() const override {
    return this->look_and_feel;
  }

  virtual std::shared_ptr<TextMetrics> get_text_metrics() const override {
    return this->text_metrics;
  }

  virtual void refresh() override;

  // Drops the removed windows' cells from the view: their content was painted
  // into the same back buffer the remaining windows paint into, so the
  // repaint of those windows only overwrites the cells they draw. Resetting
  // the area to the empty state lets the following flush emit the erasure
  // (see Screen::on_window_removed).
  virtual void on_window_removed(Rectangle const &area) override;

  // Repaints only `rect` (screen coordinates): paints the component tree
  // with a graphics clipped to the region, then emits only what changed in
  // those rows (see flush_rows). The terminal flush is deferred to the end
  // of the repaint pass (Screen::repaint_damaged) and skipped when no cell
  // changed.
  virtual void repaint_region(Rectangle const &rect) override;

  virtual void repaint_pass_begin() override;
  virtual void repaint_pass_end() override;

  virtual void resized() override;

  // Drops the view, the shadow and the sent rows, so the refresh that follows
  // the takeover emits the whole screen.
  virtual void forget_terminal_content() override;

  void clear();
  void flush();
};

}

