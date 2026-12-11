#pragma once

// IconButton - a one-row glyph button: the glyph is the button's face, and
// the cells after it stay the parent's. A focus or a press inverts only the
// face, so the button reads as a small footer affordance.
//
// Enter and Space activate it while it is focused; a click activates it too.
// The tooltip is the component's ordinary tool_tip_text.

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
  // The action a click or a focused Enter/Space runs. Empty means the button
  // only takes the focus.
  void set_action(std::function<void()> action);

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
};

}
