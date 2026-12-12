#pragma once

// Viewport - the window through which a (larger) "view" component is seen.
// The view is a regular child positioned at (-view_position); painting, mouse
// hit-testing and repaints flow through the normal component machinery, so only
// the intersection with the viewport is ever drawn. Scrolling repositions the
// child and repaints.
//
// A state change -- the view position, the view size, the extent or the view
// itself -- fires a ChangeEvent. A component that reacts to the viewport
// installs a ChangeListener.

#include <tui++/Component.h>
#include <tui++/event/ChangeEvent.h>

namespace tui {

class Viewport: public ComponentExtension<Component, ChangeEvent> {
  using base = ComponentExtension<Component, ChangeEvent>;

public:
  // The exposed cells take the theme's viewport color; re-read on a live
  // look-and-feel switch through update_ui.
  void update_ui() override;

  // The component displayed through this viewport (at most one).
  void set_view(const std::shared_ptr<Component> &view);
  std::shared_ptr<Component> get_view() const {
    return this->view;
  }

  // Position of the top-left visible corner, in view coordinates.
  void set_view_position(int x, int y);
  void set_view_position(Point const &position) {
    set_view_position(position.x, position.y);
  }

  Point get_view_position() const {
    return this->view_position;
  }

  // The full size of the view content (cells on the text screen). Decided by
  // the ScrollPane layout (which honors the view's Scrollable contract).
  void set_view_size(int width, int height);
  void set_view_size(Dimension const &size) {
    set_view_size(size.width, size.height);
  }

  Dimension get_view_size() const {
    return this->view_size;
  }

  // The visible area of the viewport itself.
  Dimension get_extent_size() const {
    return { get_width(), get_height() };
  }

  // Resizes the viewport and fires ChangeEvent. A layout must use this instead
  // of set_bounds/set_size: those bypass the notification, so a lazily
  // measured or windowed view would keep a stale window.
  void set_extent(int width, int height);

  // Scrolls so that `rect` (view coordinates) is visible, keeping it as close
  // to the current position as possible.
  void scroll_rect_to_visible(Rectangle const &rect);

  std::string to_string() const override {
    return describe("viewport");
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

protected:
  virtual void paint(Graphics &g) override;

private:
  void clamp_view_position();
  void place_view();
  void fire_state_changed();

  std::shared_ptr<Component> view;
  Point view_position { };
  Dimension view_size { };
};

}
