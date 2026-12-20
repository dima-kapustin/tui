// Exercises the TabbedPane: the tab list and selection model, content
// visibility and layout in both orientations, the mouse and keyboard rules,
// the ChangeEvent delivery and the painted strip.
#include <tui++/TabbedPane.h>

#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Frame.h>
#include <tui++/Insets.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SingleSelectionModel.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/PaintSnapshot.h>
#include <tui++/util/EnumFlags.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/InputEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace tui;

namespace {

void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, modifiers);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

void layout(std::shared_ptr<TabbedPane> const &pane, int width, int height) {
  pane->set_bounds(0, 0, width, height);
  pane->invalidate();
  pane->validate();
}

void test_tabs_and_selection() {
  auto pane = make_component<TabbedPane>();
  assert(pane->get_tab_count() == 0);
  assert(not pane->get_selected_index());
  assert(not pane->get_selected_component());
  assert(pane->get_orientation() == Orientation::HORIZONTAL);

  auto first = make_component<Panel>();
  auto second = make_component<Panel>();
  auto third = make_component<Panel>();
  pane->add_tab("First", first);
  assert(pane->get_tab_count() == 1);
  assert(pane->get_selected_index() == 0);
  assert(pane->get_selected_component() == first);
  assert(pane->get_title_at(0) == "First");
  assert(pane->get_component_at(0) == first);
  assert(pane->index_of_tab("First") == 0);
  assert(pane->index_of_component(first) == 0);
  assert(not pane->index_of_tab("Missing"));
  assert(not pane->index_of_component({ }));

  pane->add_tab("Second", second);
  pane->add_tab("Third", third);
  assert(pane->get_selected_index() == 0);
  pane->set_selected_index(1);
  assert(pane->get_selected_index() == 1);
  assert(pane->get_selected_component() == second);
  pane->set_selected_component(third);
  assert(pane->get_selected_index() == 2);
  pane->set_selected_component({ });
  assert(not pane->get_selected_index());
  pane->set_selected_index(1);

  // Inserting at or before the selected tab keeps the same tab selected.
  auto inserted = make_component<Panel>();
  pane->insert_tab(0, "Zero", inserted);
  assert(pane->get_tab_count() == 4);
  assert(pane->get_selected_index() == 2);
  assert(pane->get_selected_component() == second);
  assert(pane->get_title_at(0) == "Zero");
  assert(pane->get_component_at(0) == inserted);

  // The same component cannot back two tabs.
  auto duplicate = false;
  try {
    pane->add_tab("Dup", first);
  } catch (std::runtime_error const &) {
    duplicate = true;
  }
  assert(duplicate);
  assert(pane->get_tab_count() == 4);

  // Removing before the selection shifts it down to the same tab; removing
  // the selected one selects the next (the previous at the end). A removed
  // component is detached and visible again.
  pane->remove_tab(0);
  assert(pane->get_selected_index() == 1);
  assert(pane->get_selected_component() == second);
  assert(inserted->is_visible());
  assert(not inserted->get_parent());
  pane->remove_tab(1);
  assert(pane->get_tab_count() == 2);
  assert(pane->get_selected_component() == third);
  assert(pane->get_selected_index() == 1);
  assert(second->is_visible());
  assert(not second->get_parent());
  pane->remove_tab(1);
  assert(pane->get_tab_count() == 1);
  assert(pane->get_selected_component() == first);
  assert(pane->get_selected_index() == 0);

  // An out-of-range programmatic selection clears; a value written straight
  // to the model beyond the tab count is normalized to no selection.
  pane->set_selected_index(100);
  assert(not pane->get_selected_index());
  assert(not first->is_visible());
  pane->set_selected_index(0);
  assert(pane->get_selected_component() == first);
  pane->get_selection_model()->set_selected_index(99);
  assert(not pane->get_selected_index());
  assert(pane->get_selection_model()->get_selected_index() == SingleSelectionModel::NO_SELECTION);
  assert(not first->is_visible());
  pane->set_selected_index(0);
  assert(first->is_visible());

  // Removing every tab detaches the content and clears the selection.
  pane->add_tab("Again", second);
  assert(pane->get_tab_count() == 2);
  pane->remove_all_tabs();
  assert(pane->get_tab_count() == 0);
  assert(not pane->get_selected_index());
  assert(not first->get_parent());
  assert(not second->get_parent());
  assert(first->is_visible());
  assert(second->is_visible());
  pane->add_tab("New", third);
  assert(pane->get_selected_index() == 0);
  assert(pane->get_selected_component() == third);

  // Titles and enabled flags are plain tab data.
  pane->set_title_at(0, "Renamed");
  assert(pane->get_title_at(0) == "Renamed");
  assert(pane->is_tab_enabled_at(0));
  pane->set_tab_enabled_at(0, false);
  assert(not pane->is_tab_enabled_at(0));
}

void test_change_events() {
  auto changes = 0;
  auto pane = make_component<TabbedPane>();
  auto first = make_component<Panel>();
  auto second = make_component<Panel>();
  ChangeListener listener = [&](ChangeEvent &e) {
    assert(e.source.get() == pane.get());
    ++changes;
  };
  pane->add_listener(listener);

  // The first tab selects itself; adding a second tab is a list change with
  // the selection unchanged. Both fire once.
  pane->add_tab("One", first);
  assert(changes == 1);
  pane->add_tab("Two", second);
  assert(changes == 2);

  // Title and enabled changes repaint without a ChangeEvent, and selecting
  // the already-selected index is not a change.
  pane->set_title_at(0, "Renamed");
  pane->set_selected_index(0);
  assert(changes == 2);

  // Disabled tabs are skipped by the keys; a key that cannot move the
  // selection fires nothing.
  pane->set_tab_enabled_at(1, false);
  assert(changes == 2);
  pane->set_selected_index(1);
  assert(changes == 3);
  pane->select_next_tab();
  assert(pane->get_selected_index() == 0);
  assert(changes == 4);
  pane->select_next_tab();
  assert(pane->get_selected_index() == 0);
  assert(changes == 4);
  pane->set_tab_enabled_at(1, true);
  pane->select_next_tab();
  assert(pane->get_selected_index() == 1);
  assert(changes == 5);
  pane->select_previous_tab();
  assert(pane->get_selected_index() == 0);
  assert(changes == 6);

  // Replacing the model adopts its selection through the same notification
  // path, and the old model no longer drives the pane.
  auto original = pane->get_selection_model();
  auto model = std::make_shared<SingleSelectionModel>();
  model->set_selected_index(1);
  pane->set_selection_model(model);
  assert(pane->get_selection_model() == model);
  assert(pane->get_selected_index() == 1);
  assert(changes == 7);
  auto const before = changes;
  original->set_selected_index(1);
  assert(changes == before);
  assert(pane->get_selected_index() == 1);
  model->set_selected_index(0);
  assert(pane->get_selected_index() == 0);
  assert(changes == before + 1);
  // An out-of-range index on the model normalizes to no selection and still
  // notifies once.
  model->set_selected_index(42);
  assert(not pane->get_selected_index());
  assert(model->get_selected_index() == SingleSelectionModel::NO_SELECTION);
  assert(changes == before + 2);

  // A listener may replace or mutate the tabs while the event is delivered:
  // the pane's state is already consistent when the event arrives.
  pane->add_listener([&](ChangeEvent &) {
    if (pane->get_tab_count() > 1 and pane->get_selected_index() == 1) {
      pane->remove_tab(1);
    }
  });
  model->set_selected_index(1);
  assert(pane->get_tab_count() == 1);
  assert(pane->get_selected_index() == 0);
}

void test_layout() {
  auto pane = make_component<TabbedPane>();
  auto first = make_component<Panel>();
  first->set_preferred_size(Dimension { 12, 4 });
  auto second = make_component<Panel>();
  second->set_preferred_size(Dimension { 8, 3 });
  pane->add_tab("First", first);
  pane->add_tab("Second", second);
  layout(pane, 30, 10);

  auto metrics = screen.get_text_metrics();
  auto const line = metrics->get_line_height();
  assert(first->is_visible());
  assert(not second->is_visible());

  auto strip = pane->get_tab_area_bounds();
  assert(strip.x == 0 and strip.y == 0 and strip.width == 30 and strip.height == line);
  auto first_bounds = pane->get_tab_bounds(0);
  auto second_bounds = pane->get_tab_bounds(1);
  assert(first_bounds.x == 0 and first_bounds.y == 0);
  assert(first_bounds.width == metrics->get_width("First") + 2 and first_bounds.height == line);
  assert(second_bounds.x == first_bounds.x + first_bounds.width);
  assert(second_bounds.width == metrics->get_width("Second") + 2);
  auto content = pane->get_content_bounds();
  assert(content.x == 0 and content.y == line and content.width == 30 and content.height == 10 - line);
  assert(first->get_bounds() == content);
  assert(pane->get_tab_index_at(first_bounds.x + 1, 0) == 0);
  assert(pane->get_tab_index_at(second_bounds.x, 0) == 1);
  assert(not pane->get_tab_index_at(0, line));
  assert(pane->get_tab_bounds(99).empty());

  // Switching hides the old content and lays the new one out in the same
  // content area.
  pane->set_selected_index(1);
  assert(not first->is_visible());
  assert(second->is_visible());
  pane->validate();
  assert(second->get_bounds() == content);

  // Vertical: the strip is a uniform left column and the content sits to its
  // right.
  pane->set_orientation(Orientation::VERTICAL);
  pane->invalidate();
  pane->validate();
  assert(pane->get_orientation() == Orientation::VERTICAL);
  strip = pane->get_tab_area_bounds();
  auto const widest = std::max(metrics->get_width("First"), metrics->get_width("Second")) + 2;
  assert(strip.x == 0 and strip.y == 0 and strip.width == widest and strip.height == 10);
  auto top = pane->get_tab_bounds(0);
  auto bottom = pane->get_tab_bounds(1);
  assert(top.x == 0 and top.y == 0 and top.width == widest and top.height == line);
  assert(bottom.x == 0 and bottom.y == line and bottom.width == widest and bottom.height == line);
  content = pane->get_content_bounds();
  assert(content.x == widest and content.y == 0 and content.width == 30 - widest and content.height == 10);
  assert(second->get_bounds() == content);
  assert(not first->is_visible());
  assert(pane->get_tab_index_at(1, 0) == 0);
  assert(pane->get_tab_index_at(1, line) == 1);
  assert(not pane->get_tab_index_at(widest, 0));

  // Preferred size: the strip plus the selected content's preferred size.
  pane->set_orientation(Orientation::HORIZONTAL);
  pane->invalidate();
  pane->validate();
  auto const preferred = pane->get_preferred_size();
  auto const strip_width = metrics->get_width("First") + 2 + metrics->get_width("Second") + 2;
  assert(preferred.width == std::max(strip_width, 8));
  assert(preferred.height == line + 3);
  pane->set_orientation(Orientation::VERTICAL);
  pane->invalidate();
  auto const vertical_preferred = pane->get_preferred_size();
  assert(vertical_preferred.width == widest + 8);
  assert(vertical_preferred.height == std::max(2 * line, 3));
}

void test_overflow() {
  auto pane = make_component<TabbedPane>();
  pane->add_tab("First", make_component<Panel>());
  pane->add_tab("Second", make_component<Panel>());
  pane->add_tab("Third", make_component<Panel>());

  // Every tab shrinks to share the strip; the rounded shares leave no gap.
  layout(pane, 10, 5);
  auto total = 0;
  for (auto i = size_t { 0 }; i < pane->get_tab_count(); ++i) {
    auto const bounds = pane->get_tab_bounds(i);
    assert(not bounds.empty());
    assert(bounds.width >= 3);
    assert(bounds.x >= 0 and bounds.right() <= 10);
    total += bounds.width;
  }
  assert(total == 10);

  // Even the minimum widths do not fit: a run around the selected tab is
  // shown and the rest keep empty rectangles.
  pane->set_selected_index(2);
  layout(pane, 7, 5);
  assert(pane->get_tab_bounds(0).empty());
  auto const middle = pane->get_tab_bounds(1);
  auto const last = pane->get_tab_bounds(2);
  assert(not middle.empty() and not last.empty());
  assert(middle.x == 0 and middle.width == 3);
  assert(last.x == 3 and last.width == 3);
  assert(last.right() <= 7);
}

void test_mouse_selection() {
  auto pane = make_component<TabbedPane>();
  auto first = make_component<Panel>();
  auto second = make_component<Panel>();
  pane->add_tab("First", first);
  pane->add_tab("Second", second);
  pane->add_tab("Third", nullptr);
  pane->set_tab_enabled_at(2, false);
  layout(pane, 40, 8);

  auto const second_bounds = pane->get_tab_bounds(1);
  auto press = MousePressEvent { pane, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, second_bounds.x + 1, second_bounds.y, false };
  pane->dispatch_event(press);
  assert(pane->get_selected_index() == 1);
  assert(second->is_visible() and not first->is_visible());

  // A disabled tab ignores the press.
  auto const third_bounds = pane->get_tab_bounds(2);
  auto disabled_press = MousePressEvent { pane, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, third_bounds.x, third_bounds.y, false };
  pane->dispatch_event(disabled_press);
  assert(pane->get_selected_index() == 1);

  // A press in the content area is not a tab press.
  auto const content = pane->get_content_bounds();
  auto content_press = MousePressEvent { pane, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, content.x, content.y, false };
  pane->dispatch_event(content_press);
  assert(pane->get_selected_index() == 1);

  // Vertical strip: the tabs are stacked and hit-tested down the column.
  pane->set_orientation(Orientation::VERTICAL);
  pane->invalidate();
  pane->validate();
  auto const first_bounds = pane->get_tab_bounds(0);
  auto vertical_press = MousePressEvent { pane, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, first_bounds.x + first_bounds.width / 2, first_bounds.y + first_bounds.height / 2, false };
  pane->dispatch_event(vertical_press);
  assert(pane->get_selected_index() == 0);
  assert(first->is_visible() and not second->is_visible());
}

void test_keyboard_navigation() {
  auto pane = make_component<TabbedPane>();
  auto first = make_component<Panel>();
  auto second = make_component<Panel>();
  auto third = make_component<Panel>();
  auto button = make_component<Button>("Inside");
  first->add(button);
  pane->add_tab("First", first);
  pane->add_tab("Second", second);
  pane->add_tab("Third", third);
  pane->set_tab_enabled_at(1, false);

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 12 });
  frame->add(pane);
  frame->set_visible(true);
  drain();
  pane->request_focus(FocusEvent::Cause::ACTIVATION);
  assert(pane->is_focus_owner());

  dispatch_key(frame, KeyEvent::VK_PAGE_DOWN, InputEvent::CTRL_DOWN);
  assert(pane->get_selected_index() == 2); // Second is disabled
  dispatch_key(frame, KeyEvent::VK_PAGE_DOWN, InputEvent::CTRL_DOWN);
  assert(pane->get_selected_index() == 0); // wraps around
  dispatch_key(frame, KeyEvent::VK_PAGE_UP, InputEvent::CTRL_DOWN);
  assert(pane->get_selected_index() == 2); // wraps backwards

  // The binding sits on the ancestor map, so it also fires while a content
  // component of the selected tab holds the focus. Hiding the old content
  // moves the focus out of it.
  pane->set_selected_index(0);
  drain();
  button->request_focus(FocusEvent::Cause::ACTIVATION);
  assert(button->is_focus_owner());
  dispatch_key(frame, KeyEvent::VK_PAGE_DOWN, InputEvent::CTRL_DOWN);
  assert(pane->get_selected_index() == 2);
  assert(not first->is_visible());
  assert(not button->is_focus_owner());

  frame->set_visible(false);
  drain();
}

void test_paint() {
  auto dimension = screen.get_size();
  auto frame = make_component<Frame>();
  frame->set_size(dimension);
  auto host = frame->get_content_pane();
  host->set_layout(std::make_shared<BorderLayout>());

  auto pane = make_component<TabbedPane>();
  auto first = make_component<Panel>();
  first->set_preferred_size(Dimension { 10, 4 });
  auto second = make_component<Panel>();
  second->set_preferred_size(Dimension { 10, 4 });
  pane->add_tab("First", first);
  pane->add_tab("Second", second);
  pane->add_tab("Disabled", nullptr);
  pane->set_tab_enabled_at(2, false);
  host->add(pane, BorderLayout::CENTER);
  frame->set_visible(true);
  drain();

  auto selected_background = laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.SelectedBackgroundColor");
  auto selected_foreground = laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.SelectedForegroundColor");
  auto tab_background = laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.BackgroundColor");
  auto tab_foreground = laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.ForegroundColor");
  auto disabled_foreground = laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.DisabledForegroundColor");
  assert(selected_background and selected_foreground and tab_background and tab_foreground and disabled_foreground);

  auto const metrics = screen.get_text_metrics();
  auto const margin = laf::LookAndFeel::get<Insets>(pane.get(), "TabbedPane.Tab.Margin", Insets { 0, 1, 0, 1 });
  auto const origin = pane->get_location_on_screen();
  auto check_title = [&](util::PaintSnapshot const &snapshot, size_t index, std::string_view title,
                         std::optional<Color> const &foreground, std::optional<Color> const &background, bool underline,
                         HorizontalAlignment alignment = HorizontalAlignment::CENTER) {
    auto const bounds = pane->get_tab_bounds(index);
    assert(not bounds.empty());
    auto const inner_width = bounds.width - margin.width();
    auto const inner_height = bounds.height - margin.height();
    auto const text_width = metrics->get_width(title);
    auto text_x = origin.x + bounds.x + margin.left;
    if (alignment == HorizontalAlignment::CENTER) {
      text_x += std::max(0, (inner_width - text_width) / 2);
    } else if (alignment == HorizontalAlignment::RIGHT or alignment == HorizontalAlignment::TRAILING) {
      text_x += std::max(0, inner_width - text_width);
    }
    auto const text_y = origin.y + bounds.y + margin.top + (inner_height - metrics->get_line_height()) / 2;
    for (auto i = 0; i < text_width; ++i) {
      auto const &cell = snapshot.at(text_x + i, text_y);
      assert(cell.glyph == std::string(1, title[size_t(i)]));
      assert(cell.foreground == foreground);
      assert(cell.background == background);
      assert(bool(cell.attributes & Attribute::UNDERLINE) == underline);
    }
  };

  auto snapshot = util::PaintSnapshot::capture(dimension);
  // A showing window may have handed the focus to its first focusable
  // component already; the underline follows is_focus_owner() either way.
  auto const focused_before = pane->is_focus_owner();
  check_title(snapshot, 0, "First", selected_foreground, selected_background, focused_before);
  check_title(snapshot, 1, "Second", tab_foreground, tab_background, false);
  check_title(snapshot, 2, "Disabled", disabled_foreground, tab_background, false);
  // The fill reaches the tab's corner cells, not only the title.
  auto const before_focus = pane->get_tab_bounds(0);
  assert(snapshot.at(origin.x + before_focus.x, origin.y + before_focus.y).background == selected_background);

  // The focused pane underlines the selected tab's title only.
  pane->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  assert(pane->is_focus_owner());
  snapshot = util::PaintSnapshot::capture(dimension);
  check_title(snapshot, 0, "First", selected_foreground, selected_background, true);
  check_title(snapshot, 1, "Second", tab_foreground, tab_background, false);

  // Vertical: the titles move into the left column and keep their colors.
  pane->set_orientation(Orientation::VERTICAL);
  pane->invalidate();
  pane->validate();
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  check_title(snapshot, 0, "First", selected_foreground, selected_background, true);
  check_title(snapshot, 1, "Second", tab_foreground, tab_background, false);
  assert(pane->get_tab_bounds(0).x == pane->get_tab_bounds(1).x);
  assert(pane->get_tab_bounds(0).y < pane->get_tab_bounds(1).y);

  // In the uniform-width vertical column the titles align left or right
  // inside their tab; the default is centered, and LEADING/TRAILING follow
  // LEFT/RIGHT.
  assert(pane->get_tab_alignment() == HorizontalAlignment::CENTER);
  pane->set_tab_alignment(HorizontalAlignment::LEFT);
  drain();
  assert(pane->get_tab_alignment() == HorizontalAlignment::LEFT);
  snapshot = util::PaintSnapshot::capture(dimension);
  check_title(snapshot, 0, "First", selected_foreground, selected_background, true, HorizontalAlignment::LEFT);
  check_title(snapshot, 1, "Second", tab_foreground, tab_background, false, HorizontalAlignment::LEFT);
  pane->set_tab_alignment(HorizontalAlignment::RIGHT);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  check_title(snapshot, 0, "First", selected_foreground, selected_background, true, HorizontalAlignment::RIGHT);
  check_title(snapshot, 1, "Second", tab_foreground, tab_background, false, HorizontalAlignment::RIGHT);
  pane->set_tab_alignment(HorizontalAlignment::LEADING);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  check_title(snapshot, 0, "First", selected_foreground, selected_background, true, HorizontalAlignment::LEFT);
  pane->set_tab_alignment(HorizontalAlignment::TRAILING);
  drain();
  snapshot = util::PaintSnapshot::capture(dimension);
  check_title(snapshot, 1, "Second", tab_foreground, tab_background, false, HorizontalAlignment::RIGHT);
  pane->set_tab_alignment(HorizontalAlignment::CENTER);

  frame->set_visible(false);
  drain();
}

void test_alignment_theme() {
  // The theme's alignment is installed until the program overrides it; the
  // override survives a UI reinstall, and the theme value returns afterwards.
  auto const previous = laf::LookAndFeel::get<std::string>("TabbedPane.Tab.Alignment", "CENTER");
  laf::LookAndFeel::put("TabbedPane.Tab.Alignment", std::string("RIGHT"));
  auto themed = make_component<TabbedPane>();
  assert(themed->get_tab_alignment() == HorizontalAlignment::RIGHT);
  auto overridden = make_component<TabbedPane>();
  overridden->set_tab_alignment(HorizontalAlignment::LEFT);
  overridden->update_ui();
  assert(overridden->get_tab_alignment() == HorizontalAlignment::LEFT);
  laf::LookAndFeel::put("TabbedPane.Tab.Alignment", previous);
  auto restored = make_component<TabbedPane>();
  assert(restored->get_tab_alignment() == parse_horizontal_alignment(previous, HorizontalAlignment::CENTER));
}

void test_theme_defaults() {
  // A bare theme carries every TabbedPane key: the UI installs the two pane
  // colors and the delegate reads the tab colors and margin.
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.BackgroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.ForegroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.BackgroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.ForegroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.SelectedBackgroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.SelectedForegroundColor"));
  assert(laf::LookAndFeel::get<std::optional<Color>>("TabbedPane.Tab.DisabledForegroundColor"));
  assert((laf::LookAndFeel::get<std::string>("TabbedPane.Tab.Alignment") == "CENTER"));
  assert((laf::LookAndFeel::get<Insets>("TabbedPane.Tab.Margin") == Insets { 0, 1, 0, 1 }));
}

}

void test_TabbedPane() {
  terminal.set_type("text");
  drain();

  test_tabs_and_selection();
  test_change_events();
  test_layout();
  test_overflow();
  test_mouse_selection();
  test_keyboard_navigation();
  test_paint();
  test_alignment_theme();
  test_theme_defaults();

  std::fprintf(stderr, "test_TabbedPane: ok\n");
}
