// Exercises the SplitPane geometry: both orientations, one missing side, the
// divider band, resize weight and the one-touch collapse/restore state.
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SplitPane.h>
#include <tui++/terminal/Terminal.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <cassert>
#include <cstdio>
#include <memory>

using namespace tui;

namespace {

std::shared_ptr<SplitPane> make_split(std::shared_ptr<Component> &left, std::shared_ptr<Component> &right) {
  auto pane = make_component<SplitPane>();
  left = make_component<Panel>();
  right = make_component<Panel>();
  left->set_minimum_size(Dimension { 5, 1 });
  right->set_minimum_size(Dimension { 7, 1 });
  pane->set_left_component(left);
  pane->set_right_component(right);
  return pane;
}

void layout(std::shared_ptr<SplitPane> const &pane, int width, int height) {
  pane->set_bounds(0, 0, width, height);
  pane->invalidate();
  pane->validate();
}

void relayout(std::shared_ptr<SplitPane> const &pane) {
  pane->invalidate();
  pane->validate();
}

void test_horizontal() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_divider_location(20);
  layout(pane, 40, 10);

  // 40 cells, a one-cell divider: 20 leading, 1 divider, 19 trailing.
  assert(left->get_bounds().x == 0 and left->get_bounds().width == 20 and left->get_bounds().height == 10);
  auto divider = pane->get_divider_bounds();
  assert(divider.x == 20 and divider.y == 0 and divider.width == 1 and divider.height == 10);
  assert(right->get_bounds().x == 21 and right->get_bounds().width == 19);

  // The components' minimum sizes do not bound the drag: an intermediate
  // location is kept as asked, so either side can be dragged narrow.
  pane->set_divider_location(1);
  relayout(pane);
  assert(left->get_bounds().width == 1);
  pane->set_divider_location(38);
  relayout(pane);
  assert(right->get_bounds().width == 1);

  // An explicit edge collapses that side (the one-touch arrows use this).
  pane->set_divider_location(0);
  relayout(pane);
  assert(left->get_bounds().width == 0);
  pane->set_divider_location(1000);
  relayout(pane);
  assert(right->get_bounds().width == 0);
}

void test_one_child_fills() {
  auto pane = make_component<SplitPane>();
  auto only = make_component<Panel>();
  pane->set_left_component(only);
  layout(pane, 30, 8);
  assert(only->get_bounds().x == 0 and only->get_bounds().y == 0);
  assert(only->get_bounds().width == 30 and only->get_bounds().height == 8);
  assert(pane->get_divider_bounds().empty());

  // Moving the only child to the trailing side keeps the full area.
  pane->set_left_component({});
  pane->set_right_component(only);
  relayout(pane);
  assert(only->get_bounds().width == 30 and only->get_bounds().height == 8);
}

void test_vertical() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_orientation(Orientation::VERTICAL);
  pane->set_divider_location(10);
  layout(pane, 20, 40);

  assert(left->get_bounds().x == 0 and left->get_bounds().width == 20 and left->get_bounds().height == 10);
  auto divider = pane->get_divider_bounds();
  assert(divider.y == 10 and divider.height == 1 and divider.width == 20);
  assert(right->get_bounds().y == 11 and right->get_bounds().height == 29);
}

void test_resize_weight() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_divider_location(20);
  layout(pane, 40, 10);

  // Half of the ten extra cells goes to the leading side.
  pane->set_resize_weight(0.5);
  layout(pane, 50, 10);
  assert(left->get_bounds().width == 25);

  // Zero gives every extra cell to the trailing side, one to the leading.
  pane->set_resize_weight(0);
  layout(pane, 60, 10);
  assert(left->get_bounds().width == 25);
  pane->set_resize_weight(1);
  layout(pane, 70, 10);
  assert(left->get_bounds().width == 35);

  // A collapsed side stays collapsed while the pane grows.
  pane->set_divider_location(0);
  relayout(pane);
  layout(pane, 80, 10);
  assert(left->get_bounds().width == 0);
}

void test_one_touch() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_divider_location(20);
  layout(pane, 40, 10);
  assert(not pane->get_one_touch());

  pane->set_one_touch_expandable(true);
  relayout(pane);
  auto touch = pane->get_one_touch();
  assert(touch);
  assert(not touch->leading_collapsed and not touch->trailing_collapsed);
  // Two one-cell arrows stacked in the divider's middle.
  assert(touch->leading.height == 1 and touch->trailing.height == 1);
  assert(touch->leading.x == 20 and touch->trailing.x == 20);
  assert(touch->leading.y + 1 == touch->trailing.y);

  // The leading arrow collapses and restores the previous location. The
  // collapsed state is visible to the next click before the layout pass runs.
  pane->toggle_leading();
  assert(pane->get_one_touch()->leading_collapsed);
  relayout(pane);
  assert(left->get_bounds().width == 0);
  assert(pane->get_one_touch()->leading_collapsed);
  pane->toggle_leading();
  relayout(pane);
  assert(left->get_bounds().width == 20);

  // The trailing arrow does the same from the other edge.
  pane->toggle_trailing();
  assert(pane->get_one_touch()->trailing_collapsed);
  relayout(pane);
  assert(right->get_bounds().width == 0);
  assert(pane->get_one_touch()->trailing_collapsed);
  pane->toggle_trailing();
  relayout(pane);
  assert(right->get_bounds().width == 19);
}

void test_theme() {
  auto theme = laf::LookAndFeel::get_current_theme();
  auto background = theme->get<std::optional<Color>>("SplitPane.BackgroundColor");
  assert(background.has_value());
  assert(theme->get_border("SplitPane.Divider"));
}

}

void test_SplitPane() {
  terminal.set_type("text");
  test_horizontal();
  test_one_child_fills();
  test_vertical();
  test_resize_weight();
  test_one_touch();
  test_theme();
  std::fprintf(stderr, "test_SplitPane: ok\n");
}
