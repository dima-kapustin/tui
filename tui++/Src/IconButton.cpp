#include <tui++/IconButton.h>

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
