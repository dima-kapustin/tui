// Exercises the SplitPane geometry: both orientations, one missing side, the
// divider band, resize weight, the one-touch collapse/restore state, and each
// pane's border with its focus-following colors.
#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SplitPane.h>
#include <tui++/TextMetrics.h>
#include <tui++/border/LineBorder.h>
#include <tui++/border/TitledBorder.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/InputEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>

#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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

void set_pane_border(std::shared_ptr<Component> const &pane, std::shared_ptr<Border> const &border) {
  pane->set_border(border);
  pane->invalidate();
  pane->revalidate();
  pane->repaint();
}

std::shared_ptr<TitledBorder> make_titled_border(Component const &scope, std::string title, HorizontalAlignment alignment) {
  auto line = std::dynamic_pointer_cast<LineBorder>(laf::LookAndFeel::get_border(&scope, "SplitPane.Pane.Border"));
  if (not line) {
    auto color = laf::LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.ForegroundColor");
    if (not color) {
      color = scope.get_foreground_color();
    }
    line = std::make_shared<LineBorder>(Stroke::LIGHT, color);
  }
  return std::make_shared<TitledBorder>(
      std::move(line),
      laf::LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.FocusedColor"),
      std::move(title),
      laf::LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.TitleForegroundColor"),
      laf::LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.FocusedTitleForegroundColor"),
      laf::LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.TitleBackgroundColor"),
      laf::LookAndFeel::get<std::optional<Color>>(&scope, "SplitPane.Pane.FocusedTitleBackgroundColor"),
      alignment);
}

void test_horizontal() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_divider_location(20);
  layout(pane, 40, 10);

  auto left_pane = pane->get_left_pane();
  auto right_pane = pane->get_right_pane();
  assert(left_pane and right_pane);

  // 40 cells, a one-cell divider: 20 leading, 1 divider, 19 trailing. The
  // content sits inside the pane's one-cell border.
  assert(left_pane->get_bounds().x == 0 and left_pane->get_bounds().width == 20 and left_pane->get_bounds().height == 10);
  assert(left->get_bounds().x == 1 and left->get_bounds().y == 1 and left->get_bounds().width == 18 and left->get_bounds().height == 8);
  auto divider = pane->get_divider_bounds();
  assert(divider.x == 20 and divider.y == 0 and divider.width == 1 and divider.height == 10);
  assert(right_pane->get_bounds().x == 21 and right_pane->get_bounds().width == 19);
  assert(right->get_bounds().x == 1 and right->get_bounds().width == 17);

  // The components' minimum sizes do not bound the drag: an intermediate
  // location is kept as asked, so either side can be dragged narrow.
  pane->set_divider_location(1);
  relayout(pane);
  assert(left_pane->get_bounds().width == 1);
  pane->set_divider_location(38);
  relayout(pane);
  assert(right_pane->get_bounds().width == 1);

  // An explicit edge collapses that side (the one-touch arrows use this).
  pane->set_divider_location(0);
  relayout(pane);
  assert(left_pane->get_bounds().width == 0);
  pane->set_divider_location(1000);
  relayout(pane);
  assert(right_pane->get_bounds().width == 0);
}

void test_one_child_fills() {
  auto pane = make_component<SplitPane>();
  auto only = make_component<Panel>();
  pane->set_left_component(only);
  layout(pane, 30, 8);
  auto pane_component = pane->get_left_pane();
  assert(pane_component);
  assert(pane_component->get_bounds().x == 0 and pane_component->get_bounds().y == 0);
  assert(pane_component->get_bounds().width == 30 and pane_component->get_bounds().height == 8);
  assert(only->get_bounds().x == 1 and only->get_bounds().y == 1);
  assert(only->get_bounds().width == 28 and only->get_bounds().height == 6);
  assert(pane->get_divider_bounds().empty());

  // Moving the only child to the trailing side keeps the full area and the
  // left wrapper keeps its identity while it is hidden.
  pane->set_left_component({});
  pane->set_right_component(only);
  relayout(pane);
  auto trailing = pane->get_right_pane();
  assert(trailing);
  assert(trailing->get_bounds().width == 30 and trailing->get_bounds().height == 8);
  assert(only->get_bounds().width == 28 and only->get_bounds().height == 6);
  assert(pane->get_left_pane() == pane_component);
}

void test_vertical() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_orientation(Orientation::VERTICAL);
  pane->set_divider_location(10);
  layout(pane, 20, 40);

  auto top = pane->get_left_pane();
  auto bottom = pane->get_right_pane();
  assert(top and bottom);
  assert(top->get_bounds().x == 0 and top->get_bounds().width == 20 and top->get_bounds().height == 10);
  assert(left->get_bounds().y == 1 and left->get_bounds().height == 8);
  auto divider = pane->get_divider_bounds();
  assert(divider.y == 10 and divider.height == 1 and divider.width == 20);
  assert(bottom->get_bounds().y == 11 and bottom->get_bounds().height == 29);
  assert(right->get_bounds().y == 1 and right->get_bounds().height == 27);
}

void test_resize_weight() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_divider_location(20);
  layout(pane, 40, 10);
  auto leading = pane->get_left_pane();
  assert(leading);

  // Half of the ten extra cells goes to the leading side.
  pane->set_resize_weight(0.5);
  layout(pane, 50, 10);
  assert(leading->get_bounds().width == 25);

  // Zero gives every extra cell to the trailing side, one to the leading.
  pane->set_resize_weight(0);
  layout(pane, 60, 10);
  assert(leading->get_bounds().width == 25);
  pane->set_resize_weight(1);
  layout(pane, 70, 10);
  assert(leading->get_bounds().width == 35);

  // A collapsed side stays collapsed while the pane grows.
  pane->set_divider_location(0);
  relayout(pane);
  layout(pane, 80, 10);
  assert(leading->get_bounds().width == 0);

  // A backend switch rescales the screen units (cells to pixels); a location
  // set in the new units must not read as a collapsed trailing side.
  std::shared_ptr<Component> scaled_left;
  std::shared_ptr<Component> scaled_right;
  auto scaled = make_split(scaled_left, scaled_right);
  scaled->set_divider_location(20);
  layout(scaled, 40, 10);
  scaled->set_divider_location(200);
  layout(scaled, 400, 10);
  assert(scaled->get_left_pane()->get_bounds().width == 200);
}

void test_one_touch() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  auto leading = pane->get_left_pane();
  auto trailing = pane->get_right_pane();
  assert(leading and trailing);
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
  assert(leading->get_bounds().width == 0);
  assert(pane->get_one_touch()->leading_collapsed);
  pane->toggle_leading();
  relayout(pane);
  assert(leading->get_bounds().width == 20);

  // The trailing arrow does the same from the other edge.
  pane->toggle_trailing();
  assert(pane->get_one_touch()->trailing_collapsed);
  relayout(pane);
  assert(trailing->get_bounds().width == 0);
  assert(pane->get_one_touch()->trailing_collapsed);
  pane->toggle_trailing();
  relayout(pane);
  assert(trailing->get_bounds().width == 19);
}

void test_pane_borders() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  layout(pane, 40, 10);
  auto leading = pane->get_left_pane();
  auto trailing = pane->get_right_pane();
  assert(leading and trailing);

  // Each pane starts with the theme's single-line focus border.
  assert(std::dynamic_pointer_cast<TitledBorder>(leading->get_border()));
  assert(std::dynamic_pointer_cast<TitledBorder>(trailing->get_border()));

  // A custom border belongs to its pane and survives an orientation change:
  // orientation only lays the two panes out differently.
  auto custom = std::make_shared<LineBorder>(Stroke::LIGHT, Color { 1, 2, 3 });
  set_pane_border(leading, custom);
  relayout(pane);
  assert(leading->get_border() == custom);
  assert(std::dynamic_pointer_cast<TitledBorder>(trailing->get_border()));
  pane->set_orientation(Orientation::VERTICAL);
  relayout(pane);
  assert(leading->get_border() == custom);
  assert(std::dynamic_pointer_cast<TitledBorder>(trailing->get_border()));
  pane->set_orientation(Orientation::HORIZONTAL);
  relayout(pane);
  assert(leading->get_border() == custom);

  // A null border clears that side: the content reaches the pane edge.
  set_pane_border(trailing, nullptr);
  relayout(pane);
  assert(trailing->get_border() == nullptr);
  assert(right->get_bounds().x == 0);
  assert(right->get_bounds().width == trailing->get_bounds().width);

  // A titled border keeps its title; the line remains one cell.
  auto titled = make_titled_border(*pane, "Title", HorizontalAlignment::LEFT);
  set_pane_border(leading, titled);
  relayout(pane);
  assert(leading->get_border() == titled);
  auto insets = titled->get_border_insets(*leading);
  assert(insets.top == screen.get_text_metrics()->get_line_height());

  // Hiding the divider keeps the drag while a pane is framed; with no frame
  // either there is nothing to grab, so the split refuses the drag.
  pane->set_divider_rendered(false);
  assert(pane->can_drag());
  assert(not pane->get_one_touch());
  set_pane_border(leading, nullptr);
  relayout(pane);
  assert(not pane->can_drag());

  // A UI install replaces the theme border but keeps a custom one.
  auto fresh = make_split(left, right);
  layout(fresh, 40, 10);
  auto fresh_leading = fresh->get_left_pane();
  auto theme_border = fresh_leading->get_border();
  assert(std::dynamic_pointer_cast<TitledBorder>(theme_border));
  fresh->update_ui();
  assert(fresh_leading->get_border() != theme_border);
  assert(std::dynamic_pointer_cast<TitledBorder>(fresh_leading->get_border()));
  auto fresh_custom = std::make_shared<LineBorder>(Stroke::DOUBLE, Color { 4, 5, 6 });
  set_pane_border(fresh_leading, fresh_custom);
  fresh->update_ui();
  assert(fresh_leading->get_border() == fresh_custom);
}

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

std::pair<int, int> find(util::PaintSnapshot const &snapshot, std::string_view text) {
  auto size = snapshot.get_size();
  for (auto y = 0; y < size.height; ++y) {
    for (auto x = 0; x + int(text.size()) <= size.width; ++x) {
      auto match = true;
      for (auto k = std::size_t { 0 }; k < text.size(); ++k) {
        if (snapshot.at(x + int(k), y).glyph != std::string(1, text[k])) {
          match = false;
          break;
        }
      }
      if (match) {
        return { x, y };
      }
    }
  }
  return { -1, -1 };
}

void test_one_touch_on_borders() {
  std::shared_ptr<Component> left;
  std::shared_ptr<Component> right;
  auto pane = make_split(left, right);
  pane->set_divider_location(20);
  pane->set_divider_rendered(false);
  pane->set_one_touch_expandable(true);
  layout(pane, 40, 10);
  auto leading = pane->get_left_pane();
  auto trailing = pane->get_right_pane();
  assert(leading and trailing);

  // The arrows share one column centered on the seam where the two pane
  // borders meet, so the stacked plates line up.
  auto touch = pane->get_one_touch();
  assert(touch);
  auto seam = leading->get_bounds().x + leading->get_bounds().width;
  assert(touch->leading.x == touch->trailing.x);
  assert(touch->leading.x == seam - touch->leading.width / 2);
  assert(touch->leading.y != touch->trailing.y);

  // A collapsed side keeps its restore arrow on the split's edge.
  pane->toggle_leading();
  relayout(pane);
  auto collapsed = pane->get_one_touch();
  assert(collapsed and collapsed->leading_collapsed);
  assert(collapsed->leading.x == 0);
  pane->toggle_leading();
  relayout(pane);
  assert(not pane->get_one_touch()->leading_collapsed);

  pane->toggle_trailing();
  relayout(pane);
  auto trailing_collapsed = pane->get_one_touch();
  assert(trailing_collapsed and trailing_collapsed->trailing_collapsed);
  assert(trailing_collapsed->trailing.x + trailing_collapsed->trailing.width == pane->get_width());
  pane->toggle_trailing();
  relayout(pane);
  assert(not pane->get_one_touch()->trailing_collapsed);
}

void test_pane_focus_color() {
  auto dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_name("split focus frame");
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto left = make_component<Button>("left");
  auto right = make_component<Button>("right");
  auto pane = make_component<SplitPane>();
  pane->set_name("split");
  pane->set_divider_location(20);
  auto left_pane = pane->get_left_pane();
  auto right_pane = pane->get_right_pane();
  assert(left_pane and right_pane);
  set_pane_border(left_pane, make_titled_border(*pane, "Left", HorizontalAlignment::CENTER));
  set_pane_border(right_pane, make_titled_border(*pane, "Right", HorizontalAlignment::RIGHT));
  pane->set_left_component(left);
  pane->set_right_component(right);
  content->add(pane, BorderLayout::CENTER);
  frame->set_visible(true);
  drain();

  auto focused_color = laf::LookAndFeel::get<std::optional<Color>>("SplitPane.Pane.FocusedColor");
  auto normal_line = std::dynamic_pointer_cast<LineBorder>(laf::LookAndFeel::get_border(pane.get(), "SplitPane.Pane.Border"));
  auto focused_title_color = laf::LookAndFeel::get<std::optional<Color>>("SplitPane.Pane.FocusedTitleForegroundColor");
  auto title_color = laf::LookAndFeel::get<std::optional<Color>>("SplitPane.Pane.TitleForegroundColor");
  assert(focused_color and normal_line and normal_line->get_line_color());
  assert(focused_title_color and title_color);

  // The corner before a title is on the pane's top line; the title glyphs
  // carry the state's foreground.
  auto check = [&](util::PaintSnapshot const &snapshot, std::string_view title, std::optional<Color> const &line, std::optional<Color> const &foreground) {
    auto [x, y] = find(snapshot, title);
    assert(x >= 2 and y >= 0);
    assert((snapshot.at(x - 2, y).foreground == line));
    // The line alone frames the pane: no face fills the band, so the split's
    // own background stays behind the glyphs.
    assert(snapshot.at(x - 2, y).background == pane->get_background_color());
    assert((snapshot.at(x, y).foreground == foreground));
  };

  left->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  auto snapshot = util::PaintSnapshot::capture(dimension);
  check(snapshot, "Left", focused_color, focused_title_color);
  check(snapshot, "Right", normal_line->get_line_color(), title_color);

  right->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  check(snapshot, "Left", normal_line->get_line_color(), title_color);
  check(snapshot, "Right", focused_color, focused_title_color);

  // A centered title leaves equal padding on both sides (within a cell); a
  // right-aligned one ends in the padding cell before the right border.
  auto left_position = left_pane->get_location_on_screen();
  auto right_position = right_pane->get_location_on_screen();
  auto left_title_x = find(snapshot, "Left").first;
  auto left_gap = left_title_x - left_position.x;
  auto right_gap = left_position.x + left_pane->get_width() - (left_title_x + 4);
  assert(left_gap > 2);
  assert(std::max(left_gap, right_gap) - std::min(left_gap, right_gap) <= 1);
  auto right_title_x = find(snapshot, "Right").first;
  assert(right_position.x + right_pane->get_width() - (right_title_x + 5) == 2);

  // With the divider hidden, a press on an arrow drawn on a pane border
  // reaches the split (not the pane) and toggles that side.
  pane->set_divider_rendered(false);
  pane->set_one_touch_expandable(true);
  pane->validate();
  drain();
  auto click_arrow = [&](bool leading) {
    auto touch = pane->get_one_touch();
    assert(touch);
    auto rect = leading ? touch->leading : touch->trailing;
    screen.post<MousePressEvent>(pane, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, rect.x + rect.width / 2, rect.y + rect.height / 2, false);
    pane->dispatch_event(*screen.get_event_queue().pop());
    drain();
  };
  click_arrow(true);
  assert(pane->get_one_touch()->leading_collapsed);
  // The restore arrow sits on the split's edge.
  click_arrow(true);
  assert(not pane->get_one_touch()->leading_collapsed);

  frame->set_visible(false);
  drain();
}

void test_pane_click_focus() {
  auto dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_name("split pane click focus frame");
  frame->set_size(dimension);
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto split = make_component<SplitPane>();
  split->set_name("split click focus");
  split->set_divider_location(40);

  auto left = make_component<Panel>();
  left->set_layout(std::make_shared<BorderLayout>());
  auto left_row = make_component<Panel>();
  left_row->set_layout(std::make_shared<BorderLayout>());
  auto first = make_component<Button>("first");
  auto second = make_component<Button>("second");
  left_row->add(first, BorderLayout::WEST);
  left_row->add(second, BorderLayout::EAST);
  left->add(left_row, BorderLayout::NORTH);

  auto right = make_component<Panel>();
  right->set_layout(std::make_shared<BorderLayout>());
  auto right_button = make_component<Button>("right");
  right->add(right_button, BorderLayout::NORTH);

  split->set_left_component(left);
  split->set_right_component(right);
  content->add(split, BorderLayout::CENTER);
  frame->set_visible(true);
  drain();

  auto left_pane = split->get_left_pane();
  auto right_pane = split->get_right_pane();
  assert(left_pane and right_pane);

  auto click_pane = [&](std::shared_ptr<Component> const &pane) {
    auto bounds = pane->get_bounds();
    auto x = bounds.x + bounds.width / 2;
    auto y = bounds.y + bounds.height - 2;
    assert(bounds.contains(x, y));
    screen.post<MousePressEvent>(split, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, x, y, false);
    split->dispatch_event(*screen.get_event_queue().pop());
    drain();
  };

  right_button->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  assert(right_button->is_focus_owner());

  // A click on the left pane moves focus to its first focusable descendant,
  // skipping the structural panels between it and the buttons.
  click_pane(left_pane);
  assert(first->is_focus_owner());

  // A pane that already holds the focus keeps its focus owner when its empty
  // area is clicked: the second button stays focused, not the first.
  second->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  assert(second->is_focus_owner());
  click_pane(left_pane);
  assert(second->is_focus_owner());

  // A click on the other pane moves focus into that pane.
  click_pane(right_pane);
  assert(right_button->is_focus_owner());

  // A pane content that accepts presses itself (a panel with a context menu)
  // is still a click on the pane: the observer behind the split focuses the
  // pane's first focusable child.
  right->add_listener([](MousePressEvent &) {
  });
  second->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  assert(second->is_focus_owner());
  screen.post<MousePressEvent>(right, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, right->get_height() - 1, false);
  right->dispatch_event(*screen.get_event_queue().pop());
  drain();
  assert(right_button->is_focus_owner());

  // A press directly on a focusable child leaves that child to request its
  // own focus.
  screen.post<MousePressEvent>(first, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 0, false);
  first->dispatch_event(*screen.get_event_queue().pop());
  drain();
  assert(first->is_focus_owner());

  frame->set_visible(false);
  drain();
}

void test_theme() {
  auto theme = laf::LookAndFeel::get_current_theme();
  auto background = theme->get<std::optional<Color>>("SplitPane.BackgroundColor");
  assert(background.has_value());
  assert(theme->get_border("SplitPane.Divider"));
  auto pane_border = std::dynamic_pointer_cast<LineBorder>(theme->get_border("SplitPane.Pane.Border"));
  assert(pane_border and not pane_border->get_background_color());
  assert((theme->get<std::string>("SplitPane.Pane.TitleAlignment") == "LEFT"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.TitleForegroundColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedTitleForegroundColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.TitleBackgroundColor"));
  assert(theme->get<std::optional<Color>>("SplitPane.Pane.FocusedTitleBackgroundColor"));
}

}

void test_SplitPane() {
  terminal.set_type("text");
  test_horizontal();
  test_one_child_fills();
  test_vertical();
  test_resize_weight();
  test_one_touch();
  test_pane_borders();
  test_one_touch_on_borders();
  test_pane_focus_color();
  test_pane_click_focus();
  test_theme();
  std::fprintf(stderr, "test_SplitPane: ok\n");
}
