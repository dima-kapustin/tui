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

class Border;
class Graphics;
class Panel;
class SplitPaneDragObserver;

// Two components separated by a draggable divider. A horizontal split puts the
// components side by side (a vertical divider); a vertical split stacks them
// (a horizontal divider). Either side may be null, in which case the other
// fills the pane and no divider is drawn.
//
//   - The divider is a line by default: the theme's "SplitPane.Divider"
//     border supplies its stroke, color and thickness, and
//     "SplitPane.BackgroundColor" fills the band. Hiding it removes the band;
//     the seam between the panes stays a one-cell drag target while a pane is
//     framed (see can_drag()).
//   - Each side is hosted in a pane wrapper that carries that pane's border.
//     Left unset, the wrapper draws the theme's "SplitPane.Pane" single-line
//     border, whose color follows the focus inside the pane.
//   - The divider location is the leading component's extent in screen units.
//     It is clamped only to the pane's extent, so either side can be dragged
//     to zero (collapsed) and the components' minimum sizes do not limit the
//     gesture.
//   - The resize weight shares the extra space of a resize: 0 gives it all to
//     the trailing component, 1 to the leading one, 0.5 splits it.
//   - One-touch expandable puts two arrows on the divider: one collapses the
//     leading side, the other the trailing one; the arrow of a collapsed side
//     restores the location it had before. When the divider is hidden and
//     both panes are framed, the arrows move to the facing edges of the panes'
//     borders and are painted after the panes.
class SplitPane: public Component {
  using base = Component;

public:
  // The one-touch arrow cells and the collapse state they toggle. A collapsed
  // side's arrow is the only one painted and restores that side.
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

  // Each pane may carry its own border. The split installs the left/right
  // pair for a horizontal split and the top/bottom pair for a vertical one;
  // changing the orientation re-maps the same slots. A null border clears
  // that side's frame. Left unset, the side uses the theme's focus-aware
  // single-line border.
  void set_left_pane_border(std::shared_ptr<Border> const &border);
  void set_right_pane_border(std::shared_ptr<Border> const &border);
  void set_top_pane_border(std::shared_ptr<Border> const &border);
  void set_bottom_pane_border(std::shared_ptr<Border> const &border);

  // The wrapper that hosts the pane's content (the pane's own border/insets
  // live here); the content is returned by get_left_component().
  std::shared_ptr<Component> get_left_pane() const;
  std::shared_ptr<Component> get_right_pane() const;

  // A rendered divider is the default. Hiding it removes its band; the seam
  // stays a one-cell drag target while a pane is framed, and when neither pane
  // has a border either, can_drag() is false.
  void set_divider_rendered(bool rendered);
  bool is_divider_rendered() const {
    return this->divider_rendered;
  }
  bool can_drag() const;

  // The pane's look delegate, so a border change can reinstall the panes.
  std::shared_ptr<laf::SplitPaneUI> get_ui() const;

  // The look-and-feel paints the face and the divider; the one-touch arrows on
  // a hidden divider sit on the pane borders, so they are painted over the
  // children here.
  void paint(Graphics &g) override;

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
  // mouse's unit) or the theme line's thickness, whichever is larger, and zero
  // when the divider is hidden. The bounds are empty when one side is missing
  // or the divider is hidden.
  Rectangle get_divider_bounds() const;
  int get_divider_width() const;

  // The one-touch arrow geometry, when the feature is on and both sides exist.
  // A hidden divider requires both panes framed; a rendered one needs room for
  // two arrow cells.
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
  std::shared_ptr<Panel> left_pane;
  std::shared_ptr<Panel> right_pane;
  // nullopt: the theme default; an engaged null: no border; a value: custom.
  std::optional<std::shared_ptr<Border>> left_border;
  std::optional<std::shared_ptr<Border>> right_border;
  std::optional<std::shared_ptr<Border>> top_border;
  std::optional<std::shared_ptr<Border>> bottom_border;
  int divider_location = 0;
  double resize_weight = 0;
  bool one_touch = false;
  bool divider_rendered = true;
  // The extent and both restores the last layout left: the resize weight
  // compares against the extent, and a collapse remembers where to return.
  int last_extent = -1;
  // set_divider_location since the last layout: the next layout keeps the
  // location instead of scaling it against the old extent.
  bool location_overridden = false;
  int leading_restore = 0;
  int trailing_restore = 0;
  // The pointer's offset inside the divider while it is dragged.
  bool dragging = false;
  int grab_offset = 0;
  std::shared_ptr<SplitPaneDragObserver> drag_observer;

  friend class SplitPaneDragObserver;
  friend class SplitPaneLayout;
  friend class laf::SplitPaneUI;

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
