#pragma once

#include <tui++/Attributes.h>
#include <tui++/Color.h>
#include <tui++/Component.h>
#include <tui++/Font.h>
#include <tui++/Hyperlink.h>
#include <tui++/Rectangle.h>
#include <tui++/Scrollable.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/markdown/Markdown.h>
#include <tui++/markdown/Outline.h>

#include <functional>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tui {

namespace laf {
class MarkdownViewUI;
}

class Image;
class KeyEvent;
class MarkdownViewKeyForwarder;
class MouseClickEvent;
class MouseMoveEvent;
class MouseOverEvent;
class MousePressEvent;
class Table;
class TextMetrics;
class Viewport;

struct MarkdownViewLayout;

// A scrollable view of one Markdown document: paragraphs, headings, lists,
// quotes, code, rules, images and GFM tables.
//
//   - A heading is laid out without its `#` markers: the level's theme style
//     (font, underline, capitals and color) carries the hierarchy, and the
//     pixel backend draws it at the level's larger font size.
//   - The view tracks the viewport width, so paragraphs, list items and table
//     cells wrap to it; block heights are measured lazily: the visible band is
//     measured first and the rest when it is scrolled into view, so a very
//     large document opens without a full layout. The advertised height, and
//     with it the scroll range, grows as more blocks are measured.
//   - append_markdown feeds a streamed source (a file read in chunks): complete
//     lines are parsed and painted at once, a partial line waits for the next
//     chunk or finish_markdown. Following the end is explicit: begin_markdown
//     and set_auto_scroll(true) pin the view to the end; scrolling away stops
//     the follow, and scrolling back to the end resumes it. A static document
//     stays where it is. Call it on the event-dispatch thread; a reader thread
//     hands chunks to a Timer.
//   - Painting and the autoscroll policy live in the look-and-feel's
//     MarkdownViewUI: the view fires a ChangeEvent when the viewport or the
//     document changes, and the delegate installs a listener for it.
//   - When the view is the viewport's direct view, only the visible band plus
//     two viewport pages before and after is materialized into lines, link
//     hits and images; tables outside that window are removed as children and
//     recreated when they re-enter it. A nested or standalone view materializes
//     the whole document.
//   - A TABLE block becomes a real read-only Table child, so its header and
//     cells are painted and selected by the Table's own UI.
//   - A link span opens OSC 8 while it is painted and is also a hit rectangle:
//     a press on it calls on_link_activated (a javascript: target is not
//     opened), and hovering it changes the terminal pointer to the hand
//     (OSC 22, where the terminal supports it) and repaints it inverted. A
//     link in a table cell is hit-tested the same way by the Table child,
//     which forwards the activation to this view.
//   - Images resolve local paths against the base path and are decoded once;
//     a missing image keeps the placeholder box on both backends.
//
// The Markdown text is program data: no label is looked up in Messages.
class MarkdownView: public ComponentExtension<Component, ChangeEvent>, public Scrollable {
  using base = ComponentExtension<Component, ChangeEvent>;

public:
  // The decoration a heading level carries below its text. The text backend
  // maps it to its underline attributes; the pixel backend paints one or two
  // rules under the glyphs.
  enum class HeadingUnderline {
    NONE,
    SINGLE,
    DOUBLE
  };

  // The look of one heading level, resolved from the theme:
  //   - Heading<N>.Font (Family, Size, Style; the text backend ignores Size),
  //   - Heading<N>.ForegroundColor (falls back to HeadingForegroundColor),
  //   - Heading<N>.Underline: NONE, SINGLE or DOUBLE,
  //   - Heading<N>.Caps: whether the heading is drawn in capitals.
  struct HeadingStyle {
    Font font;
    std::optional<Color> foreground_color;
    HeadingUnderline underline = HeadingUnderline::NONE;
    bool caps = false;
  };

  MarkdownView();

  // The style of heading `level` (1..6) in the current theme. The measure pass
  // and the look-and-feel both resolve the same style, so the line heights and
  // the painted font cannot disagree.
  HeadingStyle get_heading_style(int level) const;

  // Replaces the document with `markdown`, parsed in full.
  void set_markdown(std::string markdown);

  // Starts a streamed document: the current content is cleared and autoscroll
  // is enabled. Later append_markdown calls add to it. Scrolling away stops
  // the follow; scrolling back to the end resumes it.
  void begin_markdown();

  // Appends bytes to the document. Complete lines are parsed and scheduled for
  // painting immediately; a trailing partial line is held until the chunk that
  // completes it (or finish_markdown). Call on the event-dispatch thread.
  void append_markdown(std::string_view bytes);

  // Parses the trailing unterminated line and ends the stream.
  void finish_markdown();

  // Enables autoscroll: the view is pinned to the end now and stays there as
  // the document grows, until the user scrolls away; scrolling back to the
  // end resumes it. Disabling leaves the view where it is. A document set
  // with set_markdown opens at the top unless this is called. The policy runs
  // in the look-and-feel's MarkdownViewUI.
  void set_auto_scroll(bool auto_scroll);
  bool is_auto_scroll() const {
    return this->auto_scroll;
  }

  std::string const &get_markdown() const {
    return this->stream.get_source();
  }

  // The document's full hierarchy, built on demand for a tree or a table of
  // contents. The node block pointers follow the stream's lifetime: an append
  // re-parses the open tail, so build a fresh outline after one.
  markdown::Outline build_outline() const;

  // The block whose measured band contains `y`, for syncing an external
  // navigation pane with the scroll position. Empty until the layout reaches
  // that line.
  std::optional<markdown::Block const *> get_block_at(int y) const;

  // Measures up to `block` and scrolls so its top sits at the viewport's top.
  // A nested block (a quote paragraph, a list item) scrolls to its own line,
  // not to the start of its container. A no-op without a viewport or when the
  // block is not part of the document.
  void scroll_to_block(markdown::Block const *block);

  // The directory relative image sources resolve against.
  void set_base_path(std::string base_path);

  // Called with the target of an activated link. Not called for javascript:.
  std::function<void(std::string const &)> on_link_activated;

  std::string to_string() const override;

  // ---- Scrollable ------------------------------------------------------

  Dimension get_preferred_scrollable_viewport_size() const override;
  int get_scrollable_unit_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  int get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const override;
  bool get_scrollable_tracks_viewport_width() const override;
  bool get_scrollable_tracks_viewport_width(int available_width) const override;
  bool get_scrollable_tracks_viewport_height() const override;
  void scrollable_prepare_wheel_scroll(Rectangle const &visible_rect, Orientation orientation, int amount) override;

protected:
  void init() override;
  void update_ui() override;
  void do_layout() override;
  void add_notify() override;
  void remove_notify() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  // One run of a painted line, at an absolute x in the view's coordinates.
  struct VisualSpan {
    int x = 0;
    int width = 0;
    std::string text;
    Attributes attributes = Attributes::NONE;
    bool code = false;
    std::shared_ptr<Hyperlink const> link;
  };

  // One painted row. A text row carries the spans and its own line step (a
  // heading line may be taller than the document's base line); a rule row
  // paints a thematic break across `left`/`width`.
  struct VisualLine {
    int y = 0;
    int left = 0;
    int width = 0;
    int step = 1;
    int heading = 0;
    bool rule = false;
    bool code = false;
    std::string marker;
    std::vector<VisualSpan> spans;
  };

  // One content block placed by the measure pass. The source pointer stays
  // valid until the document is replaced or the block is re-parsed as the
  // open tail of a stream; only the records intersecting the render window are
  // materialized into lines, hits, images and table children.
  struct BlockLayout {
    enum class Kind { TEXT, CODE, RULE, TABLE, IMAGE };

    markdown::Block const *source = nullptr;
    Kind kind = Kind::TEXT;
    int y = 0;
    int height = 0;
    int left = 0;
    int text_left = 0;
    int width = 0;
    int placed_width = 0;
    int heading = 0;
    std::string marker;
  };

  // The measured span of one top-level block: its y range and the slices of
  // the record and quote-bar lists it produced. The ranges are ordered by y,
  // so the renderer and the lazy measure frontier can binary-search them.
  struct BlockRange {
    int start_y = 0;
    int end_y = 0;
    std::size_t record_begin = 0;
    std::size_t record_end = 0;
    std::size_t bar_begin = 0;
    std::size_t bar_end = 0;
  };

  struct LinkHit {
    Rectangle bounds;
    std::shared_ptr<Hyperlink const> link;
  };

  struct ImagePlacement {
    std::shared_ptr<Image> image;
    Rectangle bounds;
    std::string alt;
  };

  void on_key_pressed(KeyEvent &e);
  // A press on a link activates it; the click that follows the same press is
  // consumed without a second callback.
  void on_mouse_pressed(MousePressEvent &e);
  void on_mouse_clicked(MouseClickEvent &e);
  void on_mouse_moved(MouseMoveEvent &e);
  void on_mouse_exited(MouseOverEvent &e);

  // The target under a point in the view's coordinates, empty when none. The
  // view is valid until the document is laid out again.
  std::string_view find_link(int x, int y) const;
  // Runs the callback for an enabled link under `x`, `y`; true when the point
  // is on a link rectangle (a javascript: target and an empty callback still
  // consume the gesture).
  bool activate_link(int x, int y);
  // Changes the terminal pointer to the hand while `link` is non-empty and
  // back to the default otherwise. The hovered link is also painted inverted,
  // and its bounds are repainted so the change shows immediately.
  void set_hovered_link(std::string_view link);
  // Repaints the document link rectangles of `uri` (the hover highlight).
  void repaint_link(std::string_view uri);

  // Builds the Table for one TABLE block. It is not added to the view; the
  // caller measures it or adds it to the render window.
  std::shared_ptr<Table> make_table(markdown::Block const &block);
  std::string resolve_image_path(std::string const &source) const;
  std::shared_ptr<Image> load_image(std::string const &source);

  // The measure pass: records block placements and the document height at
  // `width`. The visible band is measured first; the rest follows when it is
  // revealed. `measure_upto` also stops after the block at `last_block`, for
  // an explicit jump that does not scan the whole document.
  void measure_more(int target_y);
  void measure_upto(int target_y, std::size_t last_block);
  void measure_all();
  void truncate_measure(std::size_t first_block);
  void ensure_measured_below(int top, int page);
  int measure_target() const;
  void refresh_view_size();
  // Pins the viewport to the end of the measured document while autoscroll is
  // active.
  void pin_to_end();
  // The viewport's ChangeEvent: measure the band about to be shown, keep the
  // render window in step and forward the state to this view's listeners.
  void viewport_changed();
  // Invalidates the rendered window after a stream change and measures the new
  // blocks at the end so the content size grows with the stream.
  void stream_changed(bool measure_tail);
  // Materializes the visible band plus its margin from the records. Table
  // children outside the window are removed.
  void render_window();
  void clear_window_tables();
  bool window_covers(int position, int page) const;

  std::shared_ptr<Viewport> get_viewport() const;
  void notify_window();
  int line_height() const;
  int cell_width() const;

  // The top-level block that contains `block` (itself for a top-level block),
  // and the measured y of a block or its first measurable descendant.
  std::size_t top_level_index(markdown::Block const &block) const;
  std::optional<int> block_y(markdown::Block const &block) const;

  std::string base_path;
  markdown::StreamParser stream;

  std::vector<BlockLayout> block_layouts;
  std::vector<BlockRange> block_ranges;
  std::vector<Rectangle> quote_bar_layouts;
  std::vector<VisualLine> lines;
  std::vector<Rectangle> quote_bars;
  std::vector<LinkHit> link_hits;
  std::vector<ImagePlacement> images;
  std::unordered_map<markdown::Block const *, std::shared_ptr<Table>> window_tables;
  std::unordered_map<std::string, std::shared_ptr<Image>> image_cache;

  std::shared_ptr<MarkdownViewKeyForwarder> key_forwarder;

  // The width and metrics the current block records were measured at;
  // invalid values force a full re-measure.
  int layout_width = -1;
  bool layout_valid = false;
  std::shared_ptr<TextMetrics const> layout_metrics;
  std::size_t measured_stable = 0;
  std::size_t measured_revision = 0;
  // Set by truncate_measure: the next measure pass must re-measure at least the
  // first block even when the target lies above it, so the advertised height
  // cannot shrink.
  bool measure_restore = false;
  int document_height = 0;

  // The program opted in to autoscroll; set_markdown clears it and
  // begin_markdown/set_auto_scroll set it. The active flag is driven by the
  // look-and-feel's MarkdownViewUI.
  bool auto_scroll = false;
  bool auto_scroll_active = false;
  bool following = false;

  // The viewport whose ChangeEvent the view listens to, while it is the
  // viewport's direct view.
  ChangeListener viewport_listener;
  std::weak_ptr<Viewport> scroll_viewport;

  // The materialized line range and whether it covers the viewport.
  int window_top = 0;
  int window_bottom = 0;
  bool window_valid = false;

  // The link the pointer is over and the link a press already activated.
  std::string hovered_link;
  std::string pressed_link;

  friend class MarkdownViewKeyForwarder;
  friend struct MarkdownViewLayout;
  friend class laf::MarkdownViewUI;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);
};

}
