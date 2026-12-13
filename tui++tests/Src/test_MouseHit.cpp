// The terminal reports the mouse as a whole cell, while the sixel screen lays
// components out in pixels with pixel-sized margins, borders and shadows. A
// widget's box therefore straddles two terminal cells, and the centre of the
// cell the pointer was reported in can fall just past the box (the widgets page
// switch: a 20 px box at y=250 has the lower cell's centre at y=270). The hit
// test must treat the reported cell as the pointer's region: the deepest
// accepting component overlapping the cell is the target, so the widget stays
// clickable from either cell, and a container does not steal the press.
// Between widgets at the same depth the one containing the cell's centre
// wins. A one-unit cell (the text screen's report) keeps the point semantics.

#include <tui++/Component.h>
#include <tui++/Panel.h>
#include <tui++/SplitPane.h>
#include <tui++/event/MouseEvent.h>

#include <cassert>
#include <cstdio>
#include <memory>

using namespace tui;

namespace tui {

// A panel that accepts mouse events and exposes the protected hit test.
class MouseHitPanel: public Panel {
protected:
  MouseHitPanel() = default;

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);

public:
  using Component::get_mouse_event_target;
};

}

namespace {

std::shared_ptr<Panel> make_widget(int x, int y, int width, int height) {
  auto widget = make_component<Panel>();
  widget->add_listener([](MousePressEvent &) { });
  widget->set_location(x, y);
  widget->set_size(width, height);
  return widget;
}

}

void test_MouseCellHit() {
  std::fprintf(stderr, "test_MouseCellHit: the reported terminal cell is the pointer's region\n");

  auto root = make_component<MouseHitPanel>();
  root->add_listener([](MousePressEvent &) { });
  root->set_size({ 100, 300 });

  // The sixel switch's box: 20 units tall at y=250, so the upper cell's
  // centre (250) is its top edge and the lower cell's centre (270) is one
  // unit below its bottom, yet both cells overlap it.
  auto widget = make_widget(0, 250, 100, 20);
  root->add(widget);

  assert(root->get_mouse_event_target(Rectangle { 5, 240, 10, 20 }) == widget and "the cell centred on the top edge targets the widget");
  assert(root->get_mouse_event_target(Rectangle { 5, 260, 10, 20 }) == widget and "a cell whose centre is just past the box still overlaps it and targets the widget");
  assert(root->get_mouse_event_target(Rectangle { 5, 200, 10, 20 }) == root and "a cell away from the widget targets the container");
  assert(root->get_mouse_event_target(Rectangle { 50, 250, 1, 1 }) == widget and "a one-unit cell inside the box targets the widget");
  assert(root->get_mouse_event_target(Rectangle { 50, 270, 1, 1 }) == root and "a one-unit cell past the box targets the container");

  // Two widgets sharing the reported cell: the one under the cell's centre
  // wins, not the first or the larger sibling.
  auto left = make_widget(0, 0, 6, 10);
  auto right = make_widget(6, 0, 14, 10);
  root->add(left);
  root->add(right);
  assert(root->get_mouse_event_target(Rectangle { 0, 0, 20, 10 }) == right and "the widget containing the cell centre wins between siblings");

  // A split pane's divider is one cell wide, but the pane's origin can be a
  // few pixels off the terminal cell grid (the frame border). A reported cell
  // then straddles the divider and both children by a few pixels; the cell's
  // centre is on the divider, so the pane must keep the press instead of a
  // deeper child. Without this the divider is not grabbable on sixel.
  auto split = make_component<SplitPane>();
  split->set_orientation(Orientation::HORIZONTAL);
  split->set_left_component(make_widget(0, 0, 0, 0));
  split->set_right_component(make_widget(0, 0, 0, 0));
  split->set_bounds(0, 0, 100, 100);
  split->set_divider_location(50);
  split->invalidate();
  split->validate();
  auto divider_target = split->get_mouse_event_target(Rectangle { 42, 34, 16, 32 });
  assert(divider_target.get() == split.get() and "a cell centred on the divider targets the split pane, not a child edge");

  std::fprintf(stderr, "test_MouseCellHit: ok\n");
}
