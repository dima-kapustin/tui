#include <tui++/PopupWindow.h>
#include <tui++/Screen.h>

#include <algorithm>

namespace tui {

void PopupWindow::fit_to_screen() {
  auto area = screen.get_size();
  auto cast = get_bounds_with_shadow();
  auto location = get_location();
  // Move the whole cast rectangle -- face plus shadow -- into the screen.
  // The face lies inside it, so a cast that fits keeps the box too; a cast
  // larger than the screen cannot fit, and the face is then kept on screen as
  // far as it goes (the terminal clips the rest).
  location.x += std::clamp(cast.x, 0, std::max(0, area.width - cast.width)) - cast.x;
  location.y += std::clamp(cast.y, 0, std::max(0, area.height - cast.height)) - cast.y;
  location.x = std::clamp(location.x, 0, std::max(0, area.width - get_width()));
  location.y = std::clamp(location.y, 0, std::max(0, area.height - get_height()));
  set_location(location.x, location.y);
}

void PopupWindow::reanchor() {
  if (not is_showing()) {
    return;
  }

  if (auto component = this->anchor.lock()) {
    // The component the popup hangs off may itself sit in a popup (a submenu
    // hangs off a row of its parent menu), and it is the parent's own new size
    // that lays that row out, so the parent is placed first.
    if (auto anchor_window = component->get_containing_window()) {
      if (auto parent = std::dynamic_pointer_cast<PopupWindow>(anchor_window); parent and parent.get() != this) {
        parent->reanchor();
      }

      // The anchor may have been laid out again by the screen-wide change this
      // re-places after; a valid tree is what its location is read from.
      anchor_window->validate();
    }

    if (component->is_showing()) {
      auto origin = component->get_location_on_screen();
      set_location(origin.x + this->anchor_offset.x, origin.y + this->anchor_offset.y);
    }
  }

  // A popup is sized to its contents (PopupWindow::show packs it), and the
  // items may have changed size even with the anchor standing still.
  pack();
  fit_to_screen();
}

}
