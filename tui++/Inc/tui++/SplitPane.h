#pragma once

#include <tui++/Component.h>
#include <tui++/Layout.h>
#include <tui++/Orientation.h>
#include <tui++/Rectangle.h>

#include <memory>
#include <optional>
#include <string>

namespace tui {

namespace laf {
class SplitPaneUI;
}

class SplitPaneDragObserver;

// Two components separated by a draggable divider. A horizontal split puts the
// components side by side (a vertical divider); a vertical split stacks them
// (a horizontal divider). Either side may be null, in which case the other
// fills the pane and no divider is drawn.
//
//   - The divider is a line: the theme's "SplitPane.Divider" border supplies
//     its stroke, color and thickness, and "SplitPane.BackgroundColor" fills
//     the band.
//   - The divider location is the leading component's extent in screen units.
//     The layout clamps it to the components' minimum sizes without changing
//     the request; an explicit zero or maximum collapses that side.
//   - The resize weight shares the extra space of a resize: 0 gives it all to
//     the trailing component, 1 to the leading one, 0.5 splits it.
//   - One-touch expandable puts two arrows on the divider: one collapses the
//     leading side, the other the trailing one; the arrow of a collapsed side
//     restores the location it had before.
class SplitPane: public Component {
  using base = Component;

public:
  // The one-touch arrows on the divider and the collapse state they toggle.
  // A collapsed side's arrow is the only one painted and restores that side.
  struct OneTouch {
    Rectangle leading;
    Rectangle trailing;
    bool leading_collapsed = false;
    bool trailing_collapsed = false;
  };

  void set_orientation(Orientation orientation);
  Orientation get_orientation() const {
    return this->orientation;
  }

  // The leading/trailing components. A null component is allowed; adding the
  // other side's component is rejected.
  void set_left_component(std::shared_ptr<Component> const &component);
  std::shared_ptr<Component> get_left_component() const {
    return this->left;
  }
  void set_right_component(std::shared_ptr<Component> const &component);
  std::shared_ptr<Component> get_right_component() const {
    return this->right;
  }

  void set_divider_location(int location);
  int get_divider_location() const {
    return this->divider_location;
  }

  void set_resize_weight(double weight);
  double get_resize_weight() const {
    return this->resize_weight;
  }

  void set_one_touch_expandable(bool expandable);
  bool is_one_touch_expandable() const {
    return this->one_touch;
  }

  // The divider band and its width along the split axis: one cell (the
  // mouse's unit) or the theme line's thickness, whichever is larger. The
  // bounds are empty when one side is missing.
  Rectangle get_divider_bounds() const;
  int get_divider_width() const;

  // The one-touch arrow geometry, when the feature is on, both sides exist and
  // the divider is long enough for two arrow cells.
  std::optional<OneTouch> get_one_touch() const;

  // Collapses the side to zero, or restores the location it had before the
  // collapse. The one-touch arrows call these.
  void toggle_leading();
  void toggle_trailing();

  std::string to_string() const override;

protected:
  SplitPane();

  void init() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  // The divider is the pane's own control: a reported cell whose centre lands
  // on its band targets the pane, not a child that overlaps the cell's edge.
  virtual MouseHit find_mouse_event_target(Rectangle const &cell) const override;

private:
  // The layout entry point (invoked by SplitPaneLayout::layout).
  void layout_split();
  int content_extent() const;
  int minimum_extent(Component const &component) const;
  // Rounds a location to the split axis's cell grid: the mouse reports cell
  // centres, so a divider between cells could not be clicked on sixel.
  int snap_location(int location) const;
  Rectangle get_divider_hit_bounds() const;
  bool on_press(int x, int y);
  void drag_to(int x, int y);
  void end_drag();
  void register_drag_observer();
  void unregister_drag_observer();

  Orientation orientation = Orientation::HORIZONTAL;
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  int divider_location = 0;
  double resize_weight = 0;
  bool one_touch = false;
  // The extent and both restores the last layout left: the resize weight
  // compares against the extent, and a collapse remembers where to return.
  int last_extent = -1;
  int leading_restore = 0;
  int trailing_restore = 0;
  // The pointer's offset inside the divider while it is dragged.
  bool dragging = false;
  int grab_offset = 0;
  std::shared_ptr<SplitPaneDragObserver> drag_observer;

  friend class SplitPaneDragObserver;
  friend class SplitPaneLayout;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);
};

// The pane's layout manager: the leading component, the divider band and the
// trailing component (insets-aware). With one side missing, the other fills
// the content area.
class SplitPaneLayout final: public Layout {
public:
  explicit SplitPaneLayout(SplitPane &pane) :
      pane(pane) {
  }

  std::optional<Dimension> get_preferred_layout_size(const std::shared_ptr<const Component> &target) override;
  std::optional<Dimension> get_minimum_layout_size(const std::shared_ptr<const Component> &target) override;
  std::optional<Dimension> get_maximum_layout_size(const std::shared_ptr<const Component> &) override {
    return { Dimension::max() };
  }
  void layout(const std::shared_ptr<Component> &target) override;
  // The split owns its two children; constraints cannot add a third.
  void add_layout_component(const std::shared_ptr<Component> &, const Constraints &) override {
  }
  void remove_layout_component(const std::shared_ptr<Component> &) override {
  }
  float get_layout_alignment_x(const std::shared_ptr<const Component> &) const override {
    return 0;
  }
  float get_layout_alignment_y(const std::shared_ptr<const Component> &) const override {
    return 0;
  }
  void invalidate_layout(const std::shared_ptr<const Component> &) override {
  }

private:
  SplitPane &pane;
};

}
