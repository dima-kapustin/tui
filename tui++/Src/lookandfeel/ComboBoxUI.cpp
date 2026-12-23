#include <tui++/lookandfeel/ComboBoxUI.h>

#include <tui++/CharIterator.h>
#include <tui++/ComboBox.h>
#include <tui++/ComboBoxModel.h>
#include <tui++/ComboBoxPopup.h>
#include <tui++/DropDownButton.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/TextField.h>
#include <tui++/Window.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/util/utf-8.h>

#include <algorithm>

namespace tui::laf {

namespace {

constexpr auto TYPE_AHEAD_DELAY = std::chrono::milliseconds(800);

// A character the editor accepts: plain (optionally shifted) printable
// characters; Ctrl/Alt/Meta chords belong to action maps.
bool is_printable(KeyEvent const &e) {
  if (e.modifiers & (InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return false;
  }
  auto code = e.get_key_char().get_code();
  return code >= 0x20 and code != 0x7f and code <= 0x10FFFF //
      and (code < 0xD800 or code > 0xDFFF);
}

}

// A key event is dispatched to the focused window; the combo listens on its
// window and takes its own keys while the combo or its editor holds the focus,
// or while its dropdown is open (the combo owns the keys of its popup).
class ComboBoxUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<ComboBox> combo;

public:
  explicit KeyForwarder(std::weak_ptr<ComboBox> const &combo) :
      combo(combo) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto combo = this->combo.lock();
    if (not combo) {
      return;
    }
    if (auto ui = combo->get_ui()) {
      ui->key_pressed(e);
    }
  }

  void key_typed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto combo = this->combo.lock();
    if (not combo) {
      return;
    }
    if (auto ui = combo->get_ui()) {
      ui->key_typed(e);
    }
  }
};

// Watches mouse presses while the dropdown is open: a press anywhere outside
// the combo and its dropdown dismisses the popup.
class ComboBoxUI::DismissObserver final: public EventListener<Event>, public std::enable_shared_from_this<DismissObserver> {
  std::weak_ptr<ComboBox> combo;

public:
  explicit DismissObserver(std::weak_ptr<ComboBox> const &combo) :
      combo(combo) {
  }

  void event_dispatched(Event &e) override {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    auto combo = this->combo.lock();
    if (not combo) {
      screen.remove_listener(shared_from_this());
      return;
    }
    if (auto ui = combo->get_ui()) {
      ui->dismiss_check(static_cast<MousePressEvent&>(e));
    }
  }
};

ComboBoxUI::~ComboBoxUI() = default;

void ComboBoxUI::install_ui(std::shared_ptr<Component> const &c) {
  this->combo = static_cast<ComboBox*>(c.get());
  // The combo's own face; the editor and the drop-down button install their
  // own "<prefix>.BackgroundColor"/"<prefix>.ForegroundColor" values.
  LookAndFeel::install_colors(c.get(), "ComboBox.BackgroundColor", "ComboBox.ForegroundColor");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "ComboBox.CornerRadius", 0));

  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::mouse_pressed);
  this->drop_down_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::drop_down_pressed);
  this->focus_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::focus_changed);
  this->editor_focus_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::editor_focus_changed);
  this->editor_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::editor_changed);
  this->list_move_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::list_mouse_moved);
  this->list_action_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::list_action);
  this->popup_listener = forward_to_ui<ComboBoxUI>(weak_component, &ComboBoxUI::popup_became_invisible);
  this->combo->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  this->combo->add_listener(this->focus_listener);
  if (this->combo->editor) {
    this->combo->editor->add_listener(this->editor_listener);
    this->combo->editor->add_listener(this->editor_focus_listener);
  }
  if (this->combo->drop_down_button) {
    this->combo->drop_down_button->add_listener(MousePressEvent::MOUSE_PRESSED, this->drop_down_listener);
  }
  if (this->combo->popup) {
    this->combo->popup->add_listener(this->popup_listener);
    if (auto list = this->combo->popup->get_list()) {
      list->add_listener(this->list_move_listener);
      list->add_listener(this->list_action_listener);
    }
  }
  attach_to_window();
  if (this->combo->is_popup_visible()) {
    install_dismiss_observer();
  }
}

void ComboBoxUI::uninstall_ui(std::shared_ptr<Component> const &c) {
  detach_from_window();
  uninstall_dismiss_observer();
  if (this->combo) {
    if (this->combo->popup) {
      this->combo->popup->remove_listener(this->popup_listener);
      if (auto list = this->combo->popup->get_list()) {
        list->remove_listener(this->list_action_listener);
        list->remove_listener(this->list_move_listener);
      }
    }
    if (this->combo->drop_down_button) {
      this->combo->drop_down_button->remove_listener(MousePressEvent::MOUSE_PRESSED, this->drop_down_listener);
    }
    if (this->combo->editor) {
      this->combo->editor->remove_listener(this->editor_focus_listener);
      this->combo->editor->remove_listener(this->editor_listener);
    }
    this->combo->remove_listener(this->focus_listener);
    this->combo->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
  }
  this->lookup_buffer.clear();
  this->combo = nullptr;
  ComponentUI::uninstall_ui(c);
}

bool ComboBoxUI::is_focus_traversable(std::shared_ptr<const Component> const &c) const {
  // An editable combo hands Tab traversal to its editor; a read-only combo is
  // the traversal stop itself (Swing's BasicComboBoxUI.isFocusTraversable).
  return not static_cast<ComboBox const &>(*c).is_editable();
}

void ComboBoxUI::attach_to_window() {
  if (not this->combo) {
    return;
  }
  auto window = this->combo->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<ComboBox> { std::static_pointer_cast<ComboBox>(this->combo->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void ComboBoxUI::detach_from_window() {
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void ComboBoxUI::install_dismiss_observer() {
  if (not this->dismiss_observer and this->combo) {
    this->dismiss_observer = std::make_shared<DismissObserver>(std::weak_ptr<ComboBox> { std::static_pointer_cast<ComboBox>(this->combo->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_PRESS, this->dismiss_observer);
  }
}

void ComboBoxUI::uninstall_dismiss_observer() {
  if (this->dismiss_observer) {
    screen.remove_listener(this->dismiss_observer);
    this->dismiss_observer.reset();
  }
}

void ComboBoxUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &combo = static_cast<ComboBox const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto margin = LookAndFeel::get<Insets>(c.get(), "ComboBox.Margin", Insets { 0, 1, 0, 1 });
  auto insets = c->get_insets();

  auto background = c->get_background_color().value_or(Color { 0xC0, 0xC0, 0xC0 });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });
  g.set_background_color(background);
  g.set_foreground_color(foreground);
  if (combo.get_corner_radius() > 0) {
    g.fill_rounded_rect(0, 0, c->get_width(), c->get_height());
  } else {
    g.fill_rect(0, 0, c->get_width(), c->get_height());
  }

  auto x0 = insets.left + margin.left;
  auto y0 = insets.top + margin.top;
  auto x1 = c->get_width() - insets.right - margin.right;
  auto y1 = c->get_height() - insets.bottom - margin.bottom;
  if (x1 <= x0 or y1 <= y0) {
    return;
  }

  // The editor child paints the field's text, its selection and its caret; the
  // combo paints the item text only while it has no editor. The arrow area on
  // the right is the drop-down button's, painted over this text after it.
  if (combo.is_editable()) {
    return;
  }

  auto y = y0 + std::max(0, (y1 - y0 - metrics->get_line_height()) / 2);
  auto text = combo.get_field_text();
  auto x = x0;
  for (auto it = to_chars(text), last = end(it); it != last; ++it) {
    auto glyph = *it;
    auto width = metrics->get_char_width(glyph.get_code());
    if (x + width > x1) {
      break;
    }
    g.draw_char(glyph, x, y);
    x += width;
  }
}

void ComboBoxUI::mouse_pressed(MousePressEvent &e) {
  if (not this->combo or e.id != MousePressEvent::MOUSE_PRESSED) {
    return;
  }

  // The popup trigger is the context menu's gesture: it must not toggle the
  // dropdown underneath the menu that is about to open.
  if (e.is_popup_trigger and this->combo->get_component_popup_menu()) {
    return;
  }

  this->request_focus_for_input();

  // The editor child owns the field's presses (the caret and the selection
  // gestures) and the drop-down button child owns the arrow's; a press that
  // reaches the combo is on the face or margin around them, which toggles the
  // dropdown.
  this->combo->set_popup_visible(not this->combo->is_popup_visible());
  e.consume();
}

void ComboBoxUI::drop_down_pressed(MousePressEvent &e) {
  if (not this->combo) {
    return;
  }
  if (e.is_popup_trigger and this->combo->get_component_popup_menu()) {
    return;
  }
  this->request_focus_for_input();
  this->combo->set_popup_visible(not this->combo->is_popup_visible());
  e.consume();
}

void ComboBoxUI::request_focus_for_input() {
  // An editable combo's editor is its focusable child: a press on the face or
  // arrow focuses it without moving focus through the combo (Swing's
  // BasicComboPopup.delegateFocus).
  if (this->combo->is_editable() and this->combo->editor) {
    this->combo->editor->request_input_focus();
  } else {
    this->combo->request_focus(FocusEvent::Cause::ACTIVATION);
  }
}

void ComboBoxUI::focus_changed(FocusEvent &e) {
  if (not this->combo) {
    return;
  }
  if (e.id == FocusEvent::FOCUS_GAINED) {
    // An editable combo forwards the focus to its editor, which owns the
    // editing keys and caret (Swing's BasicComboBoxUI.Handler.focusGained).
    if (this->combo->is_editable() and this->combo->editor and not this->combo->editor->is_focus_owner()) {
      this->combo->editor->request_focus(e.cause);
    }
    this->combo->repaint();
  } else {
    // The handoff to the editor is the combo's own; the editor's listener
    // closes the dropdown when the focus really leaves the combo.
    if (this->combo->editor and e.opposite.get() == this->combo->editor.get()) {
      return;
    }
    // Losing the focus closes the dropdown. An uncommitted edit survives so
    // the user can come back to it; Escape reverts it explicitly.
    this->combo->hide_popup(false);
  }
}

void ComboBoxUI::editor_focus_changed(FocusEvent &e) {
  if (not this->combo or not this->combo->editor) {
    return;
  }
  if (e.id == FocusEvent::FOCUS_GAINED) {
    // The combo's value arrives selected, so the first typed letter replaces
    // it (the type-to-look-up gesture); a click places the caret after this
    // request and collapses the selection.
    if (this->combo->is_editable()) {
      this->combo->editor->select_all();
      this->combo->repaint();
    }
  } else if (e.opposite.get() != this->combo) {
    this->combo->hide_popup(false);
  }
}

void ComboBoxUI::editor_changed(ChangeEvent &) {
  if (this->combo) {
    this->combo->editor_changed();
  }
}

void ComboBoxUI::list_mouse_moved(MouseMoveEvent &e) {
  if (not this->combo or not this->combo->popup_visible or not this->combo->popup) {
    return;
  }
  auto list = this->combo->popup->get_list();
  if (not list) {
    return;
  }
  // The dropdown's row under the pointer is its highlight: the menu rows used
  // to arm themselves on enter/exit, and a single list has no per-row
  // components to enter, so the combo follows the moved pointer.
  if (auto index = list->get_index_at(e.y)) {
    list->set_selected_index(index);
  }
}

void ComboBoxUI::list_action(ActionEvent &) {
  if (not this->combo or not this->combo->popup_visible or not this->combo->popup) {
    return;
  }
  auto list = this->combo->popup->get_list();
  if (not list) {
    return;
  }
  // A click on a row picks it: the list has already moved its selection there,
  // so the release's ActionEvent commits that row.
  if (auto index = list->get_selected_index()) {
    this->combo->commit_selection(index);
  }
}

void ComboBoxUI::popup_became_invisible(PopupMenuEvent &e) {
  if (not this->combo or e.id != PopupMenuEvent::BECOMES_INVISIBLE or not this->combo->popup_visible) {
    return;
  }
  // The dropdown's window can close behind the combo's back: opening another
  // combo's dropdown (or any other popup session) replaces the menu selection
  // path, and the manager hides this popup with it. Resync the combo's state so
  // it neither keeps the armed row of a dropdown that is gone nor keeps
  // holding the window's keys. The window itself is hidden by whoever
  // dismissed it -- never re-hide it from inside its own hide, or the hide
  // recurses.
  this->combo->popup_visible = false;
  if (this->combo->popup) {
    this->combo->popup->get_list()->get_selection_model()->clear_selection();
  }
  uninstall_dismiss_observer();
  this->combo->repaint();
}

void ComboBoxUI::key_pressed(KeyEvent &e) {
  if (not this->combo or not key_events_belong_to_self()) {
    return;
  }
  auto &combo = *this->combo;
  auto code = e.get_key_code();

  if (combo.popup_visible) {
    switch (code) {
    case KeyEvent::VK_UP:
      move_popup_selection(-1);
      e.consume();
      return;
    case KeyEvent::VK_DOWN:
      move_popup_selection(+1);
      e.consume();
      return;
    case KeyEvent::VK_PAGE_UP:
      page_popup_selection(-1);
      e.consume();
      return;
    case KeyEvent::VK_PAGE_DOWN:
      page_popup_selection(+1);
      e.consume();
      return;
    case KeyEvent::VK_HOME:
      jump_popup_selection(false);
      e.consume();
      return;
    case KeyEvent::VK_END:
      jump_popup_selection(true);
      e.consume();
      return;
    case KeyEvent::VK_ENTER: {
      auto index = combo.popup->get_list()->get_selected_index();
      if (not index and combo.lookup_index) {
        index = combo.lookup_index;
      }
      if (index) {
        combo.commit_selection(index);
      } else if (combo.is_editable() and combo.editor_modified()) {
        // Enter with an open dropdown, no row highlighted and an edit in
        // flight commits the field's text as the custom value.
        combo.commit_selection(std::nullopt);
      } else {
        // Nothing to pick or commit: Enter simply dismisses the dropdown. It
        // never touches the field or the selection, so a stray or repeated
        // Enter after a commit cannot discard them.
        combo.hide_popup(false);
      }
      e.consume();
      return;
    }
    case KeyEvent::VK_ESCAPE:
      // Cancel the popup and any uncommitted edit.
      combo.hide_popup(true);
      e.consume();
      return;
    default:
      break;
    }
  } else if (code == KeyEvent::VK_UP or code == KeyEvent::VK_DOWN) {
    // The arrow keys open the dropdown (editable and non-editable alike).
    combo.show_popup();
    e.consume();
    return;
  } else if (combo.is_editable()) {
    switch (code) {
    case KeyEvent::VK_ENTER: {
      // Commit: the item the typed text matched -- or, when nothing matches
      // and the field was edited, keep the typed text as the combo's custom
      // value (it stays in the field). Enter with nothing to commit -- no
      // match, no edit -- is a no-op, so a repeated Enter after a commit
      // cannot wipe the selection or the field.
      if (auto index = combo.lookup_index) {
        combo.commit_selection(index);
      } else if (combo.editor_modified()) {
        combo.commit_selection(std::nullopt);
      }
      e.consume();
      return;
    }
    case KeyEvent::VK_ESCAPE:
      // Revert an uncommitted edit.
      if (combo.editor_modified()) {
        combo.lookup_index = std::nullopt;
        combo.set_editor_text(combo.editor_baseline);
      }
      e.consume();
      return;
    default:
      break;
    }
  } else {
    // A non-editable combo's type-ahead buffer expires after a delay.
    auto now = EventClock::now();
    if (now - this->lookup_buffer_time > TYPE_AHEAD_DELAY) {
      this->lookup_buffer.clear();
    }
  }

  // The remaining keys belong to the editor of an editable combo: it owns
  // the focus, its own UI handles them, and its ChangeEvent drives the live
  // lookup.
}

void ComboBoxUI::key_typed(KeyEvent &e) {
  if (not this->combo or not key_events_belong_to_self()) {
    return;
  }
  auto &combo = *this->combo;
  if (combo.is_editable()) {
    // "Lookup editing": the editor owns the focus, inserts the character
    // itself, and its ChangeEvent updates the dropdown's live prefix match.
    return;
  }

  if (not is_printable(e)) {
    return;
  }
  auto code = e.get_key_char().get_code();

  // Type-ahead lookup on a non-editable combo. Characters that stop matching
  // drop the buffer's first character until a match is found again (a sliding
  // window).
  auto typed = util::to_utf8(code);
  this->lookup_buffer += typed;
  if (combo.popup_visible) {
    combo.set_lookup_prefix(typed);
  } else {
    while (not this->lookup_buffer.empty()) {
      combo.set_lookup_prefix(this->lookup_buffer);
      if (combo.lookup_index) {
        break;
      }
      auto length = std::size_t(util::utf8_char_length(this->lookup_buffer.data(), this->lookup_buffer.size()));
      this->lookup_buffer.erase(0, length);
    }
  }
  this->lookup_buffer_time = EventClock::now();
  e.consume();
}

bool ComboBoxUI::key_events_belong_to_self() const {
  return this->combo and (this->combo->popup_visible or (this->combo->is_showing() and this->combo->contains_focus()));
}

void ComboBoxUI::dismiss_check(MousePressEvent &e) {
  if (not this->combo or not this->combo->popup_visible) {
    return;
  }
  auto source = std::dynamic_pointer_cast<Component>(e.source);
  if (not source) {
    return;
  }

  // A press on the combo or one of its children (the editor field) leaves the
  // popup alone: the combo's own handler toggles it, and a press in the editor
  // only moves the caret. A press inside the dropdown's window is a row pick
  // or a wheel-free scroll; everything else dismisses the popup.
  for (auto c = source; c; c = c->get_parent()) {
    if (c.get() == this->combo) {
      return;
    }
  }
  if (source->get_containing_window() == popup_window()) {
    return;
  }
  this->combo->set_popup_visible(false);
}

std::shared_ptr<Window> ComboBoxUI::popup_window() const {
  if (this->combo and this->combo->popup) {
    return this->combo->popup->get_containing_window();
  }
  return {};
}

void ComboBoxUI::move_popup_selection(int direction) {
  auto &combo = *this->combo;
  auto count = combo.model->get_size();
  if (count == 0) {
    return;
  }
  auto list = combo.popup->get_list();
  auto current = list->get_selected_index().value_or(combo.model->get_selected_index().value_or(0));
  list->set_selected_index((current + count + direction) % count);
}

void ComboBoxUI::page_popup_selection(int direction) {
  auto &combo = *this->combo;
  auto list = combo.popup->get_list();
  auto current = list->get_selected_index();
  if (not current) {
    move_popup_selection(direction);
    return;
  }
  auto rows = size_t(combo.maximum_row_count);
  auto count = combo.model->get_size();
  auto target = direction > 0 ? std::min(*current + rows, count - 1) : (*current >= rows ? *current - rows : 0);
  list->set_selected_index(target);
}

void ComboBoxUI::jump_popup_selection(bool to_end) {
  auto &combo = *this->combo;
  if (combo.model->get_size() == 0) {
    return;
  }
  combo.popup->get_list()->set_selected_index(to_end ? combo.model->get_size() - 1 : 0);
}

}
