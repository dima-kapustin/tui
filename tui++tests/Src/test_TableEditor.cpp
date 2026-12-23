// Exercises the table's component cell editors: per-column editor resolution,
// the typed commit of the default text editor, and the combo box and check box
// gestures. The table geometry and the default editor are covered by test_Table;
// this file drives the editor gestures only.
#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/Frame.h>
#include <tui++/Insets.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/TextField.h>

#include <tui++/table/CheckBoxCellEditor.h>
#include <tui++/table/ComboBoxCellEditor.h>
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static CellValue const &value_at(TableModel const &model, size_t row, size_t column) {
  auto const *value = model.get_value_at(row, column);
  return value ? *value : empty_cell_value();
}

static std::string text_at(Table const &table, size_t row, size_t column) {
  return std::string(table.get_text_at(row, column, table.get_value_at(row, column)));
}

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

static void dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, modifiers);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
}

static void dispatch_typed(std::shared_ptr<Frame> const &frame, Char c) {
  drain();
  screen.post<KeyEvent>(frame, c, InputEvent::NO_MODIFIERS);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
}

// A full click through the window hit-testing: press, release, then the click
// with the terminal's count. The press must reach the component under the
// pointer, so the editor overlay taking the second click is observable.
static void window_click(std::shared_ptr<Frame> const &frame, Point const &point, unsigned click_count) {
  drain();
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, point.x, point.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, point.x, point.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MouseClickEvent>(frame, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, point.x, point.y, click_count, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

void test_TableEditor() {
  terminal.set_type("text");

  // Column 0 is the table's default text editor, column 1 a check box and
  // column 2 a combo box. The combo's item texts differ from their values, so
  // a commit proves the value path rather than the display text.
  auto check_box_editor = std::make_shared<CheckBoxCellEditor>();
  auto combo_editor = std::make_shared<ComboBoxCellEditor>(std::vector<ComboBoxCellEditor::Item> {
      { "Idle", int64_t { 0 } },
      { "Busy", int64_t { 2 } },
      { "Done", int64_t { 3 } },
  });
  auto model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { int64_t { 7 }, false, int64_t { 0 } },
      { int64_t { 8 }, true, int64_t { 3 } },
      { int64_t { 9 }, false, int64_t { 0 } },
  });
  auto columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Count", 6, { } },
      { "Enabled", 7, { }, TableColumn::UNASSIGNED_MODEL_COLUMN, check_box_editor },
      { "Status", 6, { }, TableColumn::UNASSIGNED_MODEL_COLUMN, combo_editor },
  });

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto table = make_component<Table>();
  pane->set_viewport_view(table);
  table->set_model(model);
  table->set_column_model(columns);

  // A combo edit on a table that is not yet showing has no popup location; it
  // must start without throwing and without opening the dropdown.
  table->start_editing(0, 2);
  CHECK(table->is_editing());
  CHECK(not combo_editor->get_combo_box()->is_popup_visible());
  table->stop_editing(false, false);
  CHECK(not table->is_editing());

  frame->set_visible(true);
  frame->validate();
  table->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(table->is_focus_owner());

  // ---- per-column resolution ----
  auto default_editor = table->get_cell_editor();
  CHECK(default_editor);
  CHECK(table->get_cell_editor(0) == default_editor);
  CHECK(table->get_cell_editor(1) == check_box_editor);
  CHECK(table->get_cell_editor(2) == combo_editor);
  CHECK(not table->get_cell_editor(1)->get_text_field());
  CHECK(default_editor->get_click_count_to_start() == 2);
  CHECK(check_box_editor->get_click_count_to_start() == 1);

  // A button whose theme leaves Margin unset still takes a program margin;
  // the Watched editor in TableDemo relies on this.
  auto unset_margin_box = make_component<CheckBox>();
  unset_margin_box->set_margin(Insets { 0, 2, 0, 0 });

  // ---- a single click starts the check box editor; a text cell keeps the
  // double-click so a click can only select it ----
  auto checkbox_cell = table->get_cell_bounds(0, 1);
  auto checkbox_point = convert_point_from_screen(convert_point_to_screen(checkbox_cell.x + checkbox_cell.width / 2, checkbox_cell.y + checkbox_cell.height / 2, table), frame);
  window_click(frame, checkbox_point, 1);
  CHECK(table->is_editing());
  CHECK(table->get_cell_editor() == check_box_editor);
  table->stop_editing(false);

  // ---- typed text commit: "42" keeps the integer cell typed, "abc" makes it
  // text ----
  table->start_editing(0, 0);
  CHECK(table->is_editing());
  CHECK(table->get_cell_editor() == default_editor);
  auto field = table->get_cell_editor()->get_text_field();
  CHECK(field);
  field->set_text("42");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK((value_at(*model, 0, 0) == CellValue { int64_t { 42 } }));
  CHECK(text_at(*table, 0, 0) == "42");

  table->start_editing(0, 0);
  field->set_text("abc");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK((value_at(*model, 0, 0) == CellValue { "abc" }));

  // ---- combo box: the dropdown opens with the edit, Down arms the next item
  // and Enter commits that item's typed value ----
  table->start_editing(0, 2);
  CHECK(table->is_editing());
  auto combo = combo_editor->get_combo_box();
  CHECK(combo);
  drain();
  CHECK(combo->is_popup_visible());
  CHECK(combo->get_selected_item() == "Idle");
  dispatch_key(frame, KeyEvent::VK_DOWN);
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK(not combo->is_popup_visible());
  CHECK((value_at(*model, 0, 2) == CellValue { int64_t { 2 } }));
  CHECK(table->get_cell_editor() == default_editor);

  // ---- combo Escape: the first closes only the dropdown, the second cancels
  // the edit without writing ----
  table->start_editing(1, 2);
  CHECK(table->is_editing());
  drain();
  CHECK(combo->is_popup_visible());
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not combo->is_popup_visible());
  CHECK(table->is_editing());
  CHECK((value_at(*model, 1, 2) == CellValue { int64_t { 3 } }));
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not table->is_editing());
  CHECK((value_at(*model, 1, 2) == CellValue { int64_t { 3 } }));

  // ---- a type-ahead match from a cancelled edit must not arm the next
  // dropdown: row 2 is Idle, typing "d" matches Done, cancelling the edit
  // removes the combo (hide_popup(false), which keeps the match), and the next
  // edit must still open on Idle so Down arms Busy ----
  table->start_editing(2, 2);
  CHECK(combo->is_popup_visible());
  dispatch_typed(frame, Char('d'));
  table->start_editing(0, 0); // cancels the combo edit and starts the text edit
  CHECK(table->get_cell_editor() == default_editor);
  table->stop_editing(false, false);
  CHECK(not table->is_editing());
  table->start_editing(2, 2);
  CHECK(combo->get_selected_item() == "Idle");
  dispatch_key(frame, KeyEvent::VK_DOWN);
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((value_at(*model, 2, 2) == CellValue { int64_t { 2 } }));

  // ---- check box: the box reflects the stored value, and a Space toggle
  // commits the new boolean at once ----
  table->start_editing(1, 1);
  CHECK(table->is_editing());
  CHECK(not check_box_editor->get_text_field());
  auto check_box = check_box_editor->get_check_box();
  CHECK(check_box);
  CHECK(check_box->is_selected()); // the cell stores true
  CHECK(check_box->is_focus_owner());
  auto check_cell = table->get_cell_bounds(1, 1);
  CHECK(check_box->get_bounds().width == check_cell.width - table->get_cell_width());
  dispatch_key(frame, KeyEvent::VK_SPACE);
  CHECK(not table->is_editing());
  CHECK((value_at(*model, 1, 1) == CellValue { false }));
  CHECK(not check_box->is_selected());
  CHECK(table->get_cell_editor() == default_editor);

  // ---- editor switch: the column's own editor starts, and the edit in flight
  // on the default editor is cancelled rather than committed ----
  table->start_editing(0, 0);
  CHECK(table->is_editing());
  field->set_text("discarded");
  table->start_editing(0, 1);
  CHECK(table->is_editing());
  CHECK(table->get_cell_editor() == check_box_editor);
  CHECK((value_at(*model, 0, 0) == CellValue { "abc" })); // the draft was not committed
  table->stop_editing(false);
  CHECK(not table->is_editing());

  // ---- a commit listener that starts another edit owns the focus: the old
  // teardown must not take it back and tear the new edit down ----
  auto start_next_edit = true;
  auto listener = [&start_next_edit, &table](ChangeEvent &) {
    if (start_next_edit) {
      start_next_edit = false;
      table->start_editing(0, 2);
    }
  };
  model->add_listener(listener);
  table->start_editing(0, 0);
  table->get_cell_editor()->get_text_field()->set_text("99");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(table->is_editing());
  CHECK(table->get_cell_editor() == combo_editor);
  CHECK(combo->is_popup_visible());
  CHECK((value_at(*model, 0, 0) == CellValue { "99" }));
  model->remove_listener(listener);
  table->stop_editing(false);
  CHECK(not table->is_editing());

  // ---- a column editor to the default editor still cancels the draft ----
  table->start_editing(0, 1);
  CHECK(table->get_cell_editor() == check_box_editor);
  table->start_editing(0, 0);
  CHECK(table->get_cell_editor() == default_editor);
  CHECK(table->get_cell_editor()->get_text_field());
  table->stop_editing(false);

  // ---- a single click selects; the next click is the terminal's second
  // click (count 2) and starts the editor; the click after that is the second
  // physical click of the same gesture and must land on the editor field, not
  // close the edit through the table ----
  auto cell_bounds = table->get_cell_bounds(0, 0);
  auto cell_point = convert_point_from_screen(convert_point_to_screen(cell_bounds.x + cell_bounds.width / 2, cell_bounds.y + cell_bounds.height / 2, table), frame);
  window_click(frame, cell_point, 1);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 0 }));
  CHECK(not table->is_editing());
  window_click(frame, cell_point, 2);
  CHECK(table->is_editing());
  CHECK(table->get_cell_editor()->get_text_field()->get_bounds().width == cell_bounds.width - table->get_cell_width());
  window_click(frame, cell_point, 1);
  CHECK(table->is_editing());
  table->stop_editing(false);

  // The same gesture aimed at the cell's last character cell: the editor
  // leaves that delimiter cell to the table, which keeps the edit alive.
  auto delimiter_point = Point {
      cell_bounds.x + cell_bounds.width - 1,
      cell_bounds.y + cell_bounds.height / 2,
  };
  auto frame_delimiter_point = convert_point_from_screen(convert_point_to_screen(delimiter_point, table), frame);
  window_click(frame, frame_delimiter_point, 1);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 0 }));
  CHECK(not table->is_editing());
  window_click(frame, frame_delimiter_point, 2);
  CHECK(table->is_editing());
  window_click(frame, frame_delimiter_point, 1);
  CHECK(table->is_editing());
  table->stop_editing(false);

  // The terminal's own click counter merges the select click with the first
  // click of the double, so the pair arrives as counts 1, 2, 1. The count-1
  // click lands on the delimiter cell the editor leaves uncovered; the table
  // must keep the edit alive.
  std::this_thread::sleep_for(std::chrono::milliseconds(350));
  terminal.new_mouse_move_event(InputEvent::NO_MODIFIERS, 0, 0);
  drain();
  auto screen_point = convert_point_to_screen(delimiter_point, table);
  auto dispatch_next = [&] {
    auto event = screen.get_event_queue().pop(std::chrono::milliseconds(1000));
    CHECK(event);
    frame->dispatch_event(*event);
  };
  auto terminal_click = [&] {
    terminal.new_mouse_event(MousePressEvent::MOUSE_PRESSED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, screen_point.x, screen_point.y);
    dispatch_next();
    terminal.new_mouse_event(MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, screen_point.x, screen_point.y);
    dispatch_next();
    dispatch_next();
    drain();
  };
  terminal_click();
  CHECK(not table->is_editing());
  terminal_click();
  CHECK(table->is_editing());
  terminal_click();
  CHECK(table->is_editing());
  table->stop_editing(false);

  // ---- a directly started editor is adopted by the table, so Escape still
  // ends it through the table ----
  auto direct = table->get_cell_editor(0);
  direct->start_editing(*table, 0, 0);
  CHECK(table->is_editing());
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not table->is_editing());

  // ---- one editor shared by two tables: the second start reparents it, the
  // first table no longer owns the edit and cannot stop it ----
  auto frame2 = make_component<Frame>();
  frame2->set_size(screen.get_size());
  auto pane2 = make_component<ScrollPane>();
  frame2->add(pane2);
  auto table2 = make_component<Table>();
  pane2->set_viewport_view(table2);
  table2->set_model(std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { int64_t { 0 } },
  }));
  table2->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Status", 6, { }, TableColumn::UNASSIGNED_MODEL_COLUMN, combo_editor },
  }));
  frame2->set_visible(true);
  frame2->validate();
  drain();

  table->start_editing(0, 2);
  CHECK(table->is_editing());
  table2->start_editing(0, 0);
  CHECK(not table->is_editing());
  CHECK(table2->is_editing());
  table->stop_editing(true);
  CHECK(table2->is_editing());
  table2->stop_editing(false, false);
  CHECK(not table2->is_editing());
  frame2->set_visible(false);
  drain();

  // ---- a tall wrapping row keeps its editor one base line at the row top ----
  auto tall_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcdef", int64_t { 1 } },
  });
  auto tall_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Text", 6, { } },
      { "N", 4, { } },
  });
  tall_columns->set_column_wrap(0, true);
  table->set_model(tall_model);
  table->set_column_model(tall_columns);
  CHECK(table->get_row_height(0) > table->get_row_height());
  auto tall_cell = table->get_cell_bounds(0, 0);
  table->start_editing(0, 0);
  CHECK(table->is_editing());
  CHECK(field->get_height() == table->get_row_height());
  CHECK(field->get_height() < tall_cell.height);
  CHECK(field->get_y() == tall_cell.y);
  table->stop_editing(false);

  // ---- losing the focus commits a plain edit and leaves the focus with the
  // component that took it; an open dropdown closes and commits the same way ----
  auto focus_frame = make_component<Frame>();
  focus_frame->set_size(screen.get_size());
  auto focus_sink = make_component<Button>("Sink");
  focus_frame->add(focus_sink, BorderLayout::SOUTH);
  auto focus_pane = make_component<ScrollPane>();
  focus_frame->add(focus_pane);
  auto focus_table = make_component<Table>();
  focus_pane->set_viewport_view(focus_table);
  focus_table->set_model(std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "text", int64_t { 3 } },
  }));
  focus_table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Text", 6, { } },
      { "Status", 6, { }, TableColumn::UNASSIGNED_MODEL_COLUMN, combo_editor },
  }));
  focus_frame->set_visible(true);
  focus_frame->validate();
  drain();

  focus_table->start_editing(0, 0);
  CHECK(focus_table->is_editing());
  auto focus_field = focus_table->get_cell_editor()->get_text_field();
  CHECK(focus_field and focus_field->is_focus_owner());
  focus_field->set_text("77");
  laf::update_ui_tree(*focus_table);
  drain();
  CHECK(focus_table->is_editing());
  focus_sink->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(not focus_table->is_editing());
  CHECK((value_at(*focus_table->get_model(), 0, 0) == CellValue { "77" }));
  CHECK(focus_sink->is_focus_owner());

  focus_table->start_editing(0, 1);
  CHECK(focus_table->is_editing());
  drain();
  CHECK(combo->is_popup_visible());
  CHECK(combo->get_selected_item() == "Done");
  combo->set_selected_index(1); // Busy
  focus_sink->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  // Losing the focus closes the dropdown and commits the pick.
  CHECK(not focus_table->is_editing());
  CHECK(not combo->is_popup_visible());
  CHECK((value_at(*focus_table->get_model(), 0, 1) == CellValue { int64_t { 2 } }));
  CHECK(focus_sink->is_focus_owner());

  focus_frame->set_visible(false);
  drain();

  frame->set_visible(false);
  drain();
}
