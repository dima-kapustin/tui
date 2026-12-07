// The List: the DefaultListModel mutations, the ListSelectionModel modes
// (single, one interval, any set), the List's row geometry and mouse gestures,
// the cell renderer's measurement, and the theme keys the delegate installs.

#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/ListUI.h>
#include <tui++/terminal/Terminal.h>

#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace tui;

namespace {

std::shared_ptr<DefaultListModel> make_model(std::vector<std::string> items) {
  return std::make_shared<DefaultListModel>(std::move(items));
}

void test_default_list_model() {
  auto model = make_model({ "a", "b" });
  auto changes = 0;
  ChangeListener listener = [&](ChangeEvent &) {
    ++changes;
  };
  model->add_listener(listener);

  model->add_item("c");
  assert(model->get_size() == 3);
  model->insert_item_at("x", 1);
  assert(model->get_item_at(1) == "x");
  model->remove_item_at(1);
  model->set_items({ "one", "two" });
  assert(model->get_size() == 2);
  assert(model->get_item_at(0) == "one");
  assert(changes == 4);

  model->remove_listener(listener);
  model->remove_all_items();
  assert(model->get_size() == 0);
  assert(changes == 4);
}

void test_selection_model() {
  auto model = std::make_shared<ListSelectionModel>();
  auto changes = 0;
  ChangeListener listener = [&](ChangeEvent &) {
    ++changes;
  };
  model->add_listener(listener);

  // A plain select sets both gesture ends.
  model->set_selected_index(3);
  assert(model->get_min_selection_index() == 3);
  assert(model->get_max_selection_index() == 3);
  assert(model->get_anchor_selection_index() == 3);
  assert(model->get_lead_selection_index() == 3);
  assert(changes == 1);

  // The default mode keeps any set.
  model->add_selection_index(5);
  assert(model->get_selected_indices() == (std::vector<size_t> { 3, 5 }));
  model->remove_selection_index(3);
  assert(model->get_selected_indices() == (std::vector<size_t> { 5 }));

  // One interval keeps the run that holds the lead.
  model->add_selection_index(3);
  model->set_selection_mode(ListSelectionModel::SINGLE_INTERVAL_SELECTION);
  assert(model->get_selected_indices() == (std::vector<size_t> { 3 }));

  // A single selection keeps one row; an add replaces it.
  model->set_selection_mode(ListSelectionModel::SINGLE_SELECTION);
  model->add_selection_index(8);
  assert(model->get_selected_indices() == (std::vector<size_t> { 8 }));

  // Ranges are inclusive and accept either order in any multi-row mode.
  model->set_selection_mode(ListSelectionModel::MULTIPLE_INTERVAL_SELECTION);
  model->set_selection_interval(4, 2);
  assert(model->get_selected_indices() == (std::vector<size_t> { 2, 3, 4 }));
  assert(model->get_anchor_selection_index() == 2);
  assert(model->get_lead_selection_index() == 4);

  model->remove_selection_index(3);
  assert(model->get_selected_indices() == (std::vector<size_t> { 2, 4 }));

  // A contents change drops the rows past the new end.
  assert(model->retain_selection_below(4));
  assert(model->get_selected_indices() == (std::vector<size_t> { 2 }));
  assert(not model->retain_selection_below(4));

  model->clear_selection();
  assert(model->is_selection_empty());
  assert(model->get_min_selection_index() == ListSelectionModel::NO_SELECTION);

  model->remove_listener(listener);
}

void test_list_component() {
  auto empty = make_component<List>();
  assert(empty->get_item_count() == 0);

  auto list = make_component<List>(make_model({ "one", "two", "six" }));
  assert(list->get_ui());
  assert(list->get_item_count() == 3);
  assert(list->get_background_color().has_value());
  assert(list->get_foreground_color().has_value());
  assert(laf::LookAndFeel::get<std::optional<Color>>("List.BackgroundColor").has_value());
  assert(laf::LookAndFeel::get<std::optional<Color>>("List.SelectionBackground").has_value());

  auto metrics = screen.get_text_metrics();
  auto margin = laf::LookAndFeel::get<Insets>("List.margin");
  assert(list->get_preferred_size().height == 3 * metrics->get_line_height());
  assert(list->get_preferred_size().width == metrics->get_width("one") + margin.left + margin.right);

  // Row hit-testing: the row height is one cell on the text screen.
  assert(list->get_index_at(0) == 0);
  assert(list->get_index_at(2) == 2);
  assert(not list->get_index_at(3));
  assert(not list->get_index_at(-1));

  // A press selects the row; a release over it fires the pick.
  auto actions = 0;
  list->add_listener([&](ActionEvent &) {
    ++actions;
  });
  auto press = MousePressEvent { list, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, 0, 1, false };
  list->dispatch_event(press);
  assert(list->get_selected_index() == 1);
  auto release = MousePressEvent { list, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 1, false };
  list->dispatch_event(release);
  assert(actions == 1);

  // A release over another row is not a pick.
  auto second_press = MousePressEvent { list, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, 0, 0, false };
  list->dispatch_event(second_press);
  assert(list->get_selected_index() == 0);
  auto second_release = MousePressEvent { list, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 1, false };
  list->dispatch_event(second_release);
  assert(actions == 1);

  // Ctrl adds a row to the selection; Shift extends the interval from the
  // anchor (the row the last plain press selected).
  auto ctrl_press = MousePressEvent { list, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::CTRL_DOWN | InputEvent::LEFT_BUTTON_DOWN, 0, 1, false };
  list->dispatch_event(ctrl_press);
  assert((list->get_selection_model()->get_selected_indices() == std::vector<size_t> { 0, 1 }));
  auto ctrl_release = MousePressEvent { list, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, 0, 1, false };
  list->dispatch_event(ctrl_release);
  assert(actions == 2);

  auto shift_press = MousePressEvent { list, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::SHIFT_DOWN | InputEvent::LEFT_BUTTON_DOWN, 0, 2, false };
  list->dispatch_event(shift_press);
  assert((list->get_selection_model()->get_selected_indices() == std::vector<size_t> { 1, 2 }));

  // A model with fewer items clamps the selection and re-measures the content.
  list->set_selected_index(1);
  list->set_model(make_model({ "only" }));
  assert(list->get_item_count() == 1);
  assert(not list->get_selected_index());
  assert(list->get_preferred_size().height == metrics->get_line_height());

  // A renderer decides the row content and its width.
  struct FixedRenderer: ListCellRenderer {
    int width = 0;
    int get_preferred_width(ListCellMeasure const &) const override {
      return this->width;
    }
    void paint_cell(Graphics &, ListCellContext const &) const override {
    }
  };
  auto renderer = std::make_shared<FixedRenderer>();
  renderer->width = 7;
  list->set_cell_renderer(renderer);
  assert(list->get_cell_renderer() == renderer);
  assert(list->get_preferred_size().width == 7 + margin.left + margin.right);
}

}

void test_List() {
  terminal.set_type("text");
  test_default_list_model();
  test_selection_model();
  test_list_component();
  std::fprintf(stderr, "test_List: ok\n");
}
