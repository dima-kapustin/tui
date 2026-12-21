#pragma once

#include <tui++/Attributes.h>
#include <tui++/Color.h>
#include <tui++/Component.h>
#include <tui++/Font.h>
#include <tui++/Hyperlink.h>
#include <tui++/Rectangle.h>
#include <tui++/Scrollable.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/markdown/BlockPlugin.h>
#include <tui++/markdown/Markdown.h>
#include <tui++/markdown/Outline.h>
#include <tui++/syntax/Syntax.h>

#include <functional>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tui {

namespace laf {
class MarkdownViewUI;
}

class BusyIndicator;
class Image;
class KeyEvent;
class MarkdownView;
class MarkdownPopupMenu;
class MarkdownViewDragObserver;
class MarkdownViewKeyForwarder;
class MouseClickEvent;
class MouseMoveEvent;
class MouseOverEvent;
class MousePressEvent;
class ScrollPane;
class Table;
class TextMetrics;
class Viewport;

struct MarkdownViewLayout;

// Fired when a collapsed DETAILS block is opened. A listener that loads the
// body lazily calls defer() and completes the returned callback later on the
// event-dispatch thread; the view shows a busy row in the body until then.
class DetailsOpenEvent {
public:
  DetailsOpenEvent(std::shared_ptr<MarkdownView> source, markdown::Block const *block);

  const std::shared_ptr<MarkdownView> source;
  markdown::Block const *const block;

  // Claims the open and returns its completion callback; empty when another
  // listener already claimed it or a load is already pending. The completion
  // takes the body markdown (empty ends loading with no body) and becomes a
  // no-op once the document or block is replaced.
  std::function<void(std::string_view)> defer();
};

// A scrollable view of one Markdown document: paragraphs, headings, lists,
// quotes, callouts, fenced role blocks, collapsible details, code, rules,
// images and GFM tables.
//
//   - A heading is laid out without its `#` markers: the level's theme style
//     (font, underline, capitals and color) carries the hierarchy, and the
//     pixel backend draws it at the level's larger font size.
//   - A `[text]{.owner}` span, a `::: owner` fenced div or an HTML `class=`
//     carries a role class; its quoted/role bubble shrinks to the content and
//     resolves foreground, background, bar, border, width, alignment and
//     padding from the theme. A `> [!NOTE]` callout gets a generated bold
//     title and the kind's accent. The content width, block spacing and
//     heading margins are theme geometry too.
//   - A `<details>` block is a collapsible container: `<summary>` is its
//     header row with a disclosure triangle, its body is laid out only while
//     expanded, and `<details open>` starts expanded. A click on the header
//     row or the context menu toggles it. A `class=` on the block reuses the
//     role bubble like a fenced div, and its width follows the visible
//     content: it tightens to the summary while collapsed. Opening fires a
//     DetailsOpenEvent; a listener may defer it to load the body lazily, and a
//     BusyIndicator row occupies the body until the completion supplies the
//     markdown. The row defaults to an empty label and `| / - \` frames in the
//     class or MarkdownView foreground; set_details_loading_* overrides them
//     and updates any live loading row.
//   - A fenced code block's info word selects a lexer (cpp, js, json, sh); its
//     tokens take Syntax.<kind>.* from the theme, and an unknown or empty word
//     paints plain code.
//   - A registered markdown::BlockPlugin may claim a fence by its info word
//     (add_block_plugin): the parsed markdown::BlockContent is measured in the
//     layout and its child view is added to the render window like a table
//     child, painted by the plugin's own component. A fence no plugin parses
//     stays a code block; copy still writes the fence's source.
//   - A drag or a Shift+arrow selects text; Ctrl+Insert and Ctrl+C (as a key
//     press or the typed 0x03 character where the terminal delivers it) copy
//     the selection and Ctrl+A selects the whole document. Copy renders the
//     selected bands from the measured records, so it reaches beyond the
//     materialized window; tables and images contribute no text.
//   - The popup trigger (the right press, or Shift+F10) opens the view's
//     context menu: Copy, Copy Block, Select Block, Collapse/Expand and Select
//     All. Copy Block copies the whole top-level block under the trigger
//     without changing the selection, so a chat turn's role block copies as
//     one message.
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
//   - A link span is a hit rectangle and paints underlined: a Ctrl+click runs
//     the handler set by set_link_handler (a javascript: target is never
//     handed over), while a plain click stays the text-selection gesture by
//     default. set_link_activation(CLICK) makes a plain click (without a drag)
//     run the same handler while Ctrl+click keeps working. A '#fragment'
//     target matching a heading's anchor scrolls to that heading instead of
//     calling the handler, under the same activation gesture; anchors are
//     GitHub-style slugs of the heading text, with duplicate headings suffixed
//     -1, -2, ... in document order (a heading inside a collapsed details
//     block expands it first).
//     Hovering it changes the terminal pointer to the hand (OSC 22, where the
//     terminal supports it) and repaints it inverted. The view emits the OSC 8
//     target only when set_osc8_links(true) opted in, and never for a fragment
//     link (the view navigates those in place). A link in a table cell is
//     hit-tested the same way by the Table child, which forwards the
//     activation to this view.
//   - Images resolve local paths against the base path and are decoded once;
//     a missing image keeps the placeholder box on both backends.
//
// The Markdown text is program data: no label is looked up in Messages.
class MarkdownView: public ComponentExtension<Component, ChangeEvent, DetailsOpenEvent>, public Scrollable {
  using base = ComponentExtension<Component, ChangeEvent, DetailsOpenEvent>;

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

  // The theme key a role class or callout kind resolves under. A class name
  // reaches the lookup only after the parser validated it.
  static std::string style_key(std::string_view name, std::string_view suffix);
  static std::string callout_key(std::string_view kind, std::string_view suffix);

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

  // The number of top-level blocks in the current document.
  std::size_t get_block_count() const;

  // Replaces the top-level block at `index` with `markdown`, which may hold
  // several blocks. Earlier blocks keep their objects, layout, collapsed
  // state and Table children; the replacement and the following blocks are
  // reparsed and the view measures from `index`. Returns false when the index
  // is out of range. Call on the event-dispatch thread.
  bool replace_markdown_block(std::size_t index, std::string_view markdown);

  // Replaces the open streamed tail (the last top-level block and any partial
  // line, or the whole source when there are no blocks) with `markdown` and
  // reparses it as final blocks. Keeps every committed block. Call on the
  // event-dispatch thread.
  void replace_markdown_tail(std::string_view markdown);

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

  // True when a non-empty range is selected between the anchor and the caret.
  bool has_selection() const {
    return this->selection_anchor != this->selection_caret;
  }

  // Selects the whole document; a following copy writes it to the clipboard.
  // Copy is a no-op without a selection; the text comes from the rendered
  // lines, so a wrapped line copies as one line per visual row.
  void select_all();
  void copy();
  void clear_selection();

  // The rendered plain text of the current selection, empty when there is no
  // selection.
  std::string selected_text() const;

  // The text the context menu refers to:
  //   - the selected text when a non-empty selection exists;
  //   - otherwise the block under the context point (the last mouse press, or
  //     the selection caret when no press was recorded). A child block inside
  //     a DIV/QUOTE/DETAILS/LIST is read on its own; link spans contribute
  //     their label, code its lines, table cells their cell text, and images
  //     and rules nothing.
  std::string context_text() const;

  // A copy of the hyperlink target under the context point, empty when the
  // point is not over a link or no mouse press was recorded. Table cells are
  // hit-tested like the view's own links.
  std::string context_link() const;

  // The keyboard popup trigger opens the context menu at the selection caret
  // (or the last mouse popup point), so Select Block targets that place.
  Point get_popup_menu_location() const override;

  // The block whose measured band contains `y`, for syncing an external
  // navigation pane with the scroll position. Empty until the layout reaches
  // that line.
  std::optional<markdown::Block const *> get_block_at(int y) const;

  // Measures up to `block` and scrolls so its top sits at the viewport's top.
  // A nested block (a quote paragraph, a list item) scrolls to its own line,
  // not to the start of its container; a nested block inside a collapsed
  // details block expands its ancestors first. A no-op without a viewport or
  // when the block is not part of the document.
  void scroll_to_block(markdown::Block const *block);

  // True when a DETAILS block is collapsed; every other block is always
  // expanded. The block pointer must belong to the current document.
  bool is_collapsed(markdown::Block const &block) const;

  // Expands or collapses a DETAILS block. The containing top-level block is
  // re-measured so the document height and scroll range follow; the viewport's
  // scroll position stays where it is.
  void set_collapsed(markdown::Block const &block, bool collapsed);

  // Configures the BusyIndicator row shown while an expanded details block is
  // waiting on DetailsOpenEvent::defer(). The label defaults to empty and the
  // frames to `| / - \`; empty label or frames are allowed. Nullopt foreground
  // keeps the block class or MarkdownView.ForegroundColor lookup. Call on the
  // event-dispatch thread; a change updates live busy rows and re-measures them.
  void set_details_loading_label(std::string_view label);
  void set_details_loading_frames(std::span<std::string_view const> frames);
  void set_details_loading_foreground(std::optional<Color> foreground);

  // The directory relative image sources resolve against.
  void set_base_path(std::string base_path);

  enum class LinkActivation {
    CTRL_CLICK, // a Ctrl+click runs the handler; a plain click selects
    CLICK,      // a plain click without a drag runs the handler; Ctrl+click still works
  };

  // Sets the callback a link activation runs with its target (never a
  // javascript: one). A '#fragment' that matches a heading anchor scrolls the
  // view there and does not reach the handler; any other target, an unmatched
  // fragment included, reaches it. A handler returning true marks the gesture
  // handled; false, or no handler at all, leaves the text-selection gesture.
  void set_link_handler(std::function<bool(std::string_view)> handler);

  // Selects which gesture activates a link. Ctrl+click works in both modes.
  void set_link_activation(LinkActivation activation);
  LinkActivation get_link_activation() const;

  // Whether link spans carry an OSC 8 target the terminal itself makes
  // clickable. Off by default: the view paints and hit-tests its links, and a
  // program opts in when its terminal supports OSC 8. A '#fragment' target is
  // handled inside the view and is not emitted.
  void set_osc8_links(bool value);

  bool get_osc8_links() const {
    return this->osc8_links;
  }

  // Registers a plugin for fenced blocks; the first registered plugin that
  // handles a block owns it. A plugin that parses a block replaces the code
  // fence with its content and child view, and the layout is re-measured;
  // blocks no plugin claims stay highlighted code. The view shares ownership
  // of the plugin.
  void add_block_plugin(std::shared_ptr<markdown::BlockPlugin> plugin);
  void remove_block_plugin(markdown::BlockPlugin const *plugin);

  // Maximizes the materialized plugin view of `block` to fill this view's
  // visible viewport: the child covers the document on top of the other
  // children and the view's own scrolling is locked (wheel, scroll bars, keys
  // and programmatic scroll) until it is restored. Only one block is maximized
  // at a time; maximizing another restores the previous one first. Returns
  // false when the block has no plugin child in the render window.
  bool set_block_maximized(markdown::Block const &block, bool maximized);
  bool is_block_maximized(markdown::Block const &block) const;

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

  // A maximized block's child covers the viewport above the document and
  // every sibling child, so a cell inside it targets only that child.
  MouseHit find_mouse_event_target(Rectangle const &cell) const override;

private:
  // A point in the document's coordinates: a line's top and a cell/pixel x.
  struct SelectionPoint {
    int x = 0;
    int y = 0;

    friend bool operator==(SelectionPoint const &, SelectionPoint const &) = default;
  };

  // The selection's top-left and bottom-right points, already normalized.
  std::pair<SelectionPoint, SelectionPoint> get_selection() const;

  // One run of a painted line, at an absolute x in the view's coordinates.
  struct VisualSpan {
    int x = 0;
    int width = 0;
    std::string text;
    Attributes attributes = Attributes::NONE;
    bool code = false;
    std::shared_ptr<Hyperlink const> link;
    std::string style_class;
    syntax::TokenKind syntax = syntax::TokenKind::NONE;
  };

  // One painted row. A text row carries the spans and its own line step (a
  // heading line may be taller than the document's base line); a rule row
  // paints a thematic break across `left`/`width`. `style_class` and `quote`
  // are the line's inherited role styling; `callout` is the kind a callout's
  // rows inherit, and `callout_title` marks the generated title row.
  struct VisualLine {
    int y = 0;
    int left = 0;
    int width = 0;
    int step = 1;
    int heading = 0;
    bool rule = false;
    bool code = false;
    bool quote = false;
    bool callout_title = false;
    std::string style_class;
    std::string callout;
    std::string marker;
    std::vector<VisualSpan> spans;
  };

  // One content block placed by the measure pass. The source pointer stays
  // valid until the document is replaced or the block is re-parsed as the
  // open tail of a stream; only the records intersecting the render window are
  // materialized into lines, hits, images and table children. A TITLE record
  // carries the generated callout title in `title` and has no source spans.
  struct BlockLayout {
    enum class Kind { TEXT, CODE, RULE, TABLE, IMAGE, TITLE, BUSY, PLUGIN };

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
    bool quote = false;
    markdown::Alignment alignment = markdown::Alignment::LEFT;
    std::string style_class;
    std::string title;
    std::string callout;
    bool callout_title = false;
  };

  // A measured coloured rectangle: a role-block or quote background, or a
  // quote gutter. The renderer copies the visible ones beside the lines.
  struct StyledRect {
    Rectangle bounds;
    std::string style_class;
    std::string callout;
    bool quote = false;
  };

  // The measured span of one top-level block: its y range and the slices of
  // the record, quote-bar and style-box lists it produced. The ranges are
  // ordered by y, so the renderer and the lazy measure frontier can
  // binary-search them.
  struct BlockRange {
    int start_y = 0;
    int end_y = 0;
    std::size_t record_begin = 0;
    std::size_t record_end = 0;
    std::size_t bar_begin = 0;
    std::size_t bar_end = 0;
    std::size_t box_begin = 0;
    std::size_t box_end = 0;
  };

  struct LinkHit {
    Rectangle bounds;
    std::shared_ptr<Hyperlink const> link;
  };

  struct ToggleHit {
    Rectangle bounds;
    markdown::Block const *block = nullptr;
  };

  struct ImagePlacement {
    std::shared_ptr<Image> image;
    Rectangle bounds;
    std::string alt;
  };

  void on_key_pressed(KeyEvent &e);
  void on_key_typed(KeyEvent &e);
  // A Ctrl+press on a link activates it; in CLICK mode the press records the
  // link and the click that follows activates it if no drag occurred. A left
  // press also anchors a text selection and registers the observer that
  // receives the drags, because the window dispatcher delivers drags to screen
  // listeners, not components.
  void on_mouse_pressed(MousePressEvent &e);
  void on_mouse_clicked(MouseClickEvent &e);
  void on_mouse_moved(MouseMoveEvent &e);
  void on_mouse_exited(MouseOverEvent &e);

  // The drag/release that follow a press, delivered through the screen's
  // listener because a Component does not receive MOUSE_DRAG itself.
  void on_mouse_drag(int x, int y);
  void on_mouse_release();
  void register_drag_observer();
  void unregister_drag_observer();

  // The snapped point of a click or drag: the line's top and a character
  // boundary, clamped to the document. A point in a gap selects the nearest
  // line.
  SelectionPoint selection_point_at(int x, int y) const;
  void set_selection(SelectionPoint anchor, SelectionPoint caret);

  // The context menu's Select Block and Copy Block rows: the top-level block
  // under the last popup point selects as one range or copies to the
  // clipboard without changing the selection (a role block covers the whole
  // turn).
  bool can_select_block() const;
  void select_block();
  void copy_block();
  void scroll_selection_to_visible() const;
  // The selection's text, materialized from the measured records. Tables and
  // images contribute no text (their children paint themselves).
  std::string text_in_range(SelectionPoint start, SelectionPoint end) const;
  // Rebuilds one record's visible lines into `out`; TABLE and IMAGE records
  // are left to the caller. `hits` receives the link rectangles when non-null.
  void materialize_record(BlockLayout const &record, int top, int bottom, std::vector<VisualLine> &out, std::vector<LinkHit> *hits) const;

  // The target under a point in the view's coordinates, empty when none. The
  // view is valid until the document is laid out again.
  std::string_view find_link(int x, int y) const;
  // Runs the target of the link under `x`, `y`; true when the gesture was
  // handled (a javascript: target does not consume it).
  bool activate_link(int x, int y);
  // Runs one link target: a '#fragment' matching a heading anchor scrolls the
  // view there; any other target runs the program handler. A javascript:
  // target never runs.
  bool activate_target(std::string_view target);
  // Scrolls to the heading whose GitHub-style anchor matches `anchor`, with
  // duplicate headings resolved -1, -2, ... in document order. True when a
  // heading matched.
  bool scroll_to_anchor(std::string_view anchor);
  // Changes the terminal pointer to the hand while `link` is non-empty and
  // back to the default otherwise. The hovered link is also painted inverted,
  // and its bounds are repainted so the change shows immediately.
  void set_hovered_link(std::string_view link);
  // Repaints the document link rectangles of `uri` (the hover highlight).
  void repaint_link(std::string_view uri);

  // Builds the Table for one TABLE block. It is not added to the view; the
  // caller measures it or adds it to the render window.
  std::shared_ptr<Table> make_table(markdown::Block const &block);
  // The plugin content for one fenced block, or null when no registered
  // plugin handles it, it does not parse, or its content cannot create a
  // view. The result is cached per block and keyed by the block's source, so a
  // stream re-parse of the tail re-parses it.
  std::shared_ptr<markdown::BlockContent const> find_block_plugin(markdown::Block const &block) const;
  void clear_window_plugins();
  // Drops the plugin content cache and the window's plugin children after a
  // plugin list or the document changed while the blocks stay the same.
  void reload_block_plugins();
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
  // Removes every child of one render-window map (tables or plugin views),
  // handing focus back to the view first, and empties the map.
  template<typename Child>
  void clear_window_children(std::unordered_map<markdown::Block const *, std::shared_ptr<Child>> &children) {
    for (auto &entry : children) {
      if (entry.second->is_focus_owner()) {
        request_focus(FocusEvent::Cause::ACTIVATION);
      }
      remove(entry.second);
    }
    children.clear();
  }
  bool window_covers(int position, int page) const;

  std::shared_ptr<Viewport> get_viewport() const;
  void notify_window();
  int line_height() const;
  int cell_width() const;

  // The top-level block that contains `block` (itself for a top-level block),
  // and the measured y of a block or its first measurable descendant.
  std::size_t top_level_index(markdown::Block const &block) const;
  std::optional<int> block_y(markdown::Block const &block) const;
  markdown::Block const *toggle_at(int x, int y) const;
  markdown::Block const *get_context_details() const;
  bool expand_ancestors(markdown::Block const &target);
  std::function<void(std::string_view)> begin_details_load(markdown::Block const &block);
  void finish_details_load(markdown::Block const *block, std::uint64_t id, std::string_view markdown);
  bool is_details_loading(markdown::Block const &block) const;
  void preserve_view_position();
  void remove_busy_child(markdown::Block const *block);
  void clear_window_busy();
  void refresh_details_loading();
  void prune_collapsed_blocks();
  // Keeps the overrides attached to the first `keep_blocks` top-level blocks
  // only; used before a replacement destroys the old blocks at its index.
  void prune_collapsed_blocks(std::size_t keep_blocks);

  std::string base_path;
  markdown::StreamParser stream;

  std::vector<BlockLayout> block_layouts;
  std::vector<BlockRange> block_ranges;
  std::vector<StyledRect> quote_bar_layouts;
  std::vector<StyledRect> style_box_layouts;
  std::vector<VisualLine> lines;
  std::vector<StyledRect> quote_bars;
  std::vector<StyledRect> style_boxes;
  std::vector<LinkHit> link_hits;
  std::vector<ToggleHit> toggle_hits;
  std::vector<ImagePlacement> images;
  std::unordered_map<markdown::Block const *, std::shared_ptr<Table>> window_tables;
  std::unordered_map<std::string, std::shared_ptr<Image>> image_cache;

  // The block plugins in claim order, the parsed content per block (its
  // fingerprint guards a stream re-parse that reuses the block's address) and
  // the plugin child views of the current render window, which exist only
  // while the PLUGIN record is materialized, like Table children.
  std::vector<std::shared_ptr<markdown::BlockPlugin>> block_plugins;
  struct PluginContent {
    std::size_t fingerprint = 0;
    std::shared_ptr<markdown::BlockContent const> content;
  };
  mutable std::unordered_map<markdown::Block const *, PluginContent> plugin_content;
  std::unordered_map<markdown::Block const *, std::shared_ptr<Component>> window_plugins;

  // The block whose plugin child fills the viewport; the child keeps its own
  // loaded content and caption. The enclosing ScrollPane stays locked while
  // it is set.
  markdown::Block const *maximized_block = nullptr;
  std::weak_ptr<ScrollPane> locked_scroll_pane;
  void release_maximized_block();
  Rectangle visible_rect() const;
  std::shared_ptr<ScrollPane> find_scroll_pane() const;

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
  // A content-height floor that keeps the viewport's top row in range while a
  // details toggle shrinks the document:
  //   - cleared once the real height reaches it;
  //   - cleared once the viewport scrolls into the real content.
  int preserved_bottom = 0;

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

  // User overrides of a DETAILS block's initial state; blocks absent from the
  // map read their parsed `open` flag.
  //   - Pruned to the reachable blocks when the stream re-parses its tail
  //     (see prune_collapsed_blocks).
  std::unordered_map<markdown::Block const *, bool> collapsed_overrides;

  // A details body waiting on a deferred open; the id guards a stale
  // completion after the block was replaced or reloaded.
  struct PendingLoad {
    std::uint64_t id = 0;
  };
  std::unordered_map<markdown::Block const *, PendingLoad> pending_loads;
  std::uint64_t next_load_id = 1;
  // The lazy details busy row: empty label frames are valid and a nullopt
  // foreground keeps the class or MarkdownView lookup.
  std::string details_loading_label;
  std::vector<std::string> details_loading_frames { "|", "/", "-", "\\" };
  std::optional<Color> details_loading_foreground;
  // Busy indicators for the loading details rows currently in the window;
  // like Table children they exist only while the record is materialized.
  std::unordered_map<markdown::Block const *, std::shared_ptr<BusyIndicator>> window_busy;

  // The materialized line range and whether it covers the viewport.
  int window_top = 0;
  int window_bottom = 0;
  bool window_valid = false;

  // The link the pointer is over; the press and click gestures read it.
  // OSC 8 targets and the Ctrl+click handler are the same opt-in surface.
  std::string hovered_link;
  bool osc8_links = false;
  std::function<bool(std::string_view)> link_handler;
  LinkActivation link_activation = LinkActivation::CTRL_CLICK;
  // A press landed on a link in CLICK mode; the following click activates it
  // unless a drag consumed the gesture.
  bool link_press = false;

  // The text selection, in document coordinates. A left press anchors it; a
  // drag or a Shift+key extends it. Drags are delivered to a screen listener
  // (see MarkdownViewDragObserver), which is registered only while a press is
  // live.
  SelectionPoint selection_anchor;
  SelectionPoint selection_caret;
  bool selection_dragged = false;
  // The raw view point the last mouse press landed on; Select Block targets its
  // block, context_text/context_link look up that point, and the keyboard
  // trigger opens the menu there when it was set.
  SelectionPoint context_point;
  bool context_point_set = false;
  std::shared_ptr<MarkdownViewDragObserver> drag_observer;

  friend class DetailsOpenEvent;
  friend class MarkdownPopupMenu;
  friend class MarkdownViewDragObserver;
  friend class MarkdownViewKeyForwarder;
  friend struct MarkdownViewLayout;
  friend class laf::MarkdownViewUI;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);
};

}
