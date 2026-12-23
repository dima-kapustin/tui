#include <tui++/lookandfeel/TextAreaUI.h>

#include <tui++/Attributes.h>
#include <tui++/Graphics.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/SyntaxStyle.h>
#include <tui++/syntax/Syntax.h>
#include <tui++/util/unicode.h>
#include <tui++/util/utf-8.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <tuple>

namespace tui::laf {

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

}

// A key event is dispatched to windows, not to the focus owner, so the area
// listens on its window and takes the events while it holds the focus.
class TextAreaUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<TextArea> area;

public:
  explicit KeyForwarder(std::weak_ptr<TextArea> const &area) :
      area(area) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto area = this->area.lock();
    if (not area or KeyboardFocusManager::single->get_focus_owner() != area) {
      return;
    }
    if (auto ui = area->get_ui()) {
      ui->key_pressed(e);
    }
  }

  void key_typed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto area = this->area.lock();
    if (not area or KeyboardFocusManager::single->get_focus_owner() != area) {
      return;
    }
    if (auto ui = area->get_ui()) {
      ui->key_typed(e);
    }
  }
};

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher. Registered on the screen while
// the left button is down on the area; the dispatcher already delivers drag
// coordinates in the area's local space.
class TextAreaUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<TextArea> area;

public:
  explicit DragObserver(std::weak_ptr<TextArea> const &area) :
      area(area) {
  }

  void event_dispatched(Event &e) override {
    auto area = this->area.lock();
    if (not area) {
      // The area died while being dragged (window closed): stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != area) {
      return;
    }
    auto ui = area->get_ui();
    if (not ui) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      auto &mouse = static_cast<MouseDragEvent&>(e);
      ui->mouse_drag(mouse.x, mouse.y);
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      // The release ends the drag; drop the observer (the next press
      // registers it again).
      ui->mouse_release();
      ui->unregister_drag_observer();
    }
  }
};

TextAreaUI::~TextAreaUI() = default;

void TextAreaUI::install_ui(std::shared_ptr<Component> const &c) {
  this->area = static_cast<TextArea*>(c.get());
  // A theme nests the syntax palette under TextArea { Syntax { ... } }; the
  // area's own keys keep their names through the stripped scope lookup.
  c->set_client_property(LookAndFeel::SCOPE_PROPERTY, std::string("TextArea"));
  // The area paints its face and its highlight bands in the theme's text-area
  // colors; a program can override the face with set_background_color /
  // set_foreground_color.
  LookAndFeel::install_colors(c.get(), "TextArea.BackgroundColor", "TextArea.ForegroundColor");

  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<TextAreaUI>(weak_component, &TextAreaUI::mouse_pressed);
  this->mouse_clicked_listener = forward_to_ui<TextAreaUI>(weak_component, &TextAreaUI::mouse_clicked);
  this->focus_listener = forward_to_ui<TextAreaUI>(weak_component, &TextAreaUI::focus_changed);
  this->paste_listener = forward_to_ui<TextAreaUI>(weak_component, &TextAreaUI::pasted);
  this->area->add_listener(this->mouse_pressed_listener);
  this->area->add_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
  this->area->add_listener(this->focus_listener);
  this->area->add_listener(this->paste_listener);
  attach_to_window();
}

void TextAreaUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  detach_from_window();
  if (this->area) {
    this->area->remove_listener(this->paste_listener);
    this->area->remove_listener(this->focus_listener);
    this->area->remove_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
    this->area->remove_listener(this->mouse_pressed_listener);
  }
  this->area = nullptr;
  ComponentUI::uninstall_ui(c);
}

void TextAreaUI::attach_to_window() {
  if (not this->area) {
    return;
  }
  auto window = this->area->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<TextArea> { std::static_pointer_cast<TextArea>(this->area->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void TextAreaUI::detach_from_window() {
  cancel_drag();
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void TextAreaUI::mouse_pressed(MousePressEvent &e) {
  auto *area = this->area;
  if (not area) {
    return;
  }
  if (e.id == MousePressEvent::MOUSE_RELEASED) {
    // The release that the drag observer missed (e.g. the pointer left the
    // window, or the observer already ended on a routed release).
    mouse_release();
    return;
  }
  if (e.id != MousePressEvent::MOUSE_PRESSED) {
    return;
  }
  // The popup trigger opens the context menu (see TextPopupMenu); it is not
  // the area's own gesture, so the caret stays and the selection survives
  // for the menu's Cut and Copy rows.
  if (e.is_popup_trigger and area->get_component_popup_menu()) {
    return;
  }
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
  auto line = std::uint64_t(std::max(0, e.y) / area->cell_height());
  if (area->buffer->known_line_count() > line) {
    auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
    area->place_caret(area->cell_to_offset(line, std::max(0, e.x) / area->cell_width()), shift, is_column_modifier(e.modifiers));
    // The press starts a drag selection: the press left a fresh selection
    // anchor (or a block corner) at the click, and the drags extend it.
    this->mouse_dragging = true;
    this->mouse_drag_block = is_column_modifier(e.modifiers);
    register_drag_observer();
  }
  area->request_input_focus();
  e.consume();
}

void TextAreaUI::mouse_clicked(MouseClickEvent &e) {
  auto *area = this->area;
  if (not area or e.click_count < 2) {
    return;
  }
  auto line = std::uint64_t(std::max(0, e.y) / area->cell_height());
  if (area->buffer->known_line_count() <= line) {
    return;
  }

  // The classic click gestures of a text component (see TextField): a
  // double-click selects the word under the pointer -- or the run of
  // separators, when the click lands on one -- and a triple-click the whole
  // line. The press that precedes the click already placed the caret and left
  // a fresh selection anchor; the click lays the selection over it. A word
  // gesture always selects a byte range, even in the column-select mode: a
  // column is the shape of drags and Shift gestures, not of a word click.
  auto start = std::uint64_t { };
  auto end = std::uint64_t { };
  if (e.click_count >= 3) {
    auto ranges = area->buffer->read_line_ranges(line, 1);
    if (ranges.empty()) {
      return;
    }
    start = ranges[0].start;
    end = ranges[0].end;
  } else {
    std::tie(start, end) = area->word_bounds(line, std::max(0, e.x) / area->cell_width());
  }
  area->place_caret(start, false);
  area->place_caret(end, true);
  // The word gesture always lays a byte-range selection: extending from the
  // collapsed caret follows the column-select mode, which would turn the
  // word into a block, but a double-click means "this word", not "a column".
  area->sel_block = false;
  e.consume();
}

void TextAreaUI::focus_changed(FocusEvent &e) {
  if (this->area) {
    this->area->focus_changed(e.id == FocusEvent::FOCUS_GAINED);
  }
}

void TextAreaUI::pasted(PasteEvent &e) {
  // A bracketed paste is data, not keys: insert the whole block through the
  // normal edit path, newlines included. A read-only area ignores it.
  if (not this->area or this->area->readonly) {
    return;
  }
  this->area->insert_text(e.text);
  e.consume();
}

void TextAreaUI::mouse_drag(int x, int y) {
  auto *area = this->area;
  if (not area or not this->mouse_dragging) {
    return;
  }
  // A drag extends the selection from the press point (the anchor the press
  // left behind) to wherever the pointer went. The target row is clamped to
  // the content: a drag past the scanned frontier extends the lazy line
  // index, and one past the content end selects to the last line. The caret
  // is scrolled into view after every drag step, so dragging past the
  // viewport edge scrolls the pane behind the pointer.
  auto line = std::uint64_t(std::max(0, y) / area->cell_height());
  if (area->buffer->known_line_count() <= line) {
    area->buffer->ensure_line(line + 1);
  }
  if (area->buffer->known_line_count() <= line) {
    line = area->buffer->known_line_count() - 1;
  }
  area->place_caret(area->cell_to_offset(line, std::max(0, x) / area->cell_width()), true, this->mouse_drag_block or area->column_select_mode);
}

void TextAreaUI::mouse_release() {
  this->mouse_dragging = false;
}

void TextAreaUI::register_drag_observer() {
  if (not this->drag_observer and this->area) {
    this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<TextArea> { std::static_pointer_cast<TextArea>(this->area->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void TextAreaUI::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void TextAreaUI::cancel_drag() {
  unregister_drag_observer();
  this->mouse_dragging = false;
}

void TextAreaUI::key_pressed(KeyEvent &e) {
  auto *area = this->area;
  if (not area) {
    return;
  }
  auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  // A column gesture: Alt (the terminal reports Alt on arrow chords as
  // ALT_DOWN in CSI sequences) or Meta (mouse reports and some hosts encode
  // Alt as meta). Alt+Shift+arrow selects a column block; Alt+arrow alone
  // moves the caret and parks a block corner where it lands.
  auto column = is_column_modifier(e.modifiers);
  switch (e.get_key_code()) {
  case KeyEvent::VK_LEFT:
    if (not area->search_mode) {
      if (ctrl) {
        // Ctrl+Left: the start of the caret's line (like Home).
        area->place_caret(area->buffer->line_start(area->caret_line), shift, column);
      } else {
        auto offset = area->caret;
        area->move_caret_left(offset);
        area->place_caret(offset, shift, column); // Shift+Left extends the selection
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_RIGHT:
    if (not area->search_mode) {
      if (ctrl) {
        // Ctrl+Right: the end of the caret's line (like End): the byte
        // before its newline, or the content end when the line is the last
        // one.
        area->buffer->ensure_line(area->caret_line + 2);
        auto known = area->buffer->known_line_count();
        auto end = area->caret_line + 1 < known ? area->buffer->line_start(area->caret_line + 1) - 1 : area->buffer->length();
        area->place_caret(end, shift, column);
      } else {
        auto offset = area->caret;
        area->move_caret_right(offset);
        area->place_caret(offset, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_UP:
    if (not area->search_mode) {
      if (ctrl) {
        area->page(-1, shift, column); // Ctrl+Up pages up (like Page Up)
      } else {
        area->move_caret_line(-1, area->caret_cell, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_DOWN:
    if (not area->search_mode) {
      if (ctrl) {
        area->page(1, shift, column); // Ctrl+Down pages down (like Page Down)
      } else {
        area->move_caret_line(1, area->caret_cell, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_PAGE_UP:
    if (not area->search_mode) {
      area->page(-1, shift, column);
    }
    e.consume();
    break;
  case KeyEvent::VK_PAGE_DOWN:
    if (not area->search_mode) {
      area->page(1, shift, column);
    }
    e.consume();
    break;
  case KeyEvent::VK_HOME:
    if (not area->search_mode) {
      if (ctrl) {
        area->place_caret(0, shift, column);
      } else {
        area->place_caret(area->buffer->line_start(area->caret_line), shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_END:
    if (not area->search_mode) {
      if (ctrl) {
        // Ctrl+End: the very end of the content (a full scan of the lazy
        // line index is the price of knowing where that is).
        area->buffer->scan_to_end();
        area->refresh_view_size();
        area->place_caret(area->buffer->length(), shift, column);
      } else {
        // End of the text of the caret's line: the byte before its newline,
        // or the content end when the line is the last one. An empty final
        // line (after a trailing newline) is "its own end": the content end.
        area->buffer->ensure_line(area->caret_line + 2);
        auto known = area->buffer->known_line_count();
        auto end = area->caret_line + 1 < known ? area->buffer->line_start(area->caret_line + 1) - 1 : area->buffer->length();
        area->place_caret(end, shift, column);
      }
    }
    e.consume();
    break;
  case KeyEvent::VK_DELETE:
    if (area->search_mode) {
      if (not area->search_pattern.empty()) {
        area->search_pattern.pop_back();
      }
      area->repaint_message_row();
    } else {
      area->delete_forward(); // deletes the selection when there is one
    }
    e.consume();
    break;
  case KeyEvent::VK_BACK_SPACE:
    if (area->search_mode) {
      if (not area->search_pattern.empty()) {
        area->search_pattern.pop_back();
      }
      area->repaint_message_row();
    } else {
      area->delete_backward();
    }
    e.consume();
    break;
  case KeyEvent::VK_C:
    // Ctrl+C copies where the terminal delivers it as a key (see
    // Terminal::set_ctrl_c_as_key); Ctrl+Insert copies everywhere.
    if (ctrl) {
      area->copy();
      e.consume();
    }
    break;
  case KeyEvent::VK_INSERT:
    // Ctrl+Insert copies, Shift+Insert pastes (the Windows clipboard chords).
    // The host claims Ctrl+C by default, so Ctrl+Insert is the chord that
    // always arrives.
    if (ctrl) {
      area->copy();
      e.consume();
    } else if (shift) {
      area->paste();
      e.consume();
    }
    break;
  case KeyEvent::VK_ENTER:
    if (area->search_mode) {
      if (not area->search_pattern.empty()) {
        area->find_next(area->search_pattern, area->search_regexp, true);
      } else {
        area->message.clear();
      }
      area->search_mode = false;
      // The search entry row gives way to the file row beneath it, and the
      // document caret is drawn again.
      area->repaint_message_row();
      area->repaint_caret_cell();
    } else if (not ctrl) {
      area->insert_text("\n");
    }
    e.consume();
    break;
  case KeyEvent::VK_SPACE:
    // The terminal reports the space bar (like Enter and Tab) as a pressed
    // key, not a typed character, so it never reaches key_typed; insert it
    // here the way Enter is handled. In search mode the space goes into the
    // search entry (insert_text routes it there).
    area->insert_text(" ");
    e.consume();
    break;
  case KeyEvent::VK_TAB:
    // Same delivery as space: the parser reports Tab as a pressed key, so the
    // typed-character handler below never sees '\t'.
    area->insert_text("\t");
    e.consume();
    break;
  case KeyEvent::VK_ESCAPE:
    area->close_search_entry();
    e.consume();
    break;
  case KeyEvent::VK_F3:
    if (area->search_mode) {
      // F3 in the search entry: close it and jump to the next match of the
      // current pattern (repeat last search).
      area->search_mode = false;
      if (not area->search_pattern.empty()) {
        area->find_next(area->search_pattern, area->search_regexp, true);
      } else {
        area->message.clear();
        area->repaint_message_row();
        area->repaint_caret_cell();
      }
    } else {
      area->search_mode = true;
      area->search_pattern.clear();
      area->message.clear();
      area->repaint_message_row();
      // The document caret is not drawn while the search entry is edited.
      area->repaint_caret_cell();
    }
    e.consume();
    break;
  case KeyEvent::VK_F4:
    area->search_regexp = not area->search_regexp;
    area->show_message(std::string("regexp search ") + (area->search_regexp ? "on" : "off") + " (F3 to search)");
    e.consume();
    break;
  default:
    break;
  }
}

void TextAreaUI::key_typed(KeyEvent &e) {
  auto *area = this->area;
  if (not area) {
    return;
  }
  auto code = e.get_key_char().get_code();
  switch (code) {
  case '\t':
    area->insert_text("\t");
    e.consume();
    break;
  // Control characters arrive for Ctrl+letter chords (the console delivers
  // Ctrl+A as 0x01, Ctrl+V as 0x16, ...). Ctrl+C (0x03) arrives when the
  // terminal is configured with set_ctrl_c_as_key(true) (some terminals
  // deliver it as a typed character); the canonical Copy chord is Ctrl+Insert
  // (see VK_INSERT above). In search mode a paste goes into the search pattern
  // (insert_text) instead of the document.
  case 0x01: // Ctrl+A
    area->select_all();
    e.consume();
    break;
  case 0x03: // Ctrl+C
    area->copy();
    e.consume();
    break;
  case 0x16: // Ctrl+V
    area->paste();
    e.consume();
    break;
  case 0x18: // Ctrl+X
    area->cut();
    e.consume();
    break;
  case 0x19: // Ctrl+Y
    area->redo();
    e.consume();
    break;
  case 0x1A: // Ctrl+Z
    area->undo();
    e.consume();
    break;
  default:
    if (code >= 0x20 and code != 0x7F) {
      area->insert_text(util::to_utf8(code));
      e.consume();
    }
    break;
  }
}

void TextAreaUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto &area = *this->area;
  auto cw = area.cell_width();
  auto ch = area.cell_height();
  auto width = area.columns();
  auto height = area.rows();
  if (width <= 0 or height <= 0) {
    return;
  }

  auto bg = c->get_background_color();
  auto fg = c->get_foreground_color();
  if (bg) {
    g.set_background_color(bg);
    g.fill_rect(0, 0, area.get_width(), area.get_height());
  }
  g.set_foreground_color(fg);

  auto selection_background = LookAndFeel::get<Color>(c.get(), "TextArea.SelectionBackgroundColor", Color { 44, 62, 102 });
  auto match_background = LookAndFeel::get<Color>(c.get(), "TextArea.MatchBackgroundColor", Color { 96, 62, 20 });
  auto occurrence_background = LookAndFeel::get<Color>(c.get(), "TextArea.OccurrenceBackgroundColor", Color { 70, 56, 26 });
  auto message_foreground = LookAndFeel::get<Color>(c.get(), "TextArea.MessageForegroundColor", Color { 240, 200, 90 });

  // A token kind's theme style is resolved once per paint; a kind with no
  // value keeps the area's own foreground and background.
  auto token_styles = std::array<std::optional<SyntaxStyle>, std::size_t(syntax::TokenKind::PREPROCESSOR) + 1> { };
  auto token_style = [&](syntax::TokenKind kind) -> SyntaxStyle const & {
    auto &slot = token_styles[std::size_t(kind)];
    if (not slot) {
      slot = get_syntax_style(c.get(), kind);
    }
    return *slot;
  };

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
  if (auto viewport = area.get_viewport()) {
    left = std::max(0, viewport->get_view_position().x / cw);
    right = std::min(width, left + viewport->get_width() / cw);
  }

  // Only the rows inside the viewport are visible (this view is sized to the
  // whole content); painting them is all a frame needs.
  auto visible_rows = area.visible_row_count();

  // The rows below the last visible one may not be in the lazy line index
  // yet; make sure the whole visible span is resolvable before drawing.
  auto top = std::uint64_t(std::max(0, area.get_top_line()));
  auto wanted = top + std::uint64_t(std::max(1, visible_rows));
  if (not area.buffer->is_fully_scanned() and area.buffer->known_line_count() < wanted + 1) {
    area.buffer->ensure_line(wanted + 1);
  }
  area.refresh_view_size();

  auto bottom_is_message = not area.message.empty() or area.search_mode;
  auto data_rows = std::max(0, visible_rows - (bottom_is_message ? 1 : 0));
  // A view scrolled by a fraction of a row shows one more row, clipped at the
  // viewport's bottom edge.
  if (not bottom_is_message) {
    if (auto viewport = area.get_viewport(); viewport and viewport->get_view_position().y % ch != 0) {
      ++data_rows;
    }
  }

  // Resolve the visible rows in one pass over the content.
  auto ranges = area.buffer->read_line_ranges(top, std::uint64_t(std::max(0, data_rows)));

  // A column selection highlights whole cells [left, right) of every row it
  // spans (a zero-width block highlights nothing); a byte-range selection
  // highlights by byte offset instead.
  auto block = area.sel_block and area.sel_anchor != area.caret ? area.block_rect() : std::optional<TextArea::BlockRect> { };

  // The occurrence highlight's text: the current word or selection, read
  // anew for every frame (one bounded read around the caret). Nothing has to
  // invalidate a cache, so the highlight follows typing and even buffer
  // edits made behind the area's back, and a frame that paints rows the text
  // does not occur in pays nothing beyond that one small read.
  auto occurrence = area.get_occurrence_text();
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
    auto probe = area.buffer->read(here, occurrence.size());
    return probe.size() == occurrence.size() and std::memcmp(probe.data(), occurrence.data(), occurrence.size()) == 0;
  };

  // The visible rows' tokens: one vector reused across rows; the lexer's
  // per-line state lives in the area, which has seen the lines above them.
  auto tokens = std::vector<syntax::Token> { };

  for (auto row = 0; row < data_rows; ++row) {
    if (std::size_t(row) >= ranges.size()) {
      break;
    }
    auto &range = ranges[std::size_t(row)];
    auto line = top + std::uint64_t(row);
    auto row_in_block = block and line >= block->top and line <= block->bottom;

    // A line the highlighter classifies paints one token at a time. The text
    // is read once for the lexer; an overlong line stays plain.
    tokens.clear();
    if (area.highlighter and range.end >= range.start and range.end - range.start <= syntax::MAX_HIGHLIGHT_LINE) {
      auto text = area.buffer->read(range.start, range.end - range.start);
      area.tokenize_line(line, text, tokens);
    }
    auto token_cursor = std::size_t { 0 };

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
      auto window = area.buffer->read(offset, std::min(want, range.end - offset));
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
        auto cluster = util::cluster_at(window, pos);
        auto one_cell = false;

        // Skipped (no cell consumed): carriage returns and combining marks
        // (the cell terminal cannot attach a combining mark to the previous
        // glyph). Their bytes are consumed so offsets stay in step.
        if (code == '\r' or util::unicode::glyph_width(code) == 0) {
          pos += std::size_t(len);
          continue;
        }

        auto glyph = code;
        if (util::unicode::glyph_width(code) < 0 and code != '\t') {
          // Control character (a tab is one cell, handled below): show a
          // placeholder instead of letting it shift the terminal.
          glyph = '?';
          one_cell = true;
        } else if (area.show_whitespace) {
          if (code == ' ') {
            glyph = 0xB7; // middle dot
            one_cell = true;
          } else if (code == '\t') {
            glyph = 0xBB; // single-cell arrow-like glyph
            one_cell = true;
          }
        } else if (code == '\t') {
          // A tab consumes one cell of space (no tab stops in a viewer).
          glyph = ' ';
          one_cell = true;
        }
        auto advance = one_cell ? std::size_t(len) : cluster.length;
        if (advance == 0) {
          pos += 1;
          continue;
        }
        auto cluster_text = one_cell ? std::string(1, char(glyph)) : std::string(window.substr(pos, advance));
        auto glyph_width = one_cell ? 1 : cluster.width;
        if (glyph_width <= 0) {
          glyph = '?';
          glyph_width = 1;
          one_cell = true;
          advance = std::size_t(len);
          cluster_text = "?";
        }

        // The occurrence highlight: the text is whole characters, so a
        // match starts only on a character boundary, and one byte compare at
        // the character's first byte rules out the common case. Cells of a
        // match already found keep the highlight, so a match is highlighted
        // whole even though it is only detected at its first character.
        auto here = base + pos;

        // The token covering this character: tokens are ordered and do not
        // overlap, so one cursor carries the classification across the row.
        auto line_offset = std::size_t(here - range.start);
        while (token_cursor < tokens.size() and std::size_t(tokens[token_cursor].offset + tokens[token_cursor].length) <= line_offset) {
          ++token_cursor;
        }
        auto const *style = token_cursor < tokens.size() and std::size_t(tokens[token_cursor].offset) <= line_offset
            ? &token_style(tokens[token_cursor].kind)
            : nullptr;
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
          pos += advance;
          break;
        }

        if (cell < left) {
          // Before the visible window: decode (to keep the byte offset in
          // step) but do not draw, so a horizontally scrolled long line does
          // not pay for drawing cells the viewport clips away.
          cell += glyph_width;
          pos += advance;
          continue;
        }

        auto in_selection = row_in_block ? (cell >= block->left and cell < block->right) : area.is_selected(base + pos);
        auto in_match = area.is_match(base + pos);
        auto caret_here = area.caret >= base + pos and area.caret < base + pos + std::uint64_t(advance);
        if (in_selection) {
          // Selected cells use the selection background.
          g.set_background_color(selection_background);
        } else if (in_match) {
          g.set_background_color(match_background);
        } else if (in_occurrence) {
          g.set_background_color(occurrence_background);
        } else if (style and style->background) {
          g.set_background_color(*style->background);
        } else {
          g.set_background_color(bg);
        }
        // A token's colour and style sit over the area's own, while the bands
        // above still win the background so a selection stays readable.
        auto attributes = style ? style->attributes : Attributes { };
        g.set_foreground_color(style and style->foreground ? style->foreground : fg);
        if (one_cell) {
          draw_cell(Char(glyph), cell, row_y, attributes);
        } else {
          g.draw_string(cluster_text, cell * cw, row_y * ch, attributes);
        }
        if (caret_here and area.is_caret_showing()) {
          // The caret overwrites the cell run it sits on: an inverse block by
          // default, an underline under the glyph in the UNDERLINE form.
          auto caret_attribute = area.caret_form == TextArea::CaretForm::UNDERLINE ? Attribute::UNDERLINE : Attribute::INVERSE;
          if (one_cell) {
            draw_cell(Char(glyph), cell, row_y, attributes | caret_attribute);
          } else {
            g.draw_string(cluster_text, cell * cw, row_y * ch, attributes | caret_attribute);
          }
        }
        cell += glyph_width;
        pos += advance;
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
        g.set_background_color(selection_background);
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
    if (area.show_whitespace and range.has_newline and offset >= range.end and cell >= left) {
      g.set_background_color(bg);
      draw_cell(Char(char32_t(0x00B6)), cell, row_y); // the pilcrow: line end
    }

    // The caret resting at the end of its line: show the cursor right after
    // the text (only when the line's end is inside the visible horizontal
    // window and the caret is not on a character of this row).
    if (int(area.caret_line) == int(line) and area.caret_cell >= left and area.caret_cell < right) {
      if (area.is_caret_showing() and (area.caret >= range.end or (area.caret <= range.start and range.start == range.end))) {
        g.set_background_color(bg);
        auto caret_attribute = area.caret_form == TextArea::CaretForm::UNDERLINE ? Attribute::UNDERLINE : Attribute::INVERSE;
        draw_cell(Char(' '), area.caret_cell, row_y, caret_attribute);
      }
    }
  }

  // The placeholder hint: an empty buffer shows it on the first row. The row
  // loop above has already painted the end-of-line caret as a blank; the hint
  // is drawn over it and the caret is restored over the hint's first glyph, so
  // the caret at offset 0 stays visible the way the text field's does.
  if (area.buffer->length() == 0 and not area.placeholder.empty()) {
    auto hint_color = LookAndFeel::get<std::optional<Color>>(c.get(), "TextArea.PlaceholderForegroundColor", std::nullopt).value_or(fg.value_or(Color { 0x80, 0x80, 0x80 }));
    g.set_background_color(bg);
    g.set_foreground_color(hint_color);
    auto first_glyph = char32_t(' ');
    auto cell = 0;
    for (auto pos = std::size_t { 0 }; pos < area.placeholder.size() and cell < right;) {
      auto code = char32_t { };
      auto len = std::size_t(util::utf8_char_decode(area.placeholder.data() + pos, area.placeholder.size() - pos, &code));
      auto cluster = util::cluster_at(area.placeholder, pos);
      auto glyph = code;
      auto one_cell = false;
      if (code == '\t') {
        glyph = ' ';
        one_cell = true;
      } else if (util::unicode::glyph_width(code) < 0) {
        glyph = '?';
        one_cell = true;
      }
      auto glyph_width = one_cell ? 1 : cluster.width;
      auto advance = one_cell ? std::size_t(len) : cluster.length;
      if (glyph_width <= 0) {
        glyph = '?';
        glyph_width = 1;
        one_cell = true;
        advance = std::size_t(len);
      }
      if (cell == 0) {
        first_glyph = glyph;
      }
      if (cell + glyph_width > right) {
        break;
      }
      if (cell >= left) {
        if (one_cell) {
          draw_cell(Char(glyph), cell, 0);
        } else {
          g.draw_string(area.placeholder.substr(pos, advance), cell * cw, 0);
        }
      }
      cell += glyph_width;
      pos += advance;
    }
    if (area.is_caret_showing() and area.caret_cell >= left and area.caret_cell < right) {
      auto caret_attribute = area.caret_form == TextArea::CaretForm::UNDERLINE ? Attribute::UNDERLINE : Attribute::INVERSE;
      draw_cell(Char(first_glyph), area.caret_cell, 0, caret_attribute);
    }
  }

  if (bottom_is_message) {
    // The message/search row is the last *visible* row of the viewport (the
    // view row the viewport's bottom edge shows at this scroll position).
    auto row = int(top) + std::max(0, visible_rows - 1);
    auto text = area.search_mode
        ? (area.search_regexp ? "search [regexp]: " : "search: ") + area.search_pattern + "_"
        : area.message;
    if (int(text.size()) > width) {
      text.resize(std::size_t(width));
    }
    g.set_background_color(bg);
    g.set_foreground_color(message_foreground);
    g.fill_rect(0, row * ch, width * cw, ch);
    g.draw_string(text, 0, row * ch);
    g.set_foreground_color(fg);
  }
}

}
