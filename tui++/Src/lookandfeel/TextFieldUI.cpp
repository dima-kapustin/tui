#include <tui++/lookandfeel/TextFieldUI.h>

#include <tui++/ActionMap.h>
#include <tui++/CharIterator.h>
#include <tui++/InputMap.h>
#include <tui++/Insets.h>
#include <tui++/KeyStroke.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/Window.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/EventListener.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

namespace {

constexpr std::string_view ACTION_MAP_KEY = "TextField.ActionMap";
constexpr std::string_view FOCUS_INPUT_MAP_KEY = "TextField.FocusInputMap";

// A character the field accepts from typing: plain (optionally shifted)
// printable characters; Ctrl/Alt/Meta chords are commands, not content.
bool is_printable(KeyEvent const &e) {
  if (e.modifiers & (InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN)) {
    return false;
  }
  auto code = e.get_key_char().get_code();
  return code >= 0x20 and code != 0x7f;
}

bool has_shift(ActionEvent const &e) {
  return bool(e.modifiers & InputEvent::SHIFT_DOWN);
}

bool has_ctrl(ActionEvent const &e) {
  return bool(e.modifiers & InputEvent::CTRL_DOWN);
}

}

// A key event is dispatched to the focused window; the field listens on its
// window and takes the events while it is the focus owner.
class TextFieldUI::KeyForwarder final: public EventListener<KeyEvent> {
  std::weak_ptr<TextField> field;

public:
  explicit KeyForwarder(std::weak_ptr<TextField> const &field) :
      field(field) {
  }

  void key_pressed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto field = this->field.lock();
    if (not field or not field->is_focus_owner()) {
      return;
    }
    if (auto ui = field->get_ui()) {
      ui->key_pressed(e);
    }
  }

  void key_typed(KeyEvent &e) override {
    if (e.consumed) {
      return;
    }
    auto field = this->field.lock();
    if (not field or not field->is_focus_owner()) {
      return;
    }
    if (auto ui = field->get_ui()) {
      ui->key_typed(e);
    }
  }
};

// Drags (and the release that ends them) are retargeted to the component that
// received the press, but a Component dispatches them only to screen
// listeners; see WindowMouseEventDispatcher. Registered on the screen while
// the left button is down on the field; the observer extends the selection to
// every dragged-over cell.
class TextFieldUI::DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
  std::weak_ptr<TextField> field;

public:
  explicit DragObserver(std::weak_ptr<TextField> const &field) :
      field(field) {
  }

  void event_dispatched(Event &e) override {
    auto field = this->field.lock();
    if (not field) {
      // The field died while being dragged (its window closed): stop observing.
      screen.remove_listener(shared_from_this());
      return;
    }
    if (std::dynamic_pointer_cast<Component>(e.source) != field) {
      return;
    }
    auto ui = field->get_ui();
    if (not ui) {
      return;
    }
    if (e.id == MouseDragEvent::MOUSE_DRAGGED) {
      ui->on_mouse_drag(static_cast<MouseDragEvent&>(e).x);
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      // The release ends the drag; drop the observer (the next press
      // registers it again).
      ui->on_mouse_release();
      ui->unregister_drag_observer();
    }
  }
};

TextFieldUI::~TextFieldUI() = default;

void TextFieldUI::install_ui(std::shared_ptr<Component> const &c) {
  this->field = static_cast<TextField*>(c.get());
  // The field paints an opaque face in the theme's text-field colors; a
  // program can override either with set_background_color /
  // set_foreground_color.
  c->set_opaque(true);
  LookAndFeel::install_colors(c.get(), "TextField.BackgroundColor", "TextField.ForegroundColor");
  LookAndFeel::install_border(c.get(), "TextField.Border");
  LookAndFeel::install(c.get(), "CornerRadius", LookAndFeel::get<int>(c.get(), "TextField.CornerRadius", 0));

  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<TextFieldUI>(weak_component, &TextFieldUI::mouse_pressed);
  this->mouse_clicked_listener = forward_to_ui<TextFieldUI>(weak_component, &TextFieldUI::mouse_clicked);
  this->focus_listener = forward_to_ui<TextFieldUI>(weak_component, &TextFieldUI::focus_changed);
  this->paste_listener = forward_to_ui<TextFieldUI>(weak_component, &TextFieldUI::pasted);
  this->field->add_listener(this->mouse_pressed_listener);
  this->field->add_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
  this->field->add_listener(this->focus_listener);
  this->field->add_listener(this->paste_listener);
  install_key_bindings();
  attach_to_window();
}

void TextFieldUI::uninstall_ui(std::shared_ptr<Component> const &) {
  detach_from_window();
  if (this->field) {
    this->field->remove_listener(this->paste_listener);
    this->field->remove_listener(this->focus_listener);
    this->field->remove_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
    this->field->remove_listener(this->mouse_pressed_listener);
    LookAndFeel::replace_action_map(this->field, nullptr);
    LookAndFeel::replace_input_map(this->field, Component::WHEN_FOCUSED, nullptr);
  }
  this->field = nullptr;
}

void TextFieldUI::install_key_bindings() {
  auto action_map = LookAndFeel::get<std::shared_ptr<ActionMap>>(ACTION_MAP_KEY);
  if (not action_map) {
    action_map = LookAndFeel::make_theme_resource<ActionMap>();
    action_map->emplace("move-left", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->move_dot_arrow(-1, has_shift(e), has_ctrl(e));
    });
    action_map->emplace("move-right", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->move_dot_arrow(+1, has_shift(e), has_ctrl(e));
    });
    action_map->emplace("move-home", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->move_dot_home(has_shift(e));
    });
    action_map->emplace("move-end", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->move_dot_end(has_shift(e));
    });
    action_map->emplace("delete-backward", [](ActionEvent &e) {
      auto field = std::static_pointer_cast<TextField>(e.source);
      if (field->is_editable()) {
        field->delete_backward(has_ctrl(e));
      }
    });
    action_map->emplace("delete", [](ActionEvent &e) {
      auto field = std::static_pointer_cast<TextField>(e.source);
      auto shift = has_shift(e);
      auto ctrl = has_ctrl(e);
      if (shift and not ctrl) {
        field->cut();
      } else if (field->is_editable()) {
        field->delete_forward(ctrl);
      }
    });
    action_map->emplace("insert", [](ActionEvent &e) {
      auto field = std::static_pointer_cast<TextField>(e.source);
      if (has_ctrl(e)) {
        field->copy();
      } else if (has_shift(e)) {
        field->paste();
      }
    });
    action_map->emplace("insert-space", [](ActionEvent &e) {
      auto field = std::static_pointer_cast<TextField>(e.source);
      if (field->is_editable()) {
        field->insert_typed(' ');
      }
    });
    action_map->emplace("select-all", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->select_all();
    });
    action_map->emplace("copy", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->copy();
    });
    action_map->emplace("cut", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->cut();
    });
    action_map->emplace("paste", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->paste();
    });
    action_map->emplace("undo-redo", [](ActionEvent &e) {
      auto field = std::static_pointer_cast<TextField>(e.source);
      has_shift(e) ? field->redo() : field->undo();
    });
    action_map->emplace("redo", [](ActionEvent &e) {
      std::static_pointer_cast<TextField>(e.source)->redo();
    });
    LookAndFeel::put(ACTION_MAP_KEY, action_map);
  }
  LookAndFeel::replace_action_map(this->field, action_map);

  auto input_map = LookAndFeel::get<std::shared_ptr<InputMap>>(FOCUS_INPUT_MAP_KEY);
  if (not input_map) {
    input_map = LookAndFeel::make_theme_resource<InputMap>();
    auto bind_with_modifiers = [&input_map](KeyEvent::KeyCode code, InputEvent::Modifiers modifiers, const char *action) {
      // InputMap keys match modifiers exactly. Alt/Meta do not change the text
      // command, so every Alt/Meta combination binds the same action.
      for (auto alt : { false, true }) {
        for (auto meta : { false, true }) {
          auto all = modifiers;
          if (alt) {
            all |= InputEvent::ALT_DOWN;
          }
          if (meta) {
            all |= InputEvent::META_DOWN;
          }
          input_map->emplace(KeyStroke { code, all }, action);
        }
      }
    };
    auto bind_any = [&bind_with_modifiers](KeyEvent::KeyCode code, const char *action) {
      for (auto shift : { false, true }) {
        for (auto ctrl : { false, true }) {
          auto modifiers = InputEvent::Modifiers { };
          if (shift) {
            modifiers |= InputEvent::SHIFT_DOWN;
          }
          if (ctrl) {
            modifiers |= InputEvent::CTRL_DOWN;
          }
          bind_with_modifiers(code, modifiers, action);
        }
      }
    };
    auto bind_ctrl = [&bind_with_modifiers](KeyEvent::KeyCode code, const char *action) {
      bind_with_modifiers(code, InputEvent::CTRL_DOWN, action);
      bind_with_modifiers(code, InputEvent::CTRL_DOWN | InputEvent::SHIFT_DOWN, action);
    };
    bind_any(KeyEvent::VK_LEFT, "move-left");
    bind_any(KeyEvent::VK_RIGHT, "move-right");
    bind_any(KeyEvent::VK_HOME, "move-home");
    bind_any(KeyEvent::VK_END, "move-end");
    bind_any(KeyEvent::VK_BACK_SPACE, "delete-backward");
    bind_any(KeyEvent::VK_DELETE, "delete");
    bind_any(KeyEvent::VK_SPACE, "insert-space");
    bind_ctrl(KeyEvent::VK_A, "select-all");
    bind_ctrl(KeyEvent::VK_C, "copy");
    bind_ctrl(KeyEvent::VK_X, "cut");
    bind_ctrl(KeyEvent::VK_V, "paste");
    bind_ctrl(KeyEvent::VK_Z, "undo-redo");
    bind_ctrl(KeyEvent::VK_Y, "redo");
    // Ctrl+Insert copies, Shift+Insert pastes (Ctrl wins when both are down).
    bind_with_modifiers(KeyEvent::VK_INSERT, InputEvent::CTRL_DOWN, "insert");
    bind_with_modifiers(KeyEvent::VK_INSERT, InputEvent::CTRL_DOWN | InputEvent::SHIFT_DOWN, "insert");
    bind_with_modifiers(KeyEvent::VK_INSERT, InputEvent::SHIFT_DOWN, "insert");
    LookAndFeel::put(FOCUS_INPUT_MAP_KEY, input_map);
  }
  LookAndFeel::replace_input_map(this->field, Component::WHEN_FOCUSED, input_map);
}

void TextFieldUI::attach_to_window() {
  if (not this->field) {
    return;
  }
  auto window = this->field->get_containing_window();
  if (not window) {
    return;
  }
  if (this->key_forwarder and this->key_window.lock() == window) {
    return;
  }
  detach_from_window();
  this->key_forwarder = std::make_shared<KeyForwarder>(std::weak_ptr<TextField> { std::static_pointer_cast<TextField>(this->field->shared_from_this()) });
  this->key_window = window;
  window->add_listener(this->key_forwarder);
}

void TextFieldUI::detach_from_window() {
  unregister_drag_observer();
  this->mouse_dragging = false;
  if (this->key_forwarder) {
    if (auto window = this->key_window.lock()) {
      window->remove_listener(this->key_forwarder);
    }
    this->key_forwarder.reset();
  }
  this->key_window.reset();
}

void TextFieldUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &field = static_cast<TextField const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto insets = c->get_insets();
  auto margin = LookAndFeel::get<Insets>(c.get(), "TextField.Margin", Insets { 0, 1, 0, 1 });

  auto background = c->get_background_color().value_or(Color { 0xFF, 0xFF, 0xFF });
  auto foreground = c->get_foreground_color().value_or(Color { 0, 0, 0 });
  auto selection_background = LookAndFeel::get<std::optional<Color>>(c.get(), "TextField.SelectionBackgroundColor", std::nullopt).value_or(Color { 0, 0, 0x80 });
  auto selection_foreground = LookAndFeel::get<std::optional<Color>>(c.get(), "TextField.SelectionForegroundColor", std::nullopt).value_or(Color { 0xFF, 0xFF, 0xFF });

  g.set_background_color(background);
  g.set_foreground_color(foreground);
  if (field.get_corner_radius() > 0) {
    g.fill_rounded_rect(0, 0, c->get_width(), c->get_height());
  } else {
    g.fill_rect(0, 0, c->get_width(), c->get_height());
  }

  auto width = field.content_width();
  if (width <= 0) {
    return;
  }

  auto left = field.content_left();
  auto right = left + width;
  auto y = insets.top + margin.top + std::max(0, (c->get_height() - insets.top - insets.bottom - margin.top - margin.bottom - metrics->get_line_height()) / 2);

  auto delta = left + field.alignment_offset() - field.view_offset();
  auto sel_start = field.get_selection_start();
  auto sel_end = field.get_selection_end();
  // An unfocused field keeps its selection internally (the host's next typed
  // letter still replaces it), but paints its text plain: only a focused text
  // component shows the selection highlight.
  auto show_selection = field.is_focus_owner();

  auto cell = delta;
  auto unit = metrics->get_char_width('M');
  for (auto offset = std::size_t { 0 }; offset < field.text.size();) {
    auto cluster = util::cluster_at(field.text, offset);
    if (cluster.length == 0) {
      break;
    }
    auto glyph_width = cluster.width * unit;
    if (cell + glyph_width > left and cell < right) {
      if (show_selection and offset >= sel_start and offset < sel_end) {
        g.set_background_color(selection_background);
        g.set_foreground_color(selection_foreground);
      } else {
        g.set_background_color(background);
        g.set_foreground_color(foreground);
      }
      g.draw_string(std::string_view(field.text).substr(offset, cluster.length), cell, y);
    }
    cell += glyph_width;
    offset += cluster.length;
  }

  // The placeholder hint, painted while the content is empty: the same
  // content geometry and clip as the text, aligned by its own width.
  auto hint = std::string_view { };
  auto hint_offset = 0;
  if (field.text.empty() and not field.placeholder.empty()) {
    hint = field.placeholder;
    hint_offset = field.alignment_offset(metrics->get_width(hint));
    auto hint_color = LookAndFeel::get<std::optional<Color>>(c.get(), "TextField.PlaceholderColor", std::nullopt).value_or(Color { 0x80, 0x80, 0x80 });
    g.set_background_color(background);
    g.set_foreground_color(hint_color);
    auto cell = left + hint_offset;
    for (auto offset = std::size_t { 0 }; offset < hint.size();) {
      auto cluster = util::cluster_at(hint, offset);
      if (cluster.length == 0) {
        break;
      }
      auto glyph_width = cluster.width * unit;
      if (cell + glyph_width > left and cell < right) {
        g.draw_string(hint.substr(offset, cluster.length), cell, y);
      }
      cell += glyph_width;
      offset += cluster.length;
    }
  }

  // The caret, drawn after the text so the selection cannot hide it: the
  // glyph at the caret (a space past the last one) with the field's colors
  // swapped -- a solid block on both backends, like the combo box's editor.
  // Over a hint it draws the hint's first glyph, so the block does not erase
  // it.
  auto caret_cell = left + (hint.empty() ? field.alignment_offset() : hint_offset) + field.cells_before(field.dot) - field.view_offset();
  if (field.is_caret_showing() and caret_cell >= left and caret_cell < right) {
    auto length = std::size_t { };
    auto caret_code = field.dot < field.text.size() ? TextField::code_at(field.text, field.dot, length) : char32_t(' ');
    if (not hint.empty() and field.dot == 0) {
      caret_code = TextField::code_at(hint, 0, length);
    }
    g.set_background_color(foreground);
    g.set_foreground_color(background);
    g.draw_char(Char(caret_code), caret_cell, y);
  }
}

void TextFieldUI::mouse_pressed(MousePressEvent &e) {
  auto *field = this->field;
  if (not field) {
    return;
  }
  if (e.id == MousePressEvent::MOUSE_RELEASED) {
    // The release the drag observer missed (the pointer left the window, or
    // the observer already ended on a routed release).
    on_mouse_release();
    return;
  }
  if (e.id != MousePressEvent::MOUSE_PRESSED) {
    return;
  }

  // The popup trigger is the context menu's gesture, not the field's: the
  // caret stays where it is and the selection survives, so the menu's Cut and
  // Copy rows act on what the click was aiming at (the platform text
  // components behave the same way: a right click on a selection keeps it).
  if (e.is_popup_trigger and field->get_component_popup_menu()) {
    return;
  }

  // Focus: the field itself (an editable combo's editor is the focus owner),
  // or the host when the field cannot take the focus. The focus request runs
  // before the caret is placed: a host or the combo's editor listener may
  // select all on focus gain (the type-to-replace gesture), and the click
  // must override that.
  if (field->is_focusable()) {
    field->request_input_focus();
  } else if (auto host = field->get_parent()) {
    host->request_focus(FocusEvent::Cause::ACTIVATION);
  }

  auto shift = bool(e.modifiers & InputEvent::SHIFT_DOWN);
  auto index = field->index_at(e.x);
  if (shift and field->has_selection()) {
    // Shift+click extends the selection to the clicked spot.
    field->move_dot(index, true);
  } else {
    field->move_dot(index, false);
  }

  // The press starts a drag selection: the drags that follow extend it from
  // the press point.
  this->mouse_dragging = true;
  register_drag_observer();
  e.consume();
}

void TextFieldUI::mouse_clicked(MouseClickEvent &e) {
  auto *field = this->field;
  if (not field) {
    return;
  }
  // The classic click gestures: a double-click selects the word, a
  // triple-click the whole line (which, in a single-line field, is all of it).
  if (e.click_count >= 3) {
    field->select_all();
    e.consume();
  } else if (e.click_count == 2) {
    field->select_word_at(field->index_at(e.x));
    e.consume();
  }
}

void TextFieldUI::focus_changed(FocusEvent &e) {
  if (this->field) {
    this->field->focus_changed(e.id == FocusEvent::FOCUS_GAINED);
  }
}

void TextFieldUI::pasted(PasteEvent &e) {
  // A field is one line: a pasted block folds its line breaks to spaces,
  // exactly as the clipboard path does.
  if (not this->field or not this->field->editable) {
    return;
  }
  this->field->paste_text(e.text);
  e.consume();
}

void TextFieldUI::on_mouse_drag(int x) {
  if (this->mouse_dragging and this->field) {
    this->field->move_dot(this->field->index_at(x), true);
  }
}

void TextFieldUI::on_mouse_release() {
  this->mouse_dragging = false;
}

void TextFieldUI::register_drag_observer() {
  if (not this->drag_observer and this->field) {
    this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<TextField> { std::static_pointer_cast<TextField>(this->field->shared_from_this()) });
    screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
  }
}

void TextFieldUI::unregister_drag_observer() {
  if (this->drag_observer) {
    screen.remove_listener(this->drag_observer);
    this->drag_observer.reset();
  }
}

void TextFieldUI::key_pressed(KeyEvent &e) {
  if (not this->field) {
    return;
  }
  if (e.get_key_code() == KeyEvent::VK_ENTER) {
    // Enter fires the field's action and leaves the stroke to the window's
    // default button when nobody listens: a matching key binding would always
    // claim the stroke, so the conditional consume stays in the handler.
    this->field->post_action_event();
    if (this->field->get_event_listener_count<ActionEvent>() > 0) {
      e.consume();
    }
  }
}

void TextFieldUI::key_typed(KeyEvent &e) {
  if (not this->field) {
    return;
  }
  auto *field = this->field;
  auto code = e.get_key_char().get_code();

  // Some terminals deliver a Ctrl+letter chord as the control character
  // itself (Ctrl+A = 0x01), with no modifier bit set: run the same command.
  if (code > 0 and code < 0x20 and not (e.modifiers & InputEvent::CTRL_DOWN)) {
    switch (code) {
    case 0x01:
      field->select_all();
      e.consume();
      return;
    case 0x03:
      field->copy();
      e.consume();
      return;
    case 0x16:
      field->paste();
      e.consume();
      return;
    case 0x18:
      field->cut();
      e.consume();
      return;
    case 0x1a:
      field->undo();
      e.consume();
      return;
    case 0x19:
      field->redo();
      e.consume();
      return;
    default:
      return;
    }
  }

  if (not field->editable or not is_printable(e)) {
    return;
  }
  field->insert_typed(code);
  e.consume();
}

}
