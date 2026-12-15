#pragma once

// IconButton - a one-row glyph button: the glyph is the button's face, and
// the cells after it stay the parent's. A focus or a press inverts only the
// face, so the button reads as a small footer affordance.
//
// Enter and Space activate it while it is focused; a click activates it too.
// The tooltip is the component's ordinary tool_tip_text. A gesture handler
// observes the mouse press, release and click count before the click action
// runs, without adding a raw mouse listener.

#include <tui++/Component.h>

#include <functional>
#include <string>
#include <string_view>

namespace tui {

namespace laf {
class IconButtonUI;
}

class IconButton: public Component {
  using base = Component;

public:
  enum class Gesture {
    PRESSED,
    RELEASED,
    CLICKED,
  };

  struct GestureInfo {
    Gesture gesture = Gesture::PRESSED;
    unsigned click_count = 0; // valid for CLICKED
  };

  // The action a click or a focused Enter/Space runs. Empty means the button
  // only takes the focus.
  void set_action(std::function<void()> action);

  // Observes the left-button mouse gesture from the button's own listener: a
  // press and release pair while enabled, then a click carrying the terminal's
  // click_count (2 for a double click). While a handler is set the button
  // takes mouse capture on press and releases it on release, so a release
  // outside the button still arrives. CLICKED runs before the action; the
  // action still runs for every click and focused Enter/Space.
  void set_gesture_handler(std::function<void(GestureInfo const &)> handler);

protected:
  // `face_width` is how many cells the glyph and its inversion take;
  // `trailing_gap` cells stay untouched to the right.
  IconButton(std::string_view glyph, int face_width = 1, int trailing_gap = 0);

  void init() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::IconButtonUI;

  void activate();

  std::string glyph;
  int face_width = 1;
  int trailing_gap = 0;
  bool pressed = false;
  std::function<void()> action;
  std::function<void(GestureInfo const &)> gesture_handler;
};

}
