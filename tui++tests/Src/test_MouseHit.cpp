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
// The window lookup follows the same rule: a cell straddling a window's edge
// belongs to that window, so a modal dialog's border/grip cell cannot fall
// through to the window beneath and flash the dialog instead of resizing it.

#include <tui++/BorderLayout.h>
#include <tui++/Component.h>
#include <tui++/Dialog.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/SplitPane.h>
#include <tui++/Window.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>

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

// A screen with a configurable mouse cell, so the window hit test can be
// exercised at the pixel backend's geometry without swapping the screen.
class CellScreen: public Screen {
  Dimension cell;

public:
  explicit CellScreen(Dimension cell) :
      cell(cell) {
  }

  void add_window(std::shared_ptr<Window> const &window) {
    this->windows.emplace_back(window);
  }

  Point convert_mouse_point(int x, int y) const override {
    return { x * this->cell.width + this->cell.width / 2, y * this->cell.height + this->cell.height / 2 };
  }

  Dimension get_mouse_cell_size() const override {
    return this->cell;
  }

private:
  void run_event_loop() override {
  }

public:
  void run_modal_event_loop(std::shared_ptr<Window> const &) override {
  }

  std::unique_ptr<Graphics> get_graphics() override {
    return { };
  }

  std::unique_ptr<Graphics> get_graphics(Rectangle const &) override {
    return { };
  }

  std::shared_ptr<laf::LookAndFeel> get_look_and_feel() const override {
    return { };
  }

  std::shared_ptr<TextMetrics> get_text_metrics() const override {
    return { };
  }

  void refresh() override {
  }

  ~CellScreen() override = default;
};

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

  // A scroll bar is the pane's own control too: a cell whose centre lands on
  // a bar targets the bar even when the pixel layout makes it straddle the
  // viewport edge, where the deeper view inside the viewport would win it.
  auto pane = make_component<ScrollPane>();
  auto view = make_widget(0, 0, 0, 0);
  view->set_preferred_size(Dimension { 100, 500 });
  pane->set_viewport_view(view);
  pane->set_bounds(0, 0, 40, 40);
  pane->validate();
  auto vertical = pane->get_vertical_scroll_bar();
  auto horizontal = pane->get_horizontal_scroll_bar();
  assert(vertical->is_visible() and horizontal->is_visible());
  assert(vertical->get_bounds() == (Rectangle { 39, 0, 1, 40 }));
  assert(horizontal->get_bounds() == (Rectangle { 0, 39, 39, 1 }));
  assert(pane->get_mouse_event_target(Rectangle { 31, 10, 16, 20 }) == vertical and "a cell centred on the vertical bar targets the bar, not the viewport view");
  assert(pane->get_mouse_event_target(Rectangle { 5, 30, 16, 18 }) == horizontal and "a cell centred on the horizontal bar targets the bar, not the viewport view");
  assert(pane->get_mouse_event_target(Rectangle { 5, 5, 16, 20 }) == view and "a cell centred in the viewport targets the view");

  // A hidden bar is not a target: its old column belongs to the viewport now.
  pane->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_NEVER);
  pane->invalidate();
  pane->validate();
  assert(not vertical->is_visible());
  assert(pane->get_mouse_event_target(Rectangle { 31, 10, 16, 20 }) == view and "a hidden bar does not claim the cell");

  // A scroll bar at a pane edge keeps its cell even with the split pane above
  // it: the divider owns only the cell centred on its band, not the bar's cell
  // beside it.
  auto left_pane = make_component<Panel>();
  left_pane->set_layout(std::make_shared<BorderLayout>());
  auto bar_pane = make_component<ScrollPane>();
  auto bar_view = make_widget(0, 0, 0, 0);
  bar_view->set_preferred_size(Dimension { 100, 500 });
  bar_pane->set_viewport_view(bar_view);
  left_pane->add(bar_pane, BorderLayout::CENTER);
  auto split_with_bar = make_component<SplitPane>();
  split_with_bar->set_orientation(Orientation::HORIZONTAL);
  split_with_bar->set_left_component(left_pane);
  split_with_bar->set_right_component(make_widget(0, 0, 0, 0));
  split_with_bar->set_bounds(0, 0, 60, 20);
  split_with_bar->set_divider_location(40);
  split_with_bar->invalidate();
  split_with_bar->validate();
  auto bar = bar_pane->get_vertical_scroll_bar();
  assert(bar->is_visible());
  auto bar_left = left_pane->get_x() + bar_pane->get_x() + bar->get_x();
  auto bar_top = left_pane->get_y() + bar_pane->get_y() + bar->get_y();
  auto bar_cell = Rectangle { bar_left + bar->get_width() / 2 - 8, bar_top + bar->get_height() / 2 - 8, 16, 16 };
  assert(split_with_bar->get_mouse_event_target(bar_cell) == bar and "a scroll bar at the pane edge keeps its cell from the split pane");
  auto divider = split_with_bar->get_divider_bounds();
  assert(split_with_bar->get_mouse_event_target(Rectangle { divider.x + divider.width / 2 - 8, divider.y + divider.height / 2 - 8, 16, 16 }) == split_with_bar and "a cell centred on the divider targets the split pane");

  // Window lookup uses the same cell: the pixel layout leaves a dialog's last
  // row/column on a cell whose centre can fall just past the edge, and the
  // centre-only lookup sent the press to the frame beneath, which modality
  // then swallowed and flashed the dialog instead of starting the resize.
  terminal.set_type("text");
  auto under = make_component<Frame>();
  under->set_bounds(0, 0, 1280, 736);
  auto modal = make_component<Dialog>(under, "Dialog", Dialog::ModalityType::APPLICATION_MODAL);
  modal->set_bounds(354, 275, 572, 185);

  auto pixels = CellScreen { Dimension { 16, 32 } };
  pixels.add_window(under);
  pixels.add_window(modal);
  assert(pixels.get_window_at(920, 432) == modal and "a cell centred inside the dialog hits it");
  assert(pixels.get_window_at(920, 464) == modal and "a cell whose centre is past the dialog's bottom edge still hits it");
  assert(pixels.get_window_at(904, 464) == modal and "the dialog's bottom-left edge cell hits it");
  assert(pixels.get_window_at(360, 272) == modal and "a cell whose centre is above the dialog's top edge still hits it");
  assert(pixels.get_window_at(936, 464) == under and "a cell past the dialog's right edge hits the frame");
  assert(pixels.get_window_at(920, 496) == under and "a cell below the dialog's bottom edge hits the frame");

  auto points = CellScreen { Dimension { 1, 1 } };
  points.add_window(under);
  points.add_window(modal);
  assert(points.get_window_at(354, 275) == modal and "a one-unit cell on the dialog's corner hits it");
  assert(points.get_window_at(925, 459) == modal and "a one-unit cell on the dialog's far corner hits it");
  assert(points.get_window_at(926, 460) == under and "a one-unit cell past the dialog's corner hits the frame");
  assert(points.get_window_at(353, 275) == under and "a one-unit cell before the dialog hits the frame");

  std::fprintf(stderr, "test_MouseCellHit: ok\n");
}
