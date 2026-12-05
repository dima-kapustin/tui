#include <tui++/TextArea.h>
#include <tui++/Clipboard.h>
#include <tui++/TextPopupMenu.h>
#include <tui++/Viewport.h>
#include <tui++/ScrollPane.h>
#include <tui++/Window.h>
#include <tui++/Graphics.h>
#include <tui++/Attributes.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/utf-8.h>
#include <tui++/util/unicode.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <tuple>

namespace tui {

namespace {

// The number of content bytes needed to be reasonably sure `cells` terminal
// cells are covered by one read: at most 4 UTF-8 bytes per cell, plus slack
// for combining marks (which consume bytes but no cells).
std::uint64_t bytes_for_cells(std::uint64_t cells) {
  return cells * 4 + 128;
}

// The library reports the Alt key as META_DOWN in mouse reports (the SGR
// modifier bit 8 is "meta") and as ALT_DOWN in CSI key sequences (xterm's
// modifier parameter); either one marks a column gesture here.
bool is_column_modifier(InputEvent::Modifiers modifiers) {
  return bool(modifiers & (InputEvent::ALT_DOWN | InputEvent::META_DOWN));
}

// A word character for the occurrence highlight and the double-click gesture:
// the same rule as TextField's word commands (underscores, digits, ASCII
// letters, and every non-ASCII code point -- the letters of the other scripts
// count as word content).
bool is_word_code(char32_t code) {
  return code == '_' //
      or (code >= '0' and code <= '9') //
      or (code >= 'A' and code <= 'Z') //
      or (code >= 'a' and code <= 'z') //
      or code >= 0x80;
}

// A UTF-8 continuation byte (10xxxxxx): walking back over these reaches the
// lead byte of the character that contains a byte offset.
bool is_utf8_continuation(char byte) {
  return (std::uint8_t(byte) & 0xC0) == 0x80;
}

// The background of an occurrence under the cursor: a dim amber, deliberately
// quieter than the search match's orange ({96, 62, 20}) so the current hit
// still stands out among the occurrences.
constexpr Color OCCURRENCE_BACKGROUND { 70, 56, 26 };

// How far a double-click's word scan walks from the clicked character: a word
// (or a run of separators) longer than this is not something a click means to
// select, and the scan has to stay bounded on a file whose single line is
// gigabytes long.
constexpr std::uint64_t MAX_WORD_SCAN = 4096;

}

// The framework dispatches key events to windows, not to the focus owner, so
// the area registers a forwarder on its owning window while it is displayable.
// Defined outside the anonymous namespace so the friend declaration in the
// header (tui::TextAreaKeyForwarder) names the same class.
class TextAreaKeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<TextArea> area;

public:
  explicit TextAreaKeyForwarder(std::weak_ptr<TextArea> const &area) :
      area(area) {
  }

  virtual void key_pressed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto area = this->area.lock(); area and KeyboardFocusManager::single->get_focus_owner() == area) {
        area->on_key_pressed(e);
      }
    }
  }

  virtual void key_typed(KeyEvent &e) override {
    if (not e.consumed) {
      if (auto area = this->area.lock(); area and KeyboardFocusManager::single->get_focus_owner() == area) {
        area->on_key_typed(e);
      }
    }
  }
};

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher and ScrollBarDragObserver. This
// observer is registered on the screen while the left button is down on the
// area and translates nothing: the dispatcher already delivers drag
// coordinates in the press target's (the area's) local space. Defined outside
// the anonymous namespace so the friend declaration in the header
// (tui::TextAreaDragObserver) names the same class.
class TextAreaDragObserver final: public EventListener<Event>, public std::enable_shared_from_this<TextAreaDragObserver> {
  std::weak_ptr<TextArea> area;

public:
  explicit TextAreaDragObserver(std::weak_ptr<TextArea> const &area) :
      area(area) {
  }

  virtual void event_dispatched(Event &e) override {
    if (auto area = this->area.lock()) {
      auto from_area = std::dynamic_pointer_cast<Component>(e.source) == area;
      if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
        if (from_area) {
          auto &mouse = static_cast<MouseDragEvent&>(e);
          area->on_mouse_drag(mouse.x, mouse.y);
        }
      } else if (e.id == MousePressEvent::MOUSE_RELEASED and from_area) {
        // The release ends the drag; drop the observer (the next press
        // registers it again).
        area->on_mouse_release();
        area->unregister_drag_observer();
      }
      return;
    }
    // The area died while being dragged (window closed): stop observing.
    screen.remove_listener(shared_from_this());
  }
};

TextArea::TextArea() {
  // The same near-black as the viewport's default: the area only covers part
  // of the viewport, and the cells to its right show the viewport's color. A
  // one-unit difference here made every width growth repaint the exposed
  // column cell-by-cell (the "snake" the caret test guards against).
  set_background_color(Color { 12, 12, 16 });
  set_foreground_color(Color { 190, 196, 205 });
  set_name("text area");
}

void TextArea::update_ui() {
  base::update_ui();
  refresh_view_size();
}

void TextArea::init() {
  base::init();

  // The caret's theme defaults (a theme picks the form and the blink period);
  // the setters override them for this area. The timer starts when the area
  // gains the focus (see restart_caret_blink), not here.
  this->caret_form = laf::LookAndFeel::get<CaretForm>("TextArea.CaretForm", CaretForm::BLOCK);
  this->caret_blink_rate = std::chrono::milliseconds(std::max(0, laf::LookAndFeel::get<int>("TextArea.CaretBlinkRate", 530)));
  this->blink_timer.set_period(this->caret_blink_rate);

  // Tab belongs to the document, not to focus traversal: the key handler
  // inserts a tab character (as the parser reports it), so the area turns
  // its focus traversal keys off -- the way a Swing text component keeps
  // Tab for the editor. Focus still enters the area through traversal (it
  // is the cycle's first accepted component), it just never leaves it with
  // Tab.
  set_focus_traversal_keys_enabled(false);

  // The event coordinates are translated into this component's own space,
  // which is the *file* space (the viewport places the view at
  // -view_position), so a click row is already a file line. A Shift+click
  // extends the selection to the clicked spot instead of moving the caret; a
  // click with Alt (or Meta: the mouse reports encode Alt that way) parks a
  // column-block corner there. A left press also registers the drag observer
  // (drags are retargeted to this area but delivered to screen listeners, so
  // the area cannot listen for them directly) and the drags that follow
  // extend the selection from the press point in the press's shape: a plain
  // drag selects a byte range, an Alt+drag selects a column block.
  add_listener([this](MousePressEvent &e) {
    if (e.id == MousePressEvent::MOUSE_RELEASED) {
      // The release that the drag observer missed (e.g. the pointer left the
      // window, or the observer already ended on a routed release).
      on_mouse_release();
      return;
    }
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    // The popup trigger opens the context menu (see TextPopupMenu); it is not
    // the area's own gesture, so the caret stays and the selection survives
    // for the menu's Cut and Copy rows.
    if (e.is_popup_trigger and get_component_popup_menu()) {
      return;
    }
    auto line = std::uint64_t(std::max(0, e.y) / cell_height());
    if (this->buffer->known_line_count() > line) {
      auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
      place_caret(cell_to_offset(line, std::max(0, e.x) / cell_width()), shift, is_column_modifier(e.modifiers));
      // The press starts a drag selection: the press left a fresh selection
      // anchor (or a block corner) at the click, and the drags extend it.
      this->mouse_dragging = true;
      this->mouse_drag_block = is_column_modifier(e.modifiers);
      register_drag_observer();
    }
    request_input_focus();
    e.consume();
  });

  // The classic click gestures (see TextField): a double-click selects the
  // word under the pointer, a triple-click the whole line. The press above
  // already placed the caret and left an anchor; the click lays the selection
  // over it.
  add_listener(MouseClickEvent::MOUSE_CLICKED, [this](MouseClickEvent &e) {
    on_mouse_click(e);
  });

  // The wheel is handled by the enclosing ScrollPane (see
  // ScrollPane::process_wheel): the pane scrolls by this area's unit
  // increment wherever the pointer is over it, the view's background
  // included, and gives the area a chance to extend its lazy line index
  // first (scrollable_prepare_wheel_scroll below).

  // The caret follows the keyboard focus: it is only painted while the area
  // is the focus owner, and regaining the focus restarts its blink. The id
  // tells the direction (the FOCUS_LOST event is dispatched to the old owner
  // before the focus manager records the switch).
  add_listener([this](FocusEvent &e) {
    focus_changed(e.id == FocusEvent::FOCUS_GAINED);
  });

  // The standard text popup, as BasicTextUI gives every Swing text component
  // one (see TextPopupMenu). On a read-only area its editing rows disable
  // themselves; Copy and Select All stay available.
  set_component_popup_menu(create_text_popup_menu(std::dynamic_pointer_cast<TextComponent>(shared_from_this())));
}

TextArea::~TextArea() = default;

void TextArea::register_drag_observer() {
  if (not this->drag_observer) {
    this->drag_observer = std::make_shared<TextAreaDragObserver>(std::static_pointer_cast<TextArea>(shared_from_this()));
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void TextArea::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void TextArea::on_mouse_release() {
  this->mouse_dragging = false;
}

void TextArea::on_mouse_drag(int x, int y) {
  if (not this->mouse_dragging) {
    return;
  }
  // The target row is clamped to the content: a drag past the scanned
  // frontier extends the lazy line index, one past the content end selects
  // to the last line. The caret is scrolled into view after every step (see
  // place_caret), so dragging past the viewport edge scrolls the pane
  // behind the pointer.
  auto line = std::uint64_t(std::max(0, y) / cell_height());
  if (this->buffer->known_line_count() <= line) {
    this->buffer->ensure_line(line + 1);
  }
  if (this->buffer->known_line_count() <= line) {
    line = this->buffer->known_line_count() - 1;
  }
  place_caret(cell_to_offset(line, std::max(0, x) / cell_width()), true, this->mouse_drag_block or this->column_select_mode);
}

void TextArea::on_mouse_click(MouseClickEvent &e) {
  if (e.click_count < 2) {
    return;
  }
  auto line = std::uint64_t(std::max(0, e.y) / cell_height());
  if (this->buffer->known_line_count() <= line) {
    return;
  }

  // The gesture's range: the whole line for a triple-click, the word (or the
  // run of separators) under the pointer for a double-click. place_caret puts
  // the anchor at the range's start and the caret at its end, so the selection
  // reads forwards, as TextField::select lays it out.
  auto start = std::uint64_t { };
  auto end = std::uint64_t { };
  if (e.click_count >= 3) {
    auto ranges = this->buffer->read_line_ranges(line, 1);
    if (ranges.empty()) {
      return;
    }
    start = ranges[0].start;
    end = ranges[0].end;
  } else {
    std::tie(start, end) = word_bounds(line, std::max(0, e.x) / cell_width());
  }
  place_caret(start, false);
  place_caret(end, true);
  // The word gesture always lays a byte-range selection: extending from the
  // collapsed caret follows the column-select mode, which would turn the
  // word into a block, but a double-click means "this word", not "a column".
  this->sel_block = false;
  e.consume();
}

std::pair<std::uint64_t, std::uint64_t> TextArea::word_bounds(std::uint64_t line, int cell) const {
  auto ranges = this->buffer->read_line_ranges(line, 1);
  if (ranges.empty()) {
    auto end = this->buffer->length();
    return { end, end };
  }
  auto line_start = ranges[0].start;
  auto line_end = ranges[0].end;
  if (line_start == line_end) {
    return { line_start, line_start }; // an empty line has no word to select
  }

  // The clicked character: cell_to_offset lands on it, or on the line's end
  // when the click is past the text (a double-click there means the word at
  // the line's end). The scan is capped on both sides, and the window that
  // holds it is read a few bytes early so the cap boundary can be moved back
  // to the lead byte of the character it cuts.
  auto at = std::min(cell_to_offset(line, cell), line_end);
  auto from = std::max(at > MAX_WORD_SCAN ? at - MAX_WORD_SCAN : 0, line_start);
  auto to = std::min(at + MAX_WORD_SCAN, line_end);
  auto read_from = from > line_start + 3 ? from - 3 : line_start;
  auto window = this->buffer->read(read_from, to - read_from);
  auto lo = std::size_t(from - read_from);
  while (lo > 0 and is_utf8_continuation(window[lo])) {
    --lo; // the cap cut a character: scan from its lead byte
  }
  auto hi = std::size_t(to - read_from);
  auto at_index = std::size_t(at - read_from);
  if (at_index >= hi) {
    at_index = hi - 1; // past the text: the last character decides
  }
  while (at_index > lo and is_utf8_continuation(window[at_index])) {
    --at_index;
  }

  // The clicked character's classification decides what the gesture selects:
  // its word, or the run of separators around it (the rule of
  // TextField::select_word_at). The scans follow whole characters, so the
  // selection's edges never split a multi-byte character.
  auto code = char32_t { };
  util::utf8_char_decode(window.data() + at_index, window.size() - at_index, &code);
  auto word = is_word_code(code);

  auto left = at_index;
  while (left > lo) {
    auto start = left - 1;
    while (start > lo and is_utf8_continuation(window[start])) {
      --start;
    }
    auto before = char32_t { };
    util::utf8_char_decode(window.data() + start, left - start, &before);
    if (is_word_code(before) != word) {
      break;
    }
    left = start;
  }
  auto right = at_index;
  while (right < hi) {
    auto next = char32_t { };
    auto len = std::size_t(util::utf8_char_decode(window.data() + right, window.size() - right, &next));
    if (len == 0 or is_word_code(next) != word) {
      break;
    }
    right += len;
  }
  return { read_from + std::uint64_t(left), read_from + std::uint64_t(right) };
}

std::shared_ptr<Viewport> TextArea::get_viewport() const {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
      return viewport;
    }
  }
  return {};
}

void TextArea::request_input_focus() {
  request_focus(false, FocusEvent::Cause::ACTIVATION);
}

int TextArea::cell_width() const {
  return screen.get_text_metrics()->get_char_width('M');
}

int TextArea::cell_height() const {
  return screen.get_text_metrics()->get_line_height();
}

int TextArea::columns() const {
  return std::max(0, get_width() / cell_width());
}

int TextArea::rows() const {
  return std::max(0, get_height() / cell_height());
}

int TextArea::get_top_line() const {
  if (auto viewport = get_viewport()) {
    return std::max(0, viewport->get_view_position().y / cell_height());
  }
  return 0;
}

void TextArea::add_notify() {
  if (auto window = get_containing_window()) {
    window->add_listener(std::make_shared<TextAreaKeyForwarder>(std::static_pointer_cast<TextArea>(shared_from_this())));
  }
  base::add_notify();
}

void TextArea::notify_window() {
  for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
    if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
      pane->revalidate();
      return;
    }
  }
}

// ---------------------------------------------------------------------------
// caret movement helpers

void TextArea::move_caret_left(std::uint64_t &offset) const {
  if (offset == 0) {
    return;
  }
  --offset;
  // Step over UTF-8 continuation bytes back to the sequence head.
  while (offset > 0) {
    auto byte = this->buffer->read(offset, 1)[0];
    if ((std::uint8_t(byte) & 0xC0) != 0x80) {
      break;
    }
    --offset;
  }
}

void TextArea::move_caret_right(std::uint64_t &offset) const {
  auto total = this->buffer->length();
  if (offset >= total) {
    return;
  }
  auto probe = this->buffer->read(offset, 4);
  offset += std::uint64_t(util::utf8_char_length(probe.data(), probe.size()));
}

std::pair<std::uint64_t, int> TextArea::offset_cell(std::uint64_t offset) const {
  auto clamped = std::min(offset, this->buffer->length());
  auto [line, byte_col] = this->buffer->offset_to_line(clamped);

  // Terminal-cell column of the offset within its line. The line start is the
  // offset minus its byte column (offset_to_line reports the column), not
  // buffer->line_start(line): an edit just rewound the lazy line index to the
  // anchor before it, so line_start would clamp to the content end and the
  // caret would measure from there (landing on column 0).
  auto start = clamped - std::min(byte_col, clamped);
  auto text = this->buffer->read(start, byte_col);
  auto cell = 0;
  auto pos = std::size_t(0);
  while (pos < text.size()) {
    auto code = char32_t { };
    auto len = std::size_t(util::utf8_char_decode(text.data() + pos, text.size() - pos, &code));
    auto width = util::unicode::glyph_width(code);
    if (width > 0) {
      cell += width;
    }
    pos += len;
  }
  return { line, cell };
}

void TextArea::refresh_caret_geometry() {
  this->caret = std::min(this->caret, this->buffer->length());
  auto [line, cell] = offset_cell(this->caret);
  this->caret_line = line;
  this->caret_cell = cell;
}

Point TextArea::get_popup_menu_location() const {
  // The caret in the area's own coordinates -- which are the file's, the
  // viewport places the view at -view_position (see init) -- converted from
  // cells to the screen's units, so the menu opens over the caret wherever
  // the view is scrolled. Every caret move scrolls the caret into view
  // (scroll_caret_to_visible), so this is on screen in the common case.
  auto line = int(std::min<std::uint64_t>(this->caret_line, std::uint64_t(std::numeric_limits<int>::max() / cell_height())));
  return { this->caret_cell * cell_width(), line * cell_height() };
}

// Byte offset of the character whose leading cell column is >= `cell`, or the
// end of the line when `cell` is past it.
std::uint64_t TextArea::cell_to_offset(std::uint64_t line, int cell) const {
  if (line >= this->buffer->known_line_count()) {
    return this->buffer->length();
  }
  auto start = this->buffer->line_start(line);
  auto end = this->buffer->length();
  if (line + 1 < this->buffer->known_line_count()) {
    // The line ends at its newline (the byte before the next line's start).
    end = this->buffer->line_start(line + 1) - 1;
  }
  auto current = 0;
  auto offset = start;
  while (offset < end and current < cell) {
    auto probe = this->buffer->read(offset, 4);
    auto code = char32_t { };
    auto len = std::size_t(util::utf8_char_decode(probe.data(), probe.size(), &code));
    if (code == '\n') {
      break;
    }
    auto width = util::unicode::glyph_width(code);
    if (width > 0) {
      if (current + width > cell) {
        break;
      }
      current += width;
    }
    offset += len;
  }
  return std::min(offset, end);
}

void TextArea::place_caret(std::uint64_t offset, bool extend, bool block) {
  // The occurrence highlight (when on) matches the word around the caret or
  // the selection, so this move may change the matched text -- and with it
  // the highlight of every visible row, not only the band between the old and
  // the new caret.
  auto old_occurrence = get_occurrence_text();
  auto old_caret_line = this->caret_line;
  auto first = old_caret_line;
  auto last = old_caret_line;
  if (not extend and this->sel_anchor != this->caret) {
    // Collapsing a selection: the whole band between the anchor and the
    // caret loses its highlight, so it must be repainted as well.
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
    last = std::max(last, anchor_line);
  }
  this->caret = std::min(offset, this->buffer->length());
  if (not extend) {
    // A plain caret move collapses the selection (the anchor follows). An
    // Alt+press parks a zero-size column corner here instead, so the drag
    // that follows it grows a block from this spot.
    this->sel_anchor = this->caret;
    this->sel_block = block;
  } else if (this->sel_anchor == this->caret) {
    // Extending from a collapsed caret starts a fresh selection. Its shape
    // is the gesture's: a plain extend makes a byte range, a column gesture
    // (or the column-select mode) a block.
    this->sel_block = block or this->column_select_mode;
  } else if (block or this->column_select_mode) {
    // A column gesture over an existing range turns it into a block between
    // the range's corners. The shape change can alter the highlight of
    // every row between them (a byte range and a column block paint
    // differently), so the whole band is damaged.
    this->sel_block = true;
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
  }
  refresh_caret_geometry();
  scroll_caret_to_visible();
  // Only the band between the old and the new caret row changes (the
  // selection grows or shrinks there, and the caret moves there); the rows
  // beyond it keep their state and must not be repainted.
  repaint_caret_rows(std::min(first, this->caret_line), std::max(last, this->caret_line));
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::set_caret(std::uint64_t offset) {
  auto old_occurrence = get_occurrence_text();
  auto old_caret_line = this->caret_line;
  auto first = old_caret_line;
  auto last = old_caret_line;
  if (this->sel_anchor != this->caret) {
    // The jump collapses the selection; erase its whole band.
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
    last = std::max(last, anchor_line);
  }
  // A deep jump erases the search highlight wherever it was.
  repaint_match_rows();
  this->caret = std::min(offset, this->buffer->length());
  this->sel_anchor = this->caret;
  this->sel_block = false;
  invalidate_match();
  // A deep jump (search hit, Ctrl+End) may land beyond the scanned region;
  // index it first so the caret geometry does not rescan the whole gap.
  this->buffer->ensure_scanned_to(this->caret);
  refresh_caret_geometry();
  refresh_view_size();
  scroll_caret_to_visible();
  repaint_caret_rows(std::min(first, this->caret_line), std::max(last, this->caret_line));
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::scroll_caret_to_visible() {
  auto viewport = get_viewport();
  if (not viewport) {
    return;
  }
  auto cell = cell_width();
  auto line_height = cell_height();
  auto line = int(std::min<std::uint64_t>(this->caret_line, std::uint64_t(std::numeric_limits<int>::max() / line_height)));
  viewport->scroll_rect_to_visible({ this->caret_cell * cell, std::max(0, line) * line_height, cell, line_height });
}

// ---------------------------------------------------------------------------
// repaint damage: rows of the view, not the whole view
//
// The view child of a viewport spans the whole content and sits at
// -view_position (see Viewport::place_view), so file line `line` lives at
// view row `line`; the damage rectangles below convert that row to the
// screen's units (row * cell height). Every repaint below is clipped to the
// viewport (and to the screen) by the repaint path itself, so rows outside
// the visible area cost nothing, and rows that are visible but unchanged
// emit nothing (the shadow comparison in TextScreen::emit_row). This is what
// keeps a keystroke a one-row repaint instead of a full-screen one.

int TextArea::visible_row_count() const {
  auto line_height = cell_height();
  auto visible = get_height() / line_height;
  if (auto viewport = get_viewport()) {
    // A viewport that is not a whole number of cells tall shows the last row
    // clipped; it is still a visible row (the bottom line of a text editor).
    auto shown = (viewport->get_height() + line_height - 1) / line_height;
    visible = std::min(visible, shown);
  }
  return std::max(0, visible);
}

std::uint64_t TextArea::last_visible_line() const {
  auto known = this->buffer->known_line_count();
  if (known == 0) {
    return 0;
  }
  // The row below the last visible one, exclusive: everything up to the
  // viewport's bottom edge (the message/search row included; repainting it
  // is harmless, it re-emits nothing when it did not change).
  auto top = std::uint64_t(std::max(0, get_top_line()));
  auto bottom = top + std::uint64_t(std::max(1, visible_row_count()));
  return bottom <= known ? bottom - 1 : known - 1;
}

void TextArea::repaint_caret_cell() {
  if (this->caret_line >= std::uint64_t(rows())) {
    return;
  }
  // Two cells wide: the caret can overwrite the leading cell of a wide
  // glyph (its continuation cell is redrawn along as a side effect of the
  // row's emission rules). Rows and columns outside the viewport are
  // clipped by the repaint path.
  repaint(std::max(0, this->caret_cell) * cell_width(), int(this->caret_line) * cell_height(), 2 * cell_width(), cell_height());
}

void TextArea::repaint_caret_rows(std::uint64_t first, std::uint64_t last) {
  auto lo = std::min(first, last);
  auto hi = std::max(first, last);
  auto height = std::uint64_t(rows());
  if (lo >= height) {
    return; // nothing of the band is inside the view's content
  }
  hi = std::min(hi, height - 1);
  repaint(0, int(lo) * cell_height(), get_width(), int(hi - lo + 1) * cell_height());
}

void TextArea::repaint_from_line(std::uint64_t first_file_line) {
  // An edit that inserts or removes a line break shifts every visible row
  // below it; damage the band from the edited row to the viewport's bottom.
  auto first = std::max(first_file_line, std::uint64_t(std::max(0, get_top_line())));
  auto last = last_visible_line();
  if (first > last) {
    return; // the edit is below the visible rows: nothing changed on screen
  }
  repaint(0, int(first) * cell_height(), get_width(), int(last - first + 1) * cell_height());
}

void TextArea::repaint_message_row() {
  auto top = std::uint64_t(std::max(0, get_top_line()));
  auto row = int(top) + std::max(0, visible_row_count() - 1);
  if (row >= 0 and row < rows()) {
    repaint(0, row * cell_height(), get_width(), cell_height());
  }
}

void TextArea::repaint_match_rows() {
  if (this->match_start == UINT64_MAX or this->match_end == UINT64_MAX or this->match_start >= this->match_end) {
    return;
  }
  auto known = this->buffer->known_line_count();
  if (known == 0) {
    return;
  }
  auto first = this->buffer->offset_to_line(this->match_start).first;
  auto last = this->buffer->offset_to_line(this->match_end - 1).first;
  repaint_caret_rows(first, last);
}

// ---------------------------------------------------------------------------
// the text cursor: form, blink and the keyboard focus

bool TextArea::is_caret_showing() const {
  // Swing paints its caret only while its text component is the focus owner;
  // the search entry replaces the document caret while it is being edited.
  return this->caret_visible and not this->search_mode and is_focus_owner() //
      and (this->caret_blink_rate <= std::chrono::milliseconds::zero() or this->caret_on);
}

void TextArea::blink_tick() {
  // The caret is only drawn (and therefore only worth repainting) while it
  // is enabled, the area is the focus owner, and the search entry is not up.
  if (this->caret_visible and not this->search_mode and is_focus_owner()) {
    this->caret_on = not this->caret_on;
    repaint_caret_cell();
  }
}

void TextArea::restart_caret_blink() {
  // Every caret move and edit shows the caret solid again and restarts the
  // blink from its "on" phase (Swing's DefaultCaret does the same, so
  // typing never hides the caret mid-word).
  this->caret_on = true;
  if (this->caret_blink_rate > std::chrono::milliseconds::zero() and is_focus_owner()) {
    this->blink_timer.start();
  }
  if (is_caret_showing()) {
    repaint_caret_cell();
  }
}

void TextArea::focus_changed(bool focus_gained) {
  if (focus_gained) {
    // The caret appears again; the blink restarts from its on phase.
    restart_caret_blink();
  } else {
    // The caret disappears with the focus (and the blink stops until the
    // focus comes back).
    this->blink_timer.stop();
    this->caret_on = true;
    if (this->caret_visible) {
      repaint_caret_cell();
    }
  }
}

// Number of '\n' in the buffer range [offset, offset + length). Read in
// bounded windows: the range is usually a selection being replaced, which
// can be arbitrarily large.
static std::uint64_t count_buffer_newlines(TextBuffer const &buffer, std::uint64_t offset, std::uint64_t length) {
  auto count = std::uint64_t { 0 };
  constexpr auto CHUNK = std::uint64_t(64) << 10;
  auto end = std::min(offset + length, buffer.length());
  for (auto pos = offset; pos < end;) {
    auto window = buffer.read(pos, std::min(CHUNK, end - pos));
    count += std::uint64_t(std::count(window.begin(), window.end(), '\n'));
    pos += window.size();
  }
  return count;
}

void TextArea::move_caret_line(int delta, int desired_cell, bool extend, bool block) {
  // The occurrence highlight (when on) matches the word around the caret, so
  // a vertical move may change the matched text -- and with it the highlight
  // of every visible row, not only the band between the old and the new
  // caret.
  auto old_occurrence = get_occurrence_text();
  auto old_caret_line = this->caret_line;
  auto first = old_caret_line;
  auto last = old_caret_line;
  if (not extend and this->sel_anchor != this->caret) {
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
    last = std::max(last, anchor_line);
  }
  auto target = std::int64_t(this->caret_line) + delta;
  if (target < 0) {
    target = 0;
  }
  auto known = std::int64_t(this->buffer->ensure_line(std::uint64_t(target) + 1));
  target = std::min(target, known - 1);
  auto offset = cell_to_offset(std::uint64_t(target), desired_cell);
  this->caret = offset;
  if (not extend) {
    this->sel_anchor = this->caret;
    this->sel_block = block;
  } else if (this->sel_anchor == this->caret) {
    this->sel_block = block or this->column_select_mode;
  } else if (block or this->column_select_mode) {
    this->sel_block = true;
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
  }
  refresh_caret_geometry();
  scroll_caret_to_visible();
  repaint_caret_rows(std::min(first, this->caret_line), std::max(last, this->caret_line));
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::page(int delta, bool extend, bool block) {
  auto old_occurrence = get_occurrence_text();
  auto viewport = get_viewport();
  auto line_height = cell_height();
  auto step = std::max(1, (viewport ? viewport->get_height() : get_height()) / line_height - 1);
  auto top = std::int64_t(get_top_line());
  auto old_caret_line = this->caret_line;
  auto first = old_caret_line;
  auto last = old_caret_line;
  if (not extend and this->sel_anchor != this->caret) {
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
    last = std::max(last, anchor_line);
  }

  auto target_top = top + std::int64_t(delta) * step;
  if (target_top < 0) {
    target_top = 0;
  }
  // The page may cover rows the lazy index has not seen yet; extend the index
  // (and with it the view content height) before the viewport clamps.
  this->buffer->ensure_line(std::uint64_t(target_top) + std::uint64_t((viewport ? viewport->get_height() : get_height()) / line_height) + 2);
  refresh_view_size();
  if (viewport) {
    auto position = viewport->get_view_position();
    viewport->set_view_position(position.x, int(std::min<std::int64_t>(target_top * line_height, 1 << 30)));
  }
  top = std::int64_t(get_top_line());

  // Move the caret by the same page and keep it on a visible row.
  auto caret_target = std::int64_t(this->caret_line) + std::int64_t(delta) * step;
  caret_target = std::clamp<std::int64_t>(caret_target, top, top + step);
  auto known = std::int64_t(this->buffer->known_line_count());
  caret_target = std::min(caret_target, known - 1);
  auto desired = this->caret_cell;
  this->caret = cell_to_offset(std::uint64_t(std::max<std::int64_t>(0, caret_target)), desired);
  if (not extend) {
    this->sel_anchor = this->caret;
    this->sel_block = block;
  } else if (this->sel_anchor == this->caret) {
    this->sel_block = block or this->column_select_mode;
  } else if (block or this->column_select_mode) {
    this->sel_block = true;
    auto anchor_line = this->buffer->offset_to_line(this->sel_anchor).first;
    first = std::min(first, anchor_line);
  }
  refresh_caret_geometry();
  // A page that actually scrolled repainted the whole viewport already
  // (Viewport::set_view_position); the row band below only adds the rows of
  // a page that stayed put (or was clamped at the content edge), plus the
  // erased selection band of a collapsing page move.
  repaint_caret_rows(std::min(first, this->caret_line), std::max(last, this->caret_line));
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

// ---------------------------------------------------------------------------
// editing

void TextArea::record_edit(std::uint64_t offset, std::string removed, std::string inserted) {
  // Very large edits (a multi-megabyte paste) would pin that much memory in
  // the undo stack; keep them out of history instead of unbounded growth.
  constexpr std::size_t MAX_RECORDED_BYTES = 512 << 10;
  if (removed.size() + inserted.size() > MAX_RECORDED_BYTES) {
    this->undo_stack.clear();
    this->redo_stack.clear();
    return;
  }

  // Merge a typing run into the previous pure insert, and a backspace run
  // into the previous pure delete (contiguous, same direction). A
  // multi-chunk step (a column-block operation) is never merged into.
  auto merged = false;
  if (not this->undo_stack.empty()) {
    auto &step = this->undo_stack.back();
    if (step.chunks.size() == 1) {
      auto &last = step.chunks.back();
      if (removed.empty() and last.removed.empty() and last.inserted.size() + inserted.size() <= MAX_RECORDED_BYTES) {
        if (last.offset + last.inserted.size() == offset) {
          last.inserted += inserted;
          merged = true;
        }
      } else if (inserted.empty() and last.inserted.empty() and last.removed.size() + removed.size() <= MAX_RECORDED_BYTES) {
        if (offset + removed.size() == last.offset) {
          last.removed = removed + last.removed;
          last.offset = offset;
          merged = true;
        }
      }
    }
  }
  if (not merged) {
    this->undo_stack.emplace_back(EditStep { { Edit { offset, std::move(removed), std::move(inserted) } } });
  }
  // A fresh edit invalidates the redo history (Swing's UndoManager does the
  // same when an edit is added after an undo).
  this->redo_stack.clear();

  constexpr std::size_t MAX_UNDO_STEPS = 200;
  if (this->undo_stack.size() > MAX_UNDO_STEPS) {
    this->undo_stack.erase(this->undo_stack.begin());
  }
}

void TextArea::record_block_edit(std::vector<Edit> chunks) {
  // The same memory guard as record_edit, applied to the whole step (a block
  // operation can touch many rows at once).
  constexpr std::size_t MAX_RECORDED_BYTES = 512 << 10;
  auto total = std::size_t { 0 };
  for (auto const &chunk : chunks) {
    total += chunk.removed.size() + chunk.inserted.size();
    if (total > MAX_RECORDED_BYTES) {
      this->undo_stack.clear();
      this->redo_stack.clear();
      return;
    }
  }
  if (chunks.empty()) {
    return;
  }

  // Replay order: descending offsets, so every recorded offset stays valid
  // while the buffer's length changes around the earlier chunks (undo and
  // redo both replay the step this way). The block ops record one chunk per
  // edited row with strictly decreasing offsets -- the top row's delete and
  // the replacement-text insert merge into a single chunk, so no two chunks
  // ever share an offset.
  std::sort(chunks.begin(), chunks.end(), [](Edit const &a, Edit const &b) {
    return a.offset > b.offset;
  });
  this->undo_stack.emplace_back(EditStep { std::move(chunks) });
  this->redo_stack.clear();

  constexpr std::size_t MAX_UNDO_STEPS = 200;
  if (this->undo_stack.size() > MAX_UNDO_STEPS) {
    this->undo_stack.erase(this->undo_stack.begin());
  }
}

void TextArea::apply_edit(std::uint64_t offset, std::uint64_t delete_len, std::string_view replacement) {
  auto removed = this->buffer->read(offset, delete_len);
  this->buffer->replace(offset, delete_len, replacement);
  record_edit(offset, std::move(removed), std::string(replacement));
}

void TextArea::insert_text(std::string const &text) {
  if (text.empty()) {
    return;
  }
  if (this->search_mode) {
    // The document caret is not drawn while the search entry is edited; only
    // the entry row changes.
    this->search_pattern += text;
    repaint_message_row();
    return;
  }
  if (this->readonly) {
    return;
  }

  // The edit may change the word the occurrence highlight is matching (and
  // the caret moves with it), so remember the text the screen currently
  // shows to know whether every visible row must be redrawn below.
  auto old_occurrence = get_occurrence_text();

  // Typing replaces the selection; without one it inserts at the caret. A
  // column selection is replaced as a block (one undo step); a zero-width
  // column "selection" is just a caret and falls through to the plain
  // insert below.
  if (is_block_selection()) {
    if (auto rect = block_rect(); rect and rect->right > rect->left) {
      replace_block(text);
      return;
    }
    place_caret(this->caret, false); // drop the phantom zero-width block
  }

  auto [start, end] = selection_bounds();
  auto offset = has_selection() ? start : this->caret;
  auto delete_len = end - start;
  auto first_line = this->buffer->offset_to_line(offset).first;
  auto inserted_newlines = std::uint64_t(std::count(text.begin(), text.end(), '\n'));
  auto removed_newlines = delete_len > 0 ? count_buffer_newlines(*this->buffer, offset, delete_len) : 0;
  repaint_match_rows(); // the edit erases the current search highlight
  apply_edit(offset, delete_len, text);
  this->caret = offset + text.size();
  this->sel_anchor = this->caret;
  this->sel_block = false;
  invalidate_match();
  refresh_caret_geometry();
  grow_max_line_width(this->caret_line);
  refresh_view_size();
  scroll_caret_to_visible();
  if (inserted_newlines == removed_newlines) {
    // The rows below the edit did not move; the changed rows are the edited
    // one (and the replacement when it spans rows without changing their
    // count), all covered by the caret's row span.
    repaint_caret_rows(first_line, this->caret_line);
  } else {
    // A line was inserted or removed: every visible row below the edit
    // shifted, so the damage runs to the viewport's bottom.
    repaint_from_line(first_line);
  }
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::delete_backward() {
  if (this->readonly) {
    return;
  }
  auto old_occurrence = get_occurrence_text();
  if (is_block_selection()) {
    delete_block();
    return;
  }
  auto [start, end] = selection_bounds();
  auto offset = start;
  auto delete_len = end - start;
  if (not has_selection()) {
    if (this->caret == 0) {
      return;
    }
    offset = this->caret;
    move_caret_left(offset);
    delete_len = this->caret - offset;
  }
  auto first_line = this->buffer->offset_to_line(offset).first;
  auto removed_newlines = count_buffer_newlines(*this->buffer, offset, delete_len);
  repaint_match_rows();
  apply_edit(offset, delete_len, "");
  this->caret = offset;
  this->sel_anchor = this->caret;
  this->sel_block = false;
  invalidate_match();
  refresh_caret_geometry();
  grow_max_line_width(this->caret_line);
  refresh_view_size();
  if (removed_newlines > 0) {
    repaint_from_line(first_line);
  } else {
    repaint_caret_rows(first_line, this->caret_line);
  }
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::delete_forward() {
  if (this->readonly) {
    return;
  }
  auto old_occurrence = get_occurrence_text();
  if (is_block_selection()) {
    delete_block();
    return;
  }
  auto [start, end] = selection_bounds();
  auto offset = start;
  auto delete_len = end - start;
  if (not has_selection()) {
    if (this->caret >= this->buffer->length()) {
      return;
    }
    auto end_offset = this->caret;
    move_caret_right(end_offset);
    offset = this->caret;
    delete_len = end_offset - this->caret;
  }
  auto first_line = this->buffer->offset_to_line(offset).first;
  auto removed_newlines = count_buffer_newlines(*this->buffer, offset, delete_len);
  repaint_match_rows();
  apply_edit(offset, delete_len, "");
  this->caret = offset;
  this->sel_anchor = this->caret;
  this->sel_block = false;
  invalidate_match();
  refresh_caret_geometry();
  grow_max_line_width(this->caret_line);
  refresh_view_size();
  if (removed_newlines > 0) {
    repaint_from_line(first_line);
  } else {
    repaint_caret_rows(first_line, this->caret_line);
  }
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

// ---------------------------------------------------------------------------
// column (block) selection
//
// A column selection is a rectangle between the anchor and the caret corners
// measured in (row, terminal cell). It never invents virtual space: every
// operation clamps the rectangle's cells to each row's text, so a block that
// hangs past a short row selects nothing there. The selection's bytes are
// handled one row at a time -- a block delete removes the covered bytes of
// every row it spans and the rows' tails close up, which no single
// contiguous buffer edit can express.

std::optional<TextArea::BlockRect> TextArea::block_rect() const {
  if (not this->sel_block or this->sel_anchor == this->caret) {
    return std::nullopt;
  }
  auto [anchor_line, anchor_cell] = offset_cell(this->sel_anchor);
  // The caret corner is the caret's own geometry (it is refreshed after
  // every caret move); measuring it again here would double the cost of
  // every frame that paints a block.
  return BlockRect {
    std::min(anchor_line, this->caret_line),
    std::max(anchor_line, this->caret_line),
    std::min(anchor_cell, this->caret_cell),
    std::max(anchor_cell, this->caret_cell),
  };
}

std::pair<std::uint64_t, std::uint64_t> TextArea::block_line_span(std::uint64_t line, int cell0, int cell1) const {
  // `line` must be resolvable (read_line_ranges returns nothing past the
  // scan frontier). The decode mirrors paint()'s cell accounting: combining
  // marks and carriage returns take no cell, a control character and a tab
  // take one (the '?' / space glyph), wide glyphs two.
  auto ranges = this->buffer->read_line_ranges(line, 1);
  if (ranges.empty()) {
    return { 0, 0 };
  }
  auto const &range = ranges[0];
  auto start = range.end; // the band start; the line end when it has no text in the band
  auto end = range.end;
  auto offset = range.start;
  auto cell = 0;
  auto found = false;
  while (offset < range.end) {
    auto window = this->buffer->read(offset, std::min<std::uint64_t>(4096, range.end - offset));
    auto base = offset;
    auto pos = std::size_t { 0 };
    while (pos < window.size()) {
      auto first = std::uint8_t(window[pos]);
      auto expected = std::size_t(util::utf8_sequence_length(first));
      if (window.size() - pos < expected) {
        break; // partial tail: leave it for the next window
      }
      auto code = char32_t { };
      auto len = std::size_t(util::utf8_char_decode(window.data() + pos, window.size() - pos, &code));

      // Skipped (no cell consumed): carriage returns and combining marks.
      if (code == '\r' or util::unicode::glyph_width(code) == 0) {
        pos += std::size_t(len);
        continue;
      }

      auto glyph = code;
      if (util::unicode::glyph_width(code) < 0) {
        glyph = '?';
      } else if (code == '\t') {
        glyph = ' '; // a tab is one cell in a plain viewer
      }
      auto glyph_width = util::unicode::glyph_width(glyph);
      if (glyph_width <= 0) {
        glyph = '?';
        glyph_width = 1;
      }
      auto head = base + pos;
      if (cell >= cell0 and cell < cell1) {
        if (not found) {
          start = head;
          found = true;
        }
      } else if (cell >= cell1 and found) {
        end = head; // the first glyph at/after the band's right edge
        break;
      }
      cell += glyph_width;
      pos += std::size_t(len);
    }
    offset = base + pos;
    if (end < range.end or offset >= range.end or pos == 0) {
      break;
    }
  }
  return { start, end };
}

void TextArea::delete_block() {
  auto rect = block_rect();
  if (not rect or rect->right <= rect->left) {
    // A zero-width block selects nothing: collapse it and delete nothing
    // (Delete/Backspace over a phantom column is a no-op, as in editors
    // with column selection).
    place_caret(this->caret, false);
    return;
  }
  auto old_occurrence = get_occurrence_text();
  this->buffer->ensure_line(rect->bottom + 1);

  // Resolve every row's band before touching the buffer: a buffer edit
  // rewinds the lazy line index to the last anchor before it, so a span
  // resolved after an edit of a lower row could find the row unindexed (and
  // report an empty band). The bands are independent -- deleting one row's
  // band never shifts another row's bytes -- so they can all be resolved
  // up front and applied bottom-up, which keeps every recorded offset valid.
  auto top_band = block_line_span(rect->top, rect->left, rect->right);
  auto caret_offset = top_band.first;
  struct RowBand {
    std::uint64_t start;
    std::string removed;
  };
  auto bands = std::vector<RowBand> { };
  bands.reserve(std::size_t(rect->bottom - rect->top + 1));
  for (auto line = rect->top; line <= rect->bottom; ++line) {
    auto [start, end] = block_line_span(line, rect->left, rect->right);
    if (end > start) {
      bands.emplace_back(RowBand { start, this->buffer->read(start, end - start) });
    }
  }

  auto chunks = std::vector<Edit> { };
  chunks.reserve(bands.size());
  for (auto band = bands.rbegin(); band != bands.rend(); ++band) {
    this->buffer->replace(band->start, band->removed.size(), "");
    chunks.emplace_back(Edit { band->start, std::move(band->removed), "" });
  }
  if (not chunks.empty()) {
    record_block_edit(std::move(chunks));
  }
  this->caret = caret_offset;
  this->sel_anchor = this->caret;
  this->sel_block = false;
  invalidate_match();
  refresh_caret_geometry();
  refresh_view_size();
  scroll_caret_to_visible();
  // The rows of the block lose their highlight and their text closes up;
  // nothing below them moved (no newline was touched).
  repaint_caret_rows(rect->top, rect->bottom);
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::replace_block(std::string const &text) {
  auto rect = block_rect();
  if (not rect or rect->right <= rect->left) {
    return;
  }
  auto old_occurrence = get_occurrence_text();
  this->buffer->ensure_line(rect->bottom + 1);

  // Resolve every row's band before touching the buffer (a buffer edit
  // rewinds the lazy line index; see delete_block). The top row's band and
  // the replacement text merge into one chunk at the same offset -- the
  // caret lands right after the typed text -- and every lower row is a pure
  // deletion below it.
  auto [top_start, top_end] = block_line_span(rect->top, rect->left, rect->right);
  auto top_removed = this->buffer->read(top_start, top_end - top_start);
  auto chunks = std::vector<Edit> { };
  chunks.reserve(std::size_t(rect->bottom - rect->top + 1));
  for (auto line = rect->bottom + 1; line-- > rect->top + 1;) {
    auto [start, end] = block_line_span(line, rect->left, rect->right);
    if (end > start) {
      auto removed = this->buffer->read(start, end - start);
      chunks.emplace_back(Edit { start, std::move(removed), "" });
    }
  }

  // Apply the lower rows' deletions bottom-up (their offsets stay valid),
  // then replace the top row's band with the typed text at the same offset.
  for (auto &chunk : chunks) {
    this->buffer->replace(chunk.offset, chunk.removed.size(), "");
  }
  this->buffer->replace(top_start, top_end - top_start, text);
  chunks.emplace_back(Edit { top_start, std::move(top_removed), text });
  record_block_edit(std::move(chunks));

  auto caret_offset = top_start + text.size();
  this->caret = std::min(caret_offset, this->buffer->length());
  this->sel_anchor = this->caret;
  this->sel_block = false;
  invalidate_match();
  refresh_caret_geometry();
  grow_max_line_width(this->caret_line);
  refresh_view_size();
  scroll_caret_to_visible();
  auto inserted_newlines = std::uint64_t(std::count(text.begin(), text.end(), '\n'));
  if (inserted_newlines > 0) {
    // The text opened new rows: everything from the block's top row down
    // shifted (or was removed from view) -- repaint to the viewport bottom.
    repaint_from_line(rect->top);
  } else {
    repaint_caret_rows(rect->top, std::max(rect->bottom, this->caret_line));
  }
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}


// ---------------------------------------------------------------------------
// selection / clipboard / undo

void TextArea::copy() {
  if (is_block_selection()) {
    // A column selection copies each row's covered cells; the rows join with
    // newlines, trailing empty rows (rows without text in the band) drop
    // off so a pasted block keeps its shape.
    auto rect = block_rect();
    if (not rect or rect->right <= rect->left) {
      return; // a zero-width column selects nothing
    }
    this->buffer->ensure_line(rect->bottom + 1);
    auto rows = std::vector<std::string> { };
    rows.reserve(std::size_t(rect->bottom - rect->top + 1));
    for (auto line = rect->top; line <= rect->bottom; ++line) {
      auto [start, end] = block_line_span(line, rect->left, rect->right);
      rows.emplace_back(start < end ? this->buffer->read(start, end - start) : std::string { });
    }
    while (not rows.empty() and rows.back().empty()) {
      rows.pop_back();
    }
    auto text = std::string { };
    for (auto const &row : rows) {
      if (not text.empty()) {
        text += '\n';
      }
      text += row;
    }
    Clipboard::set_text(text);
    return;
  }
  if (not has_selection()) {
    return;
  }
  auto [start, end] = selection_bounds();
  Clipboard::set_text(this->buffer->read(start, end - start));
}

void TextArea::cut() {
  copy();
  delete_backward(); // deletes the selection when there is one
}

void TextArea::paste() {
  if (this->readonly) {
    return;
  }
  if (Clipboard::has_text()) {
    insert_text(Clipboard::get_text());
  }
}

void TextArea::select_all() {
  auto old_occurrence = get_occurrence_text();
  this->buffer->ensure_scanned_to(this->buffer->length());
  repaint_match_rows();
  this->sel_anchor = 0;
  this->caret = this->buffer->length();
  this->sel_block = false;
  invalidate_match();
  refresh_caret_geometry();
  refresh_view_size();
  scroll_caret_to_visible();
  // The whole visible band turns selected.
  repaint_from_line(0);
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::undo() {
  if (this->undo_stack.empty() or this->readonly) {
    return;
  }
  auto old_occurrence = get_occurrence_text();
  auto step = std::move(this->undo_stack.back());
  this->undo_stack.pop_back();

  // The rows the step touched and the net newline change across its chunks
  // (a step usually edits one row; a column-block step touches every row it
  // spans).
  auto first_line = UINT64_MAX;
  auto last_line = std::uint64_t { 0 };
  auto inserted_newlines = std::uint64_t { 0 };
  auto removed_newlines = std::uint64_t { 0 };
  for (auto const &edit : step.chunks) {
    auto line = this->buffer->offset_to_line(std::min(edit.offset, this->buffer->length())).first;
    first_line = std::min(first_line, line);
    last_line = std::max(last_line, line);
    inserted_newlines += std::uint64_t(std::count(edit.removed.begin(), edit.removed.end(), '\n'));
    removed_newlines += std::uint64_t(std::count(edit.inserted.begin(), edit.inserted.end(), '\n'));
  }
  repaint_match_rows();

  // Undo the step chunk by chunk in ascending offset order: an inverse chunk
  // restores its bytes at its recorded offset, and restoring lower offsets
  // first pushes the still-missing higher content back into place (redo, the
  // mirror image, deletes descending so the earlier offsets stay valid).
  for (auto it = step.chunks.rbegin(); it != step.chunks.rend(); ++it) {
    auto const &edit = *it;
    this->buffer->replace(edit.offset, edit.inserted.size(), edit.removed);
  }
  // The caret lands where the chunk at the step's lowest offset ended (the
  // end of the restored text: after the first typed character, after the
  // deleted selection's first row band, ...).
  auto tail = step.chunks.back();
  this->caret = std::min(tail.offset + tail.removed.size(), this->buffer->length());
  this->sel_anchor = this->caret;
  this->sel_block = false;
  this->redo_stack.emplace_back(std::move(step));
  invalidate_match();
  refresh_caret_geometry();
  grow_max_line_width(this->caret_line);
  refresh_view_size();
  scroll_caret_to_visible();
  if (inserted_newlines == removed_newlines) {
    repaint_caret_rows(first_line, std::max(last_line, this->caret_line));
  } else {
    repaint_from_line(first_line);
  }
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

void TextArea::redo() {
  if (this->redo_stack.empty() or this->readonly) {
    return;
  }
  auto old_occurrence = get_occurrence_text();
  auto step = std::move(this->redo_stack.back());
  this->redo_stack.pop_back();

  auto first_line = UINT64_MAX;
  auto last_line = std::uint64_t { 0 };
  auto inserted_newlines = std::uint64_t { 0 };
  auto removed_newlines = std::uint64_t { 0 };
  for (auto const &edit : step.chunks) {
    auto line = this->buffer->offset_to_line(std::min(edit.offset, this->buffer->length())).first;
    first_line = std::min(first_line, line);
    last_line = std::max(last_line, line);
    inserted_newlines += std::uint64_t(std::count(edit.inserted.begin(), edit.inserted.end(), '\n'));
    removed_newlines += std::uint64_t(std::count(edit.removed.begin(), edit.removed.end(), '\n'));
  }
  repaint_match_rows();

  // Re-apply the step's chunks in replay order (see undo): remove what each
  // chunk removed and re-insert what it inserted.
  for (auto const &edit : step.chunks) {
    this->buffer->replace(edit.offset, edit.removed.size(), edit.inserted);
  }
  // The caret lands where the step left it: after the lowest chunk's
  // inserted text (the typing run, the replacement text of a block, or the
  // top-left corner of a deleted block).
  auto tail = step.chunks.back();
  this->caret = std::min(tail.offset + tail.inserted.size(), this->buffer->length());
  this->sel_anchor = this->caret;
  this->sel_block = false;
  this->undo_stack.emplace_back(std::move(step));
  invalidate_match();
  refresh_caret_geometry();
  grow_max_line_width(this->caret_line);
  refresh_view_size();
  scroll_caret_to_visible();
  if (inserted_newlines == removed_newlines) {
    repaint_caret_rows(first_line, std::max(last_line, this->caret_line));
  } else {
    repaint_from_line(first_line);
  }
  repaint_if_occurrence_changed(old_occurrence);
  restart_caret_blink();
}

// ---------------------------------------------------------------------------
// key handling

void TextArea::on_key_pressed(KeyEvent &e) {
  auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  // A column gesture: Alt (the terminal reports Alt on arrow chords as
  // ALT_DOWN in CSI sequences) or Meta (mouse reports and some hosts encode
  // Alt as meta). Alt+Shift+arrow selects a column block; Alt+arrow alone
  // moves the caret and parks a block corner where it lands.
  auto column = is_column_modifier(e.modifiers);
  switch (e.get_key_code()) {
  case KeyEvent::VK_LEFT:
    if (not this->search_mode) {
      if (ctrl) {
        // Ctrl+Left: the start of the caret's line (like Home).
        place_caret(this->buffer->line_start(this->caret_line), shift, column);
      } else {
        auto offset = this->caret;
        move_caret_left(offset);
        place_caret(offset, shift, column); // Shift+Left extends the selection
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_RIGHT:
    if (not this->search_mode) {
      if (ctrl) {
        // Ctrl+Right: the end of the caret's line (like End): the byte
        // before its newline, or the content end when the line is the last
        // one.
        this->buffer->ensure_line(this->caret_line + 2);
        auto known = this->buffer->known_line_count();
        auto end = this->caret_line + 1 < known ? this->buffer->line_start(this->caret_line + 1) - 1 : this->buffer->length();
        place_caret(end, shift, column);
      } else {
        auto offset = this->caret;
        move_caret_right(offset);
        place_caret(offset, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_UP:
    if (not this->search_mode) {
      if (ctrl) {
        page(-1, shift, column); // Ctrl+Up pages up (like Page Up)
      } else {
        move_caret_line(-1, this->caret_cell, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_DOWN:
    if (not this->search_mode) {
      if (ctrl) {
        page(1, shift, column); // Ctrl+Down pages down (like Page Down)
      } else {
        move_caret_line(1, this->caret_cell, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_PAGE_UP:
    if (not this->search_mode) {
      page(-1, shift, column);
    }
    e.consume();
    break;
  case KeyEvent::VK_PAGE_DOWN:
    if (not this->search_mode) {
      page(1, shift, column);
    }
    e.consume();
    break;
  case KeyEvent::VK_HOME:
    if (not this->search_mode) {
      if (ctrl) {
        place_caret(0, shift, column);
      } else {
        place_caret(this->buffer->line_start(this->caret_line), shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_END:
    if (not this->search_mode) {
      if (ctrl) {
        // Ctrl+End: the very end of the content (a full scan of the lazy
        // line index is the price of knowing where that is).
        this->buffer->scan_to_end();
        refresh_view_size();
        place_caret(this->buffer->length(), shift, column);
      } else {
        // End of the text of the caret's line: the byte before its newline,
        // or the content end when the line is the last one. An empty final
        // line (after a trailing newline) is "its own end": the content end.
        this->buffer->ensure_line(this->caret_line + 2);
        auto known = this->buffer->known_line_count();
        auto end = this->caret_line + 1 < known ? this->buffer->line_start(this->caret_line + 1) - 1 : this->buffer->length();
        place_caret(end, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_DELETE:
    if (this->search_mode) {
      if (not this->search_pattern.empty()) {
        this->search_pattern.pop_back();
      }
      repaint_message_row();
    } else {
      delete_forward(); // deletes the selection when there is one
    }
    e.consume();
    break;
  case KeyEvent::VK_BACK_SPACE:
    if (this->search_mode) {
      if (not this->search_pattern.empty()) {
        this->search_pattern.pop_back();
      }
      repaint_message_row();
    } else {
      delete_backward();
    }
    e.consume();
    break;
  case KeyEvent::VK_C:
    // Ctrl+C copies where the terminal delivers it as a key (see
    // Terminal::set_ctrl_c_as_key); Ctrl+Insert copies everywhere.
    if (ctrl) {
      copy();
      e.consume();
    }
    break;
  case KeyEvent::VK_INSERT:
    // Ctrl+Insert copies, Shift+Insert pastes (the Windows clipboard chords;
    // Swing's JTextComponent binds the same keys). The host claims Ctrl+C by
    // default, so Ctrl+Insert is the chord that always arrives.
    if (ctrl) {
      copy();
      e.consume();
    } else if (shift) {
      paste();
      e.consume();
    }
    break;
  case KeyEvent::VK_ENTER:
    if (this->search_mode) {
      if (not this->search_pattern.empty()) {
        find_next(this->search_pattern, this->search_regexp, true);
      } else {
        this->message.clear();
      }
      this->search_mode = false;
      // The search entry row gives way to the file row beneath it, and the
      // document caret is drawn again.
      repaint_message_row();
      repaint_caret_cell();
    } else if (not ctrl) {
      insert_text("\n");
    }
    e.consume();
    break;
  case KeyEvent::VK_SPACE:
    // The terminal reports the space bar (like Enter and Tab) as a pressed
    // key, not a typed character, so it never reaches on_key_typed; insert it
    // here the way Enter is handled. In search mode the space goes into the
    // search entry (insert_text routes it there).
    insert_text(" ");
    e.consume();
    break;
  case KeyEvent::VK_TAB:
    // Same delivery as space: the parser reports Tab as a pressed key, so the
    // typed-character handler below never sees '\t'.
    insert_text("\t");
    e.consume();
    break;
  case KeyEvent::VK_ESCAPE:
    close_search_entry();
    e.consume();
    break;
  case KeyEvent::VK_F3:
    if (this->search_mode) {
      // F3 in the search entry: close it and jump to the next match of the
      // current pattern (repeat last search).
      this->search_mode = false;
      if (not this->search_pattern.empty()) {
        find_next(this->search_pattern, this->search_regexp, true);
      } else {
        this->message.clear();
        repaint_message_row();
        repaint_caret_cell();
      }
    } else {
      this->search_mode = true;
      this->search_pattern.clear();
      this->message.clear();
      repaint_message_row();
      // The document caret is not drawn while the search entry is edited.
      repaint_caret_cell();
    }
    e.consume();
    break;
  case KeyEvent::VK_F4:
    this->search_regexp = not this->search_regexp;
    show_message(std::string("regexp search ") + (this->search_regexp ? "on" : "off") + " (F3 to search)");
    e.consume();
    break;
  default:
    break;
  }
}

void TextArea::on_key_typed(KeyEvent &e) {
  auto code = e.get_key_char().get_code();
  switch (code) {
  case '\t':
    insert_text("\t");
    e.consume();
    break;
  // Control characters arrive for Ctrl+letter chords (the console delivers
  // Ctrl+A as 0x01, Ctrl+V as 0x16, ...). Ctrl+C (0x03) arrives when the
  // terminal is configured with set_ctrl_c_as_key(true) (some terminals
  // deliver it as a typed character); the canonical Copy chord is Ctrl+Insert
  // (see VK_INSERT above). In search mode a paste goes into the search pattern
  // (insert_text) instead of the document.
  case 0x01: // Ctrl+A
    select_all();
    e.consume();
    break;
  case 0x03: // Ctrl+C
    copy();
    e.consume();
    break;
  case 0x16: // Ctrl+V
    paste();
    e.consume();
    break;
  case 0x18: // Ctrl+X
    cut();
    e.consume();
    break;
  case 0x19: // Ctrl+Y
    redo();
    e.consume();
    break;
  case 0x1A: // Ctrl+Z
    undo();
    e.consume();
    break;
  default:
    if (code >= 0x20 and code != 0x7F) {
      insert_text(util::to_utf8(code));
      e.consume();
    }
    break;
  }
}

// ---------------------------------------------------------------------------
// search

bool TextArea::find_next(std::string const &pattern, bool regexp, bool forward) {
  auto from = this->caret;
  auto old_caret_line = this->caret_line;
  // A hit moves the caret, so the occurrence highlight's text (the word
  // around it, or the selection) may change with it.
  auto old_occurrence = get_occurrence_text();
  // The previous highlight (if any) is about to be replaced: erase its rows
  // first -- it may sit anywhere, not only between the old and the new caret.
  repaint_match_rows();
  if (regexp) {
    auto match = this->buffer->find_regex(pattern, from, this->search_options);
    if (not match and forward and from > 0) {
      match = this->buffer->find_regex(pattern, 0, this->search_options);
    }
    if (match) {
      this->match_start = match->first;
      this->match_end = match->second;
      this->caret = this->match_end;
      this->sel_anchor = this->caret;
      this->sel_block = false;
      this->message.clear();
      // Index the hit so caret operations and painting near it stay cheap.
      this->buffer->ensure_scanned_to(this->match_end);
      refresh_caret_geometry();
      refresh_view_size();
      scroll_caret_to_visible();
      // The new highlight spans from the first match row to the caret; the
      // band [old caret, new caret] covers it (a match always starts at or
      // after the old caret, where the search began).
      repaint_caret_rows(old_caret_line, this->caret_line);
      repaint_if_occurrence_changed(old_occurrence);
      restart_caret_blink();
      return true;
    }
  } else {
    auto offset = this->buffer->find(pattern, from, this->search_options);
    if (not offset and forward and from > 0) {
      offset = this->buffer->find(pattern, 0, this->search_options);
    }
    if (offset) {
      this->match_start = *offset;
      this->match_end = *offset + pattern.size();
      this->caret = this->match_end;
      this->sel_anchor = this->caret;
      this->sel_block = false;
      this->message.clear();
      this->buffer->ensure_scanned_to(this->match_end);
      refresh_caret_geometry();
      refresh_view_size();
      scroll_caret_to_visible();
      repaint_caret_rows(old_caret_line, this->caret_line);
      repaint_if_occurrence_changed(old_occurrence);
      restart_caret_blink();
      return true;
    }
  }
  show_message(std::string("no match for \"") + pattern + "\"");
  return false;
}

void TextArea::show_message(std::string const &message) {
  this->message = message;
  // Only the message row (the bottom visible one) changes.
  repaint_message_row();
}

// ---------------------------------------------------------------------------
// occurrence highlight

void TextArea::set_occurrence_highlight(bool value) {
  if (this->occurrence_highlight != value) {
    this->occurrence_highlight = value;
    // The text is computed from the live caret and selection, so turning the
    // feature on or off changes every visible row at once.
    repaint_visible_rows();
  }
}

std::string TextArea::get_occurrence_text() const {
  if (not this->occurrence_highlight) {
    return { };
  }
  auto [start, end] = selection_bounds();
  if (end > start and not is_block_selection()) {
    // The selection is the text to match (an editor's "highlight the
    // selection" behavior). A selection longer than the cap is ignored rather
    // than read: Ctrl+A on a huge file must not be copied just to be
    // highlighted.
    if (end - start > MAX_OCCURRENCE_TEXT) {
      return { };
    }
    return this->buffer->read(start, end - start);
  }
  return word_at_caret();
}

std::string TextArea::word_at_caret() const {
  auto length = this->buffer->length();
  auto caret = std::min(this->caret, length);
  auto span = std::uint64_t(MAX_OCCURRENCE_TEXT);

  // The scan limits: MAX_OCCURRENCE_TEXT bytes to each side of the caret,
  // widened to character boundaries so a multi-byte character is never cut in
  // half. The window read below covers the widened bytes.
  auto limit_from = caret > span ? caret - span : 0;
  auto limit_to = std::min(length, caret + span);
  // Four extra bytes each way cover the longest character (4 bytes) that can
  // straddle a limit; the limit itself is then widened to a lead byte below.
  auto read_from = limit_from > 4 ? limit_from - 4 : 0;
  auto read_to = std::min(length, limit_to + 4);
  auto window = this->buffer->read(read_from, read_to - read_from);
  while (limit_from > read_from and is_utf8_continuation(window[std::size_t(limit_from - read_from)])) {
    --limit_from;
  }
  auto lo = std::size_t(limit_from - read_from);
  auto hi = std::size_t(limit_to - read_from);

  // The caret may sit inside a character (offsets are bytes): anchor the scan
  // on that character's lead byte, so it is neither skipped nor counted
  // twice.
  auto at = std::size_t(caret - read_from);
  while (at > lo and at < window.size() and is_utf8_continuation(window[at])) {
    --at;
  }

  // The maximal run of word characters around the caret. The scans walk whole
  // characters (a match must start on one), and stop at the limits: they never
  // read beyond the window, so the cost does not depend on the word's length.
  auto left = at;
  while (left > lo) {
    auto start = left - 1;
    while (start > lo and is_utf8_continuation(window[start])) {
      --start;
    }
    auto code = char32_t { };
    util::utf8_char_decode(window.data() + start, left - start, &code);
    if (not is_word_code(code)) {
      break;
    }
    left = start;
  }
  auto right = at;
  while (right < hi) {
    auto code = char32_t { };
    auto len = std::size_t(util::utf8_char_decode(window.data() + right, window.size() - right, &code));
    if (len == 0 or not is_word_code(code)) {
      break;
    }
    right += len;
  }

  // A scan that ran into its limit is a run longer than the cap -- unless the
  // character just past the limit is not word content, in which case the word
  // simply ended there and is complete.
  if (left == lo and limit_from > 0) {
    auto start = lo - 1;
    while (start > 0 and is_utf8_continuation(window[start])) {
      --start;
    }
    auto code = char32_t { };
    util::utf8_char_decode(window.data() + start, lo - start, &code);
    if (is_word_code(code)) {
      return { };
    }
  }
  if (right >= hi and limit_to < length) {
    auto code = char32_t { };
    auto len = std::size_t(util::utf8_char_decode(window.data() + right, window.size() - right, &code));
    if (len > 0 and is_word_code(code)) {
      return { };
    }
  }
  if (right <= left) {
    return { }; // the caret is not on (or next to) a word character
  }
  return window.substr(left, right - left);
}

void TextArea::repaint_if_occurrence_changed(std::string const &old_text) {
  if (this->occurrence_highlight and get_occurrence_text() != old_text) {
    repaint_visible_rows();
  }
}

void TextArea::repaint_visible_rows() {
  auto top = std::max(0, get_top_line());
  auto last = std::uint64_t(last_visible_line());
  if (last < std::uint64_t(top)) {
    return;
  }
  repaint(0, top * cell_height(), get_width(), (int(last) - top + 1) * cell_height());
}

// ---------------------------------------------------------------------------
// view size

void TextArea::refresh_view_size() {
  // An edit rewinds the buffer's lazy line index to the last anchor before
  // the edit (TextBuffer::replace drops the anchors there), so
  // known_line_count() can momentarily fall below what we last advertised
  // even though the document did not shrink. Re-scan back to the previous
  // frontier first, so a keystroke that keeps the line count cannot shrink
  // the content height and force the pane to re-layout and repaint its whole
  // area. ensure_line(N) guarantees at least N+1 lines are known, so passing
  // last_notified_lines-1 restores the exact previous count; a deleted newline
  // simply stops at the (shorter) content end.
  if (this->last_notified_lines > 0) {
    this->buffer->ensure_line(std::uint64_t(this->last_notified_lines) - 1);
  }
  auto lines = this->buffer->known_line_count();
  auto line_height = cell_height();
  auto height = int(std::min<std::uint64_t>(lines, std::uint64_t(std::numeric_limits<int>::max() / line_height))) * line_height;
  auto width = int(std::min<std::int64_t>(std::int64_t(content_width()) * cell_width(), std::numeric_limits<int>::max()));
  if (this->line_wrap) {
    // A wrapped view is exactly the viewport's width; rounding it to whole
    // cells would make the view a few pixels narrower and re-layout every
    // paint.
    if (auto viewport = get_viewport()) {
      width = viewport->get_width();
    }
  }
  if (height != get_preferred_size().height or width != get_preferred_size().width or this->last_notified_lines != int64_t(lines)) {
    set_preferred_size(Dimension { width, std::max(1, height) });
    this->last_notified_lines = int64_t(lines);
    // Grow the viewport's content size immediately so scroll range and
    // clamps are right without waiting for the next layout pass, then ask
    // the pane (when there is one) to re-run its bar-visibility decision.
    if (auto viewport = get_viewport()) {
      viewport->set_view_size(std::max(1, width), std::max(1, height));
    }
    notify_window();
  }
}

int TextArea::content_width() {
  if (this->line_wrap) {
    return get_viewport() ? std::max(1, get_viewport()->get_width() / cell_width()) : 80;
  }
  if (this->max_line_width_stale) {
    this->max_line_width = measure_max_line_width();
    this->max_line_width_stale = false;
  }
  // One cell past the widest line: the caret at the end of that line sits in
  // a cell of its own, and the view is exactly as wide as its content --
  // without the extra cell the caret would be clipped away at the edge.
  return std::max(1, int(std::min<std::uint64_t>(this->max_line_width + 1, 1ull << 30)));
}

std::uint64_t TextArea::measure_line_cells(TextBuffer::LineRange const &range) const {
  auto offset = range.start;
  auto cell = std::uint64_t { 0 };
  while (offset < range.end) {
    auto window = this->buffer->read(offset, std::min<std::uint64_t>(4096, range.end - offset));
    auto base = offset;
    auto pos = std::size_t { 0 };
    while (pos < window.size()) {
      auto first = std::uint8_t(window[pos]);
      auto expected = std::size_t(util::utf8_sequence_length(first));
      if (window.size() - pos < expected) {
        break; // partial tail: leave it for the next window
      }
      auto code = char32_t { };
      auto len = std::size_t(util::utf8_char_decode(window.data() + pos, window.size() - pos, &code));

      // Skipped (no cell consumed): carriage returns and combining marks.
      if (code == '\r' or util::unicode::glyph_width(code) == 0) {
        pos += std::size_t(len);
        continue;
      }

      auto glyph = code;
      if (util::unicode::glyph_width(code) < 0) {
        glyph = '?';
      } else if (code == '\t') {
        glyph = ' '; // a tab is one cell in a plain viewer
      }
      auto glyph_width = util::unicode::glyph_width(glyph);
      if (glyph_width <= 0) {
        glyph = '?';
        glyph_width = 1;
      }
      cell += std::uint64_t(glyph_width);
      pos += std::size_t(len);
    }
    offset = base + pos;
    if (offset >= range.end or pos == 0) {
      break;
    }
  }
  return cell;
}

std::uint64_t TextArea::measure_max_line_width() const {
  auto total = this->buffer->scan_to_end();
  auto max = std::uint64_t { 0 };
  constexpr std::uint64_t CHUNK = 4096;
  for (std::uint64_t first = 0; first < total; first += CHUNK) {
    auto ranges = this->buffer->read_line_ranges(first, std::min(CHUNK, total - first));
    for (auto const &range : ranges) {
      max = std::max(max, measure_line_cells(range));
    }
  }
  return max;
}

void TextArea::grow_max_line_width(std::uint64_t line) {
  if (this->line_wrap or this->max_line_width_stale) {
    return; // the width is the viewport (wrap) or will be recomputed (stale)
  }
  // An edit rewinds the buffer's lazy line index to the anchor before the
  // edit (TextBuffer::replace drops the anchors there), so the edited line
  // may not be resolvable yet. ensure_line rescans from that anchor up to
  // the line -- cheap, since the anchor is just before the edit -- and makes
  // the range readable. Without it a mid-file edit never grows the content
  // width: the new cells are clipped outside the view and unreachable.
  this->buffer->ensure_line(line);
  auto ranges = this->buffer->read_line_ranges(line, 1);
  if (ranges.empty()) {
    return;
  }
  auto width = measure_line_cells(ranges[0]);
  if (width > this->max_line_width) {
    this->max_line_width = width;
  }
}

// ---------------------------------------------------------------------------
// painting

void TextArea::paint(Graphics &g) {
  auto cw = cell_width();
  auto ch = cell_height();
  auto width = columns();
  auto height = rows();
  if (width <= 0 or height <= 0) {
    return;
  }

  auto bg = get_background_color();
  auto fg = get_foreground_color();
  if (bg) {
    g.set_background_color(bg);
    g.fill_rect(0, 0, get_width(), get_height());
  }
  g.set_foreground_color(fg);

  // The area's coordinates are text cells; the graphics draws in the screen's
  // units. One conversion serves every draw below.
  auto draw_cell = [&](Char const &c, int cell, int row, std::optional<Attributes> const &attributes = std::nullopt) {
    g.draw_char(c, cell * cw, row * ch, attributes);
  };

  // The viewport clips horizontally when the view is scrolled: only the cells
  // [left, right) of each row are visible. Decoding and drawing the rest is
  // wasted work (a long line is otherwise read and decoded cell-by-cell up to
  // its whole natural width every frame).
  auto left = 0;
  auto right = width;
  if (auto viewport = get_viewport()) {
    left = std::max(0, viewport->get_view_position().x / cw);
    right = std::min(width, left + viewport->get_width() / cw);
  }

  // Only the rows inside the viewport are visible (this view is sized to the
  // whole content); painting them is all a frame needs.
  auto visible_rows = visible_row_count();

  // The rows below the last visible one may not be in the lazy line index
  // yet; make sure the whole visible span is resolvable before drawing.
  auto top = std::uint64_t(std::max(0, get_top_line()));
  auto wanted = top + std::uint64_t(std::max(1, visible_rows));
  if (not this->buffer->is_fully_scanned() and this->buffer->known_line_count() < wanted + 1) {
    this->buffer->ensure_line(wanted + 1);
  }
  refresh_view_size();

  auto bottom_is_message = not this->message.empty() or this->search_mode;
  auto data_rows = std::max(0, visible_rows - (bottom_is_message ? 1 : 0));
  // A view scrolled by a fraction of a row shows one more row, clipped at the
  // viewport's bottom edge.
  if (not bottom_is_message) {
    if (auto viewport = get_viewport(); viewport and viewport->get_view_position().y % ch != 0) {
      ++data_rows;
    }
  }

  // Resolve the visible rows in one pass over the content.
  auto ranges = this->buffer->read_line_ranges(top, std::uint64_t(std::max(0, data_rows)));

  // A column selection highlights whole cells [left, right) of every row it
  // spans (a zero-width block highlights nothing); a byte-range selection
  // highlights by byte offset instead.
  auto block = this->sel_block and this->sel_anchor != this->caret ? block_rect() : std::optional<BlockRect> { };

  // The occurrence highlight's text: the current word or selection, read
  // anew for every frame (one bounded read around the caret). Nothing has to
  // invalidate a cache, so the highlight follows typing and even buffer
  // edits made behind the area's back, and a frame that paints rows the text
  // does not occur in pays nothing beyond that one small read.
  auto occurrence = get_occurrence_text();
  auto occurrence_on = not occurrence.empty();

  // Whether the occurrence text matches the row bytes at `pos` of `window`
  // (`here` is the global byte offset of `pos`). A match near a window's end
  // is completed by a short read past it, so an occurrence is never missed at
  // a window boundary; only windows that reach the row's end can need that.
  auto matches_at = [&](std::string const &window, std::size_t pos, std::uint64_t here) {
    if (window[pos] != occurrence[0]) {
      return false;
    }
    if (occurrence.size() <= window.size() - pos) {
      return std::memcmp(window.data() + pos, occurrence.data(), occurrence.size()) == 0;
    }
    auto probe = this->buffer->read(here, occurrence.size());
    return probe.size() == occurrence.size() and std::memcmp(probe.data(), occurrence.data(), occurrence.size()) == 0;
  };

  for (auto row = 0; row < data_rows; ++row) {
    if (std::size_t(row) >= ranges.size()) {
      break;
    }
    auto &range = ranges[std::size_t(row)];
    auto line = top + std::uint64_t(row);
    auto row_in_block = block and line >= block->top and line <= block->bottom;

    // The view child of the viewport sits at (-view_position) and spans the
    // whole content (see Viewport::place_view), so file line `line` lives at
    // view row `line`; only that row intersects the viewport's clip.
    auto row_y = int(line);

    // Draw the row's visible content. Only the cells up to `width` are
    // decoded; long rows are read in bounded windows so a giant single line
    // does not force a whole-file copy per frame. A character that straddles
    // a window's end is left for the next window (only fully decoded bytes
    // advance the cursor), so UTF-8 boundaries are never cut.
    auto offset = range.start;
    auto cell = 0;
    // The end of the occurrence whose cells are being painted, as a byte
    // offset: occurrences (non-overlapping) are found in order, so one cursor
    // carries the highlight across the characters of a match. Reset per row
    // -- a match never spans a line break.
    auto occurrence_end = std::uint64_t { 0 };
    while (offset < range.end and cell < right) {
      auto want = bytes_for_cells(std::uint64_t(right) - std::uint64_t(cell));
      auto window = this->buffer->read(offset, std::min(want, range.end - offset));
      auto base = offset;
      auto pos = std::size_t(0);
      while (pos < window.size() and cell < right) {
        auto first = std::uint8_t(window[pos]);
        auto expected = std::size_t(util::utf8_sequence_length(first));
        if (window.size() - pos < expected) {
          break; // partial tail: leave it for the next window
        }
        auto code = char32_t { };
        auto len = std::size_t(util::utf8_char_decode(window.data() + pos, window.size() - pos, &code));

        // Skipped (no cell consumed): carriage returns and combining marks
        // (the cell terminal cannot attach a combining mark to the previous
        // glyph). Their bytes are consumed so offsets stay in step.
        if (code == '\r' or util::unicode::glyph_width(code) == 0) {
          pos += std::size_t(len);
          continue;
        }

        auto glyph = code;
        if (util::unicode::glyph_width(code) < 0) {
          // Control character (other than tab, handled below): show a
          // placeholder instead of letting it shift the terminal.
          glyph = '?';
        } else if (this->show_whitespace) {
          if (code == ' ') {
            glyph = 0xB7; // middle dot
          } else if (code == '\t') {
            glyph = 0xBB; // single-cell arrow-like glyph
          }
        } else if (code == '\t') {
          // A tab consumes one cell of space (no tab stops in a viewer).
          glyph = ' ';
        }
        auto glyph_width = util::unicode::glyph_width(glyph);
        if (glyph_width <= 0) {
          glyph = '?';
          glyph_width = 1;
        }

        // The occurrence highlight: the text is whole characters, so a
        // match starts only on a character boundary, and one byte compare at
        // the character's first byte rules out the common case. Cells of a
        // match already found keep the highlight, so a match is highlighted
        // whole even though it is only detected at its first character.
        auto here = base + pos;
        auto in_occurrence = false;
        if (occurrence_on) {
          if (here < occurrence_end) {
            in_occurrence = true;
          } else if (here + occurrence.size() <= range.end and matches_at(window, pos, here)) {
            occurrence_end = here + occurrence.size();
            in_occurrence = true;
          }
        }

        if (cell + glyph_width > right) {
          // A wide character would straddle the right edge; leave the last
          // cell blank instead of splitting the glyph, and stop the row.
          if (glyph_width == 2 and cell == right - 1) {
            draw_cell(Char(' '), cell, row_y);
          }
          cell = right;
          pos += std::size_t(len);
          break;
        }

        if (cell < left) {
          // Before the visible window: decode (to keep the byte offset in
          // step) but do not draw, so a horizontally scrolled long line does
          // not pay for drawing cells the viewport clips away.
          cell += glyph_width;
          pos += std::size_t(len);
          continue;
        }

        auto in_selection = row_in_block ? (cell >= block->left and cell < block->right) : is_selected(base + pos);
        auto in_match = is_match(base + pos);
        auto caret_here = this->caret >= base + pos and this->caret < base + pos + std::size_t(len);
        if (in_selection) {
          // Selected cells: Swing's JTextComponent selection colors.
          g.set_background_color(Color { 44, 62, 102 });
        } else if (in_match) {
          g.set_background_color(Color { 96, 62, 20 });
        } else if (in_occurrence) {
          g.set_background_color(OCCURRENCE_BACKGROUND);
        } else {
          g.set_background_color(bg);
        }
        draw_cell(Char(glyph), cell, row_y);
        if (caret_here and is_caret_showing()) {
          // The caret overwrites the cell it sits on: an inverse block by
          // default, an underline under the glyph in the UNDERLINE form.
          auto caret_attribute = this->caret_form == CaretForm::UNDERLINE ? Attribute::UNDERLINE : Attribute::INVERSE;
          draw_cell(Char(glyph), cell, row_y, caret_attribute);
        }
        cell += glyph_width;
        pos += std::size_t(len);
      }
      offset = base + pos; // skip only the fully decoded bytes
      if (offset >= range.end or pos == 0) {
        break;
      }
    }

    // A column block keeps its highlight over the cells past a short row's
    // text: paint the rest of the block's band as selected blanks. (The
    // glyphs inside the band were colored above; a row that was not fully
    // decoded was clipped at the right edge, where there is nothing left to
    // paint.) The pilcrow and the end-of-line caret below paint over these
    // blanks, as they paint over the glyphs.
    if (row_in_block and offset >= range.end) {
      auto from = std::max({ block->left, int(cell), left });
      auto to = std::min(block->right, right);
      if (from < to) {
        g.set_background_color(Color { 44, 62, 102 });
        for (auto blank = from; blank < to; ++blank) {
          draw_cell(Char(' '), blank, row_y);
        }
      }
    }

    // In Show Invisibles mode the line's terminating newline is drawn as a
    // visible symbol right after the text. `offset >= range.end` means the
    // whole line was decoded, so `cell` is its true width; the view reserves
    // one cell past the widest line for exactly this and the end-of-line
    // caret.
    //
    // The pilcrow (U+00B6), not the line-feed arrow (U+21B5): the arrow is
    // outside the Latin-1 block the other invisibles use (space = U+00B7,
    // tab = U+00BB), and Consolas -- the common Windows console font -- has
    // no glyph for it, so the console paints a box. The pilcrow is the
    // classic line-end mark (as in Notepad++'s show-all-characters) and is
    // present in every console font.
    if (this->show_whitespace and range.has_newline and offset >= range.end and cell >= left) {
      g.set_background_color(bg);
      draw_cell(Char(char32_t(0x00B6)), cell, row_y); // the pilcrow: line end
    }

    // The caret resting at the end of its line: show the cursor right after
    // the text (only when the line's end is inside the visible horizontal
    // window and the caret is not on a character of this row).
    if (int(this->caret_line) == int(line) and this->caret_cell >= left and this->caret_cell < right) {
      if (is_caret_showing() and (this->caret >= range.end or (this->caret <= range.start and range.start == range.end))) {
        g.set_background_color(bg);
        auto caret_attribute = this->caret_form == CaretForm::UNDERLINE ? Attribute::UNDERLINE : Attribute::INVERSE;
        draw_cell(Char(' '), this->caret_cell, row_y, caret_attribute);
      }
    }
  }

  if (bottom_is_message) {
    // The message/search row is the last *visible* row of the viewport (the
    // view row the viewport's bottom edge shows at this scroll position).
    auto row = int(top) + std::max(0, visible_rows - 1);
    auto text = this->search_mode
        ? (this->search_regexp ? "search [regexp]: " : "search: ") + this->search_pattern + "_"
        : this->message;
    if (int(text.size()) > width) {
      text.resize(std::size_t(width));
    }
    g.set_background_color(bg);
    g.set_foreground_color(Color { 240, 200, 90 });
    g.fill_rect(0, row * ch, width * cw, ch);
    g.draw_string(text, 0, row * ch);
    g.set_foreground_color(fg);
  }
}

}
