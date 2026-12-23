#include <tui++/TextField.h>

#include <tui++/Clipboard.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/TextPopupMenu.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TextFieldUI.h>
#include <tui++/util/utf-8.h>

#include <algorithm>
#include <cstdint>

namespace tui {

namespace {

// The caret's default blink rate: 530 ms, the same as TextArea's.
constexpr auto DEFAULT_BLINK_RATE = std::chrono::milliseconds { 530 };

// The most undoable steps a field keeps; each one is a whole-line snapshot.
constexpr size_t MAX_UNDO_STEPS = 100;

// The paste of a multi-line text into a single-line field: the line breaks
// are flattened to spaces; a space keeps the run's words apart, the way a
// "paste as text" of a wrapped paragraph reads. A CRLF pair collapses into its
// single space. CR and LF are ASCII, so the multi-byte sequences pass through
// unchanged.
std::string single_line(std::string_view text) {
  auto result = std::string { };
  result.reserve(text.size());
  for (auto i = std::size_t { 0 }; i < text.size(); ++i) {
    auto byte = text[i];
    if (byte == '\r') {
      if (i + 1 < text.size() and text[i + 1] == '\n') {
        ++i;
      }
      result.push_back(' ');
    } else if (byte == '\n') {
      result.push_back(' ');
    } else {
      result.push_back(byte);
    }
  }
  return result;
}

// A UTF-8 continuation byte (10xxxxxx): walking back over these reaches the
// lead byte of the character that contains a byte offset.
bool is_utf8_continuation(char byte) {
  return (std::uint8_t(byte) & 0xC0) == 0x80;
}

// The byte offset of the character containing `index`, snapped back to its
// lead byte; the content end when `index` is past it.
std::size_t char_start(std::string_view text, std::size_t index) {
  if (index >= text.size()) {
    return text.size();
  }
  while (index > 0 and is_utf8_continuation(text[index])) {
    --index;
  }
  return index;
}

// The byte offset just past the character at `index`, capped at the content
// end. A malformed or incomplete sequence advances by the bytes available.
std::size_t char_end(std::string_view text, std::size_t index) {
  if (index >= text.size()) {
    return text.size();
  }
  return index + std::size_t(util::utf8_char_length(text.data() + index, text.size() - index));
}

// The byte offset of the character before `index`; a mid-character index
// yields the start of the character that contains it.
std::size_t previous_character(std::string_view text, std::size_t index) {
  index = std::min(index, text.size());
  if (index == 0) {
    return 0;
  }
  --index;
  while (index > 0 and is_utf8_continuation(text[index])) {
    --index;
  }
  return index;
}

// Drops bytes that do not form a valid UTF-8 sequence and writes every
// accepted code point in its shortest form. The caret and selection can then
// assume every byte offset is on a character boundary.
std::string valid_utf8(std::string_view text) {
  auto result = std::string { };
  result.reserve(text.size());
  for (auto i = std::size_t { 0 }; i < text.size();) {
    auto code = char32_t { };
    auto length = util::mb_to_c32(text.data() + i, text.size() - i, &code);
    auto valid = length > 0 and code != 0 and code <= 0x10FFFF //
        and (code < 0xD800 or code > 0xDFFF);
    for (auto k = 1; valid and k < length; ++k) {
      valid = (std::uint8_t(text[i + std::size_t(k)]) & 0xC0) == 0x80;
    }
    if (valid) {
      char bytes[4] { };
      auto encoded = util::c32_to_mb(code, bytes, bytes + 4);
      result.append(bytes, encoded);
      i += std::size_t(length);
    } else {
      ++i;
    }
  }
  return result;
}

} // namespace

// Decodes the character at `index` and returns its byte length. A zero code
// point (NUL or a decoder failure) renders as a placeholder.
char32_t TextField::code_at(std::string_view text, std::size_t index, std::size_t &length) {
  auto code = char32_t { };
  length = std::size_t(util::utf8_char_decode(text.data() + index, text.size() - index, &code));
  return code == 0 ? '?' : code;
}

char32_t TextField::code_at(std::string_view text, std::size_t index) {
  auto length = std::size_t { };
  return code_at(text, index, length);
}

// ---- construction ----------------------------------------------------------

TextField::TextField() {
  set_name("text field");
}

TextField::TextField(std::string_view text) {
  set_name("text field");
  this->text = valid_utf8(text);
  // The caret starts at the document's beginning, as set_text leaves it.
}

TextField::TextField(int columns) :
    columns(columns) {
  set_name("text field");
}

TextField::TextField(std::string_view text, int columns) :
    columns(columns) {
  set_name("text field");
  this->text = valid_utf8(text);
}

TextField::~TextField() {
  this->blink_timer.stop();
}

void TextField::update_ui() {
  base::update_ui();
  update_preferred_size();
}

std::shared_ptr<laf::TextFieldUI> TextField::get_ui() const {
  return std::static_pointer_cast<laf::TextFieldUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> TextField::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void TextField::init() {
  base::init();

  // The standard text popup of a text component: the editing and clipboard
  // commands over a menu the popup trigger opens (see TextPopupMenu). A program
  // replaces it by setting its own component popup menu.
  set_component_popup_menu(create_text_popup_menu(std::dynamic_pointer_cast<TextComponent>(shared_from_this())));

  update_preferred_size();
}

void TextField::add_notify() {
  if (auto ui = get_ui()) {
    ui->attach_to_window();
  }
  base::add_notify();
}

void TextField::remove_notify() {
  if (auto ui = get_ui()) {
    ui->detach_from_window();
  }
  base::remove_notify();
}

void TextField::request_input_focus() {
  request_focus(FocusEvent::Cause::ACTIVATION);
}

// ---- content ---------------------------------------------------------------

std::string const& TextField::get_text() const {
  return this->text;
}

void TextField::set_text(std::string_view text) {
  // valid_utf8 builds a new string before the assignment, so a view into this
  // field's own content through get_text() is safe.
  this->text = valid_utf8(text);
  // set_text replaces the document and leaves the caret at its start (the view
  // shows the text from the beginning); a program that wants to continue from
  // elsewhere sets the caret explicitly. The undo history is cleared: replacing
  // the text is not an undoable edit.
  this->dot = this->mark = 0;
  this->undo_stack.clear();
  this->redo_stack.clear();
  restart_caret_blink();
  notify_change();
}

std::string const &TextField::get_placeholder() const {
  return this->placeholder;
}

void TextField::set_placeholder(std::string_view placeholder) {
  // valid_utf8 builds a new string before the assignment, so a view into this
  // field's own hint is safe.
  auto value = valid_utf8(single_line(placeholder));
  if (this->placeholder != value) {
    this->placeholder = std::move(value);
    repaint();
  }
}

void TextField::set_columns(int columns) {
  if (this->columns != columns) {
    this->columns = columns;
    update_preferred_size();
  }
}

void TextField::set_editable(bool value) {
  if (this->editable != value) {
    this->editable = value;
    // A read-only field keeps its caret and its selection (a non-editable text
    // component still selects and copies); only the editing commands refuse to
    // change the content.
    repaint();
  }
}

void TextField::set_horizontal_alignment(HorizontalAlignment alignment) {
  if (this->horizontal_alignment != alignment) {
    this->horizontal_alignment = alignment;
    repaint();
  }
}

// ---- caret and selection ----------------------------------------------------

std::size_t TextField::get_selection_start() const {
  return std::min(this->dot, this->mark);
}

std::size_t TextField::get_selection_end() const {
  return std::max(this->dot, this->mark);
}

void TextField::set_caret_position(std::size_t position) {
  move_dot(position, false);
}

void TextField::move_caret_position(std::size_t position) {
  move_dot(position, true);
}

void TextField::select(std::size_t start, std::size_t end) {
  auto size = this->text.size();
  start = char_start(this->text, std::min(start, size));
  end = char_start(this->text, std::min(end, size));
  this->dot = end;
  this->mark = start;
  restart_caret_blink();
  repaint();
}

void TextField::select_all() {
  select(0, this->text.size());
}

void TextField::replace_selection(std::string const &text) {
  // valid_utf8 builds a new string before the edit, so a reference to the
  // field's own get_text() content is safe.
  replace_range(get_selection_start(), get_selection_end(), valid_utf8(text));
}

void TextField::set_caret_visible(bool value) {
  if (this->caret_visible != value) {
    this->caret_visible = value;
    if (value) {
      restart_caret_blink();
    } else {
      this->blink_timer.stop();
      this->caret_on = true;
      repaint();
    }
  }
}

void TextField::set_caret_blink_rate(std::chrono::milliseconds rate) {
  if (this->caret_blink_rate != rate) {
    this->caret_blink_rate = rate;
    if (rate > std::chrono::milliseconds::zero() and is_focused_owner() and this->caret_visible) {
      this->blink_timer.set_period(rate);
      this->blink_timer.start();
    } else {
      this->blink_timer.stop();
      this->caret_on = true;
      repaint();
    }
  }
}

// ---- clipboard and undo ------------------------------------------------------

void TextField::copy() {
  if (not has_selection()) {
    return;
  }
  Clipboard::set_text(this->text.substr(get_selection_start(), get_selection_end() - get_selection_start()));
}

void TextField::cut() {
  if (not this->editable or not has_selection()) {
    return;
  }
  copy();
  replace_range(get_selection_start(), get_selection_end(), { });
}

void TextField::paste() {
  if (not this->editable or not Clipboard::has_text()) {
    return;
  }
  paste_text(Clipboard::get_text());
}

void TextField::undo() {
  if (this->undo_stack.empty()) {
    return;
  }
  this->redo_stack.push_back(Snapshot { this->text, this->dot, this->mark });
  auto snapshot = this->undo_stack.back();
  this->undo_stack.pop_back();
  restore(snapshot);
}

void TextField::redo() {
  if (this->redo_stack.empty()) {
    return;
  }
  this->undo_stack.push_back(Snapshot { this->text, this->dot, this->mark });
  auto snapshot = this->redo_stack.back();
  this->redo_stack.pop_back();
  restore(snapshot);
}

void TextField::post_action_event() {
  auto modifiers = InputEvent::Modifiers { };
  auto when = screen.get_event_queue().get_most_recent_event_time();
  if (auto current = screen.get_event_queue().get_current_event()) {
    if (auto input_event = std::dynamic_pointer_cast<InputEvent>(current)) {
      modifiers = input_event->modifiers;
    } else if (auto action_event = std::dynamic_pointer_cast<ActionEvent>(current)) {
      modifiers = action_event->modifiers;
    }
  }
  fire_event<ActionEvent>(shared_from_this(), this->text, modifiers, when);
}

void TextField::set_editing_focus(bool value) {
  if (this->editing_focus != value) {
    this->editing_focus = value;
    if (value) {
      restart_caret_blink();
    } else {
      this->blink_timer.stop();
      this->caret_on = true;
      repaint();
    }
  }
}

// ---- edits -------------------------------------------------------------------

void TextField::paste_text(std::string_view text) {
  replace_range(get_selection_start(), get_selection_end(), valid_utf8(single_line(text)));
}

void TextField::replace_range(std::size_t start, std::size_t end, std::string_view inserted) {
  auto size = this->text.size();
  start = char_start(this->text, std::min(start, size));
  end = char_start(this->text, std::min(end, size));
  if (start > end) {
    std::swap(start, end);
  }

  push_undo();
  this->text.replace(start, end - start, inserted);
  this->dot = this->mark = start + inserted.size();
  restart_caret_blink();
  notify_change();
}

void TextField::insert_typed(char32_t code) {
  if (code == 0 or code > 0x10FFFF or (code >= 0xD800 and code <= 0xDFFF)) {
    return;
  }
  replace_range(get_selection_start(), get_selection_end(), util::to_utf8(code));
}

void TextField::delete_backward(bool word) {
  if (has_selection()) {
    replace_range(get_selection_start(), get_selection_end(), { });
    return;
  }
  if (this->dot == 0) {
    return;
  }
  auto start = word ? previous_word_boundary(this->dot) : previous_character(this->text, this->dot);
  replace_range(start, this->dot, { });
}

void TextField::delete_forward(bool word) {
  if (has_selection()) {
    replace_range(get_selection_start(), get_selection_end(), { });
    return;
  }
  if (this->dot >= this->text.size()) {
    return;
  }
  auto end = word ? next_word_boundary(this->dot) : char_end(this->text, this->dot);
  replace_range(this->dot, end, { });
}

void TextField::delete_forward() {
  delete_forward(false);
}

Point TextField::get_popup_menu_location() const {
  // The caret's cell in the field's own coordinates (the content is scrolled
  // under the field, so the view offset comes off), where the popup for the
  // keyboard trigger anchors.
  return { content_left() + cells_before(this->dot) - view_offset(), 0 };
}

void TextField::push_undo() {
  this->undo_stack.push_back(Snapshot { this->text, this->dot, this->mark });
  if (this->undo_stack.size() > MAX_UNDO_STEPS) {
    this->undo_stack.erase(this->undo_stack.begin());
  }
  this->redo_stack.clear();
}

void TextField::restore(Snapshot const &snapshot) {
  this->text = snapshot.text;
  this->dot = std::min(snapshot.dot, this->text.size());
  this->mark = std::min(snapshot.mark, this->text.size());
  restart_caret_blink();
  notify_change();
}

// ---- commands ------------------------------------------------------------------

void TextField::move_dot(std::size_t position, bool extend) {
  position = char_start(this->text, std::min(position, this->text.size()));
  if (not extend) {
    this->mark = position;
  } else if (not has_selection()) {
    // The first Shift-move anchors the selection at the old caret.
    this->mark = this->dot;
  }
  this->dot = position;
  restart_caret_blink();
  repaint();
}

void TextField::move_dot_arrow(int direction, bool extend, bool word) {
  if (not extend and has_selection()) {
    // A plain arrow collapses the selection to its near edge instead of
    // stepping over it (the classic behavior of every text field).
    move_dot(direction < 0 ? get_selection_start() : get_selection_end(), false);
    return;
  }

  auto position = this->dot;
  if (direction < 0) {
    position = word ? previous_word_boundary(position) : previous_character(this->text, position);
  } else {
    position = word ? next_word_boundary(position) : char_end(this->text, position);
  }
  move_dot(position, extend);
}

void TextField::move_dot_home(bool extend) {
  if (not extend and has_selection()) {
    move_dot(get_selection_start(), false);
    return;
  }
  move_dot(0, extend);
}

void TextField::move_dot_end(bool extend) {
  if (not extend and has_selection()) {
    move_dot(get_selection_end(), false);
    return;
  }
  move_dot(this->text.size(), extend);
}

// ---- word boundaries -----------------------------------------------------------

bool TextField::is_word_char(char32_t code) {
  return code == '_' //
      or (code >= '0' and code <= '9') //
      or (code >= 'A' and code <= 'Z') //
      or (code >= 'a' and code <= 'z') //
      or code >= 0x80; // letters of the other scripts count as word content
}

std::size_t TextField::previous_word_boundary(std::size_t from) const {
  auto i = char_start(this->text, std::min(from, this->text.size()));
  while (i > 0) {
    auto start = previous_character(this->text, i);
    if (is_word_char(code_at(this->text, start))) {
      break;
    }
    i = start;
  }
  while (i > 0) {
    auto start = previous_character(this->text, i);
    if (not is_word_char(code_at(this->text, start))) {
      break;
    }
    i = start;
  }
  return i;
}

std::size_t TextField::next_word_boundary(std::size_t from) const {
  auto size = this->text.size();
  auto i = char_start(this->text, std::min(from, size));
  auto skip = [&](bool word) {
    while (i < size) {
      auto length = std::size_t { };
      if (is_word_char(code_at(this->text, i, length)) != word) {
        break;
      }
      i += length;
    }
  };
  if (i < size and is_word_char(code_at(this->text, i))) {
    // Inside a word: its end is the next stop.
    skip(true);
  } else {
    // Between words: step over the separators, then past the next word.
    skip(false);
    skip(true);
  }
  return i;
}

void TextField::select_word_at(std::size_t index) {
  auto size = this->text.size();
  if (size == 0) {
    return;
  }
  index = index >= size ? char_start(this->text, size - 1) : char_start(this->text, index);
  // The clicked cell's character decides: a word selects the word, a
  // separator selects the run of separators around it.
  auto length = std::size_t { };
  auto word = is_word_char(code_at(this->text, index, length));
  auto start = index;
  while (start > 0) {
    auto previous = previous_character(this->text, start);
    if (is_word_char(code_at(this->text, previous)) != word) {
      break;
    }
    start = previous;
  }
  auto end = index + length;
  while (end < size) {
    auto next_length = std::size_t { };
    if (is_word_char(code_at(this->text, end, next_length)) != word) {
      break;
    }
    end += next_length;
  }
  select(start, end);
}

// ---- geometry -------------------------------------------------------------------

int TextField::content_left() const {
  auto insets = get_insets();
  auto margin = laf::LookAndFeel::get<Insets>(this, "TextField.Margin", Insets { 0, 1, 0, 1 });
  return insets.left + margin.left;
}

int TextField::content_width() const {
  auto insets = get_insets();
  auto margin = laf::LookAndFeel::get<Insets>(this, "TextField.Margin", Insets { 0, 1, 0, 1 });
  return get_width() - insets.left - margin.left - margin.right - insets.right;
}

int TextField::cells_before(std::size_t index) const {
  auto metrics = screen.get_text_metrics();
  auto unit = metrics->get_char_width('M');
  auto limit = char_start(this->text, std::min(index, this->text.size()));
  auto cells = 0;
  for (auto offset = std::size_t { 0 }; offset < limit;) {
    auto cluster = util::cluster_at(this->text, offset);
    if (cluster.length == 0) {
      break;
    }
    cells += cluster.width * unit;
    offset += cluster.length;
  }
  return cells;
}

int TextField::view_offset() const {
  auto visible = content_width();
  if (visible <= 0) {
    return 0;
  }
  if (cells_before(this->text.size()) <= visible) {
    return 0; // the whole text fits: nothing to scroll
  }
  // Keep the caret visible: the caret's cell must lie inside the window, so a
  // caret past the right edge scrolls the text left by exactly that much.
  auto caret = cells_before(this->dot);
  if (caret >= visible) {
    return caret - visible + 1;
  }
  return 0;
}

int TextField::alignment_offset() const {
  return alignment_offset(cells_before(this->text.size()));
}

int TextField::alignment_offset(int width) const {
  auto visible = content_width();
  if (visible <= 0 or width >= visible) {
    return 0; // alignment only applies while the content is narrower than the field
  }
  switch (this->horizontal_alignment) {
  case CENTER:
    return (visible - width) / 2;
  case TRAILING:
    return visible - width;
  default:
    return 0;
  }
}

std::size_t TextField::index_at(int x) const {
  auto unit = screen.get_text_metrics()->get_char_width('M');
  // The cell of the first glyph: the content origin, offset by the alignment
  // shift and the horizontal scroll (the inverse of the paint mapping).
  auto cell = content_left() + alignment_offset() - view_offset();
  for (auto offset = std::size_t { 0 }; offset < this->text.size();) {
    auto cluster = util::cluster_at(this->text, offset);
    if (cluster.length == 0) {
      break;
    }
    auto width = cluster.width * unit;
    if (x < cell + (width + 1) / 2) {
      return offset; // the click is on the glyph's left half: the caret goes before it
    }
    cell += width;
    offset += cluster.length;
  }
  return this->text.size();
}

// ---- state --------------------------------------------------------------------

void TextField::notify_change() {
  update_preferred_size();
  repaint();
  fire_event<ChangeEvent>(shared_from_this());
}

void TextField::update_preferred_size() {
  auto metrics = screen.get_text_metrics();
  auto insets = get_insets();
  auto margin = laf::LookAndFeel::get<Insets>(this, "TextField.Margin", Insets { 0, 1, 0, 1 });
  auto cell = metrics->get_char_width(char32_t('M'));

  // The columns set the preferred width; without them the field sizes to its
  // content (never smaller than one cell, so an empty field stays visible).
  auto cells = std::max(this->columns > 0 ? this->columns : cells_before(this->text.size()), 1);
  auto width = insets.left + margin.left + cells * cell + margin.right + insets.right;
  auto height = insets.top + margin.top + metrics->get_line_height() + margin.bottom + insets.bottom;
  set_preferred_size(Dimension { width, height });
}

bool TextField::is_focused_owner() const {
  return is_focus_owner() or this->editing_focus;
}

bool TextField::is_caret_showing() const {
  return this->caret_visible and is_focused_owner() and screen.is_terminal_focused()
         and (this->caret_blink_rate <= std::chrono::milliseconds::zero() or this->caret_on);
}

void TextField::restart_caret_blink() {
  this->caret_on = true;
  if (this->caret_blink_rate > std::chrono::milliseconds::zero() and is_focused_owner() and this->caret_visible
      and screen.is_terminal_focused()) {
    this->blink_timer.start();
  }
  repaint();
}

void TextField::blink_tick() {
  if (not screen.is_terminal_focused()) {
    // The whole terminal is inactive: nothing on screen is being watched.
    return;
  }
  if (is_focused_owner() and this->caret_visible and is_showing()) {
    this->caret_on = not this->caret_on;
    repaint();
  }
}

void TextField::focus_changed(bool gained) {
  if (gained) {
    restart_caret_blink();
  } else {
    this->blink_timer.stop();
    this->caret_on = true;
    repaint();
  }
}

}
