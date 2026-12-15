#include <tui++/IconButton.h>

#include <tui++/ActionMap.h>
#include <tui++/InputMap.h>
#include <tui++/KeyStroke.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/IconButtonUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <utility>

namespace tui {

IconButton::IconButton(std::string_view glyph, int face_width, int trailing_gap) :
    glyph(glyph),
    face_width(std::max(0, face_width)),
    trailing_gap(std::max(0, trailing_gap)) {
  set_name("icon button");
}

void IconButton::init() {
  base::init();
  set_focusable(true);

  add_listener([this](MousePressEvent &e) {
    if (e.button != MouseEvent::LEFT_BUTTON) {
      return;
    }
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      if (not is_enabled()) {
        return;
      }
      this->pressed = true;
      request_focus(FocusEvent::Cause::MOUSE_EVENT);
      if (this->gesture_handler) {
        request_mouse_capture();
      }
      repaint();
      e.consume();
      if (this->gesture_handler) {
        auto handler = this->gesture_handler;
        handler(GestureInfo{Gesture::PRESSED, 0});
      }
    } else if (e.id == MousePressEvent::MOUSE_RELEASED) {
      auto const was_pressed = this->pressed;
      this->pressed = false;
      if (was_pressed) {
        release_mouse_capture();
      }
      repaint();
      if (was_pressed and this->gesture_handler) {
        auto handler = this->gesture_handler;
        handler(GestureInfo{Gesture::RELEASED, 0});
      }
    }
  });
  add_listener(MouseClickEvent::MOUSE_CLICKED, [this](MouseClickEvent &e) {
    this->pressed = false;
    release_mouse_capture();
    repaint();
    if (this->gesture_handler) {
      auto handler = this->gesture_handler;
      handler(GestureInfo{Gesture::CLICKED, e.click_count});
    }
    e.consume();
    activate();
  });
  add_listener([this](FocusEvent &) {
    repaint();
  });

  auto action_map = std::make_shared<ActionMap>();
  action_map->emplace("activate", [this](ActionEvent &) {
    activate();
  });
  laf::LookAndFeel::replace_action_map(this, action_map);

  auto input_map = std::make_shared<InputMap>();
  input_map->emplace(KeyStroke(KeyEvent::VK_ENTER, InputEvent::NO_MODIFIERS), "activate");
  input_map->emplace(KeyStroke(KeyEvent::VK_SPACE, InputEvent::NO_MODIFIERS), "activate");
  laf::LookAndFeel::replace_input_map(this, WHEN_FOCUSED, input_map);
}

std::shared_ptr<laf::ComponentUI> IconButton::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void IconButton::set_action(std::function<void()> action) {
  this->action = std::move(action);
}

void IconButton::set_gesture_handler(std::function<void(GestureInfo const &)> handler) {
  this->gesture_handler = std::move(handler);
}

void IconButton::activate() {
  if (not is_enabled() or not this->action) {
    return;
  }
  this->action();
}

}
