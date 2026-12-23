#include <tui++/lookandfeel/IconButtonUI.h>

#include <tui++/ActionMap.h>
#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/IconButton.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LookAndFeel.h>

namespace tui::laf {

void IconButtonUI::install_ui(std::shared_ptr<Component> const &c) {
  this->button = static_cast<IconButton*>(c.get());
  auto weak_component = std::weak_ptr<Component> { c };
  this->mouse_pressed_listener = forward_to_ui<IconButtonUI>(weak_component, &IconButtonUI::mouse_pressed);
  this->mouse_clicked_listener = forward_to_ui<IconButtonUI>(weak_component, &IconButtonUI::mouse_clicked);
  this->focus_listener = forward_to_ui<IconButtonUI>(weak_component, &IconButtonUI::focus_changed);
  this->button->add_listener(this->mouse_pressed_listener);
  this->button->add_listener(this->mouse_clicked_listener);
  this->button->add_listener(this->focus_listener);

  auto action_map = std::make_shared<ActionMap>();
  action_map->emplace("activate", [weak_component](ActionEvent &) {
    if (auto component = weak_component.lock()) {
      static_cast<IconButton &>(*component).activate();
    }
  });
  LookAndFeel::replace_action_map(this->button, action_map);

  auto input_map = std::make_shared<InputMap>();
  input_map->emplace(KeyStroke(KeyEvent::VK_ENTER, InputEvent::NO_MODIFIERS), "activate");
  input_map->emplace(KeyStroke(KeyEvent::VK_SPACE, InputEvent::NO_MODIFIERS), "activate");
  LookAndFeel::replace_input_map(this->button, Component::WHEN_FOCUSED, input_map);
}

void IconButtonUI::uninstall_ui(std::shared_ptr<Component> const &) {
  if (this->button) {
    this->button->remove_listener(this->mouse_pressed_listener);
    this->button->remove_listener(this->mouse_clicked_listener);
    this->button->remove_listener(this->focus_listener);
    LookAndFeel::replace_action_map(this->button, nullptr);
    LookAndFeel::replace_input_map(this->button, Component::WHEN_FOCUSED, nullptr);
  }
  this->button = nullptr;
}

std::optional<Dimension> IconButtonUI::get_preferred_size(std::shared_ptr<const Component> const &c) const {
  auto const &button = static_cast<IconButton const &>(*c);
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width('M');
  return Dimension { (button.face_width + button.trailing_gap) * cell, metrics->get_line_height() };
}

void IconButtonUI::paint(Graphics &g, std::shared_ptr<const Component> const &c) const {
  auto const &button = static_cast<IconButton const &>(*c);
  auto foreground = button.get_foreground_color();
  auto background = button.get_background_color();
  if (button.pressed or button.is_focus_owner()) {
    // The face is the glyph's cell run; the trailing gap keeps the parent's
    // cells, so a focused rightmost icon still leaves its edge padding.
    g.set_background_color(foreground.value_or(WHITE_COLOR));
    g.set_foreground_color(background.value_or(BLACK_COLOR));
    auto cell = screen.get_text_metrics()->get_char_width('M');
    g.fill_rect(0, 0, button.face_width * cell, button.get_height());
  } else if (foreground) {
    g.set_foreground_color(foreground);
  }
  g.draw_string(button.glyph, 0, 0);
}

void IconButtonUI::mouse_pressed(MousePressEvent &e) {
  auto *button = this->button;
  if (not button or e.button != MouseEvent::LEFT_BUTTON) {
    return;
  }
  if (e.id == MousePressEvent::MOUSE_PRESSED) {
    if (not button->is_enabled()) {
      return;
    }
    button->pressed = true;
    button->request_focus(FocusEvent::Cause::MOUSE_EVENT);
    if (button->gesture_handler) {
      button->request_mouse_capture();
    }
    button->repaint();
    e.consume();
    if (button->gesture_handler) {
      auto handler = button->gesture_handler;
      handler(IconButton::GestureInfo { IconButton::Gesture::PRESSED, 0 });
    }
  } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
    auto const was_pressed = button->pressed;
    button->pressed = false;
    if (was_pressed) {
      button->release_mouse_capture();
    }
    button->repaint();
    if (was_pressed and button->gesture_handler) {
      auto handler = button->gesture_handler;
      handler(IconButton::GestureInfo { IconButton::Gesture::RELEASED, 0 });
    }
  }
}

void IconButtonUI::mouse_clicked(MouseClickEvent &e) {
  auto *button = this->button;
  if (not button) {
    return;
  }
  button->pressed = false;
  button->release_mouse_capture();
  button->repaint();
  if (button->gesture_handler) {
    auto handler = button->gesture_handler;
    handler(IconButton::GestureInfo { IconButton::Gesture::CLICKED, e.click_count });
  }
  e.consume();
  button->activate();
}

void IconButtonUI::focus_changed(FocusEvent &) {
  if (this->button) {
    this->button->repaint();
  }
}

}
