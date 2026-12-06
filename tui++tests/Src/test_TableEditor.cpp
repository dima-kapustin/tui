// Exercises the table's component cell editors: per-column editor resolution,
// the typed commit of the default text editor, and the combo box and check box
// gestures. The table geometry and the default editor are covered by test_Table;
// this file drives the editor gestures only.
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/Frame.h>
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
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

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
  CHECK((model->get_value_at(0, 0) == CellValue { int64_t { 42 } }));
  CHECK(table->get_text_at(0, 0) == "42");

  table->start_editing(0, 0);
  field->set_text("abc");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK((model->get_value_at(0, 0) == CellValue { "abc" }));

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
  CHECK((model->get_value_at(0, 2) == CellValue { int64_t { 2 } }));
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
  CHECK((model->get_value_at(1, 2) == CellValue { int64_t { 3 } }));
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not table->is_editing());
  CHECK((model->get_value_at(1, 2) == CellValue { int64_t { 3 } }));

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
  CHECK((model->get_value_at(2, 2) == CellValue { int64_t { 2 } }));

  // ---- check box: the box reflects the stored value, and a Space toggle
  // commits the new boolean at once ----
  table->start_editing(1, 1);
  CHECK(table->is_editing());
  CHECK(not check_box_editor->get_text_field());
  auto check_box = check_box_editor->get_check_box();
  CHECK(check_box);
  CHECK(check_box->is_selected()); // the cell stores true
  CHECK(check_box->is_focus_owner());
  dispatch_key(frame, KeyEvent::VK_SPACE);
  CHECK(not table->is_editing());
  CHECK((model->get_value_at(1, 1) == CellValue { false }));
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
  CHECK((model->get_value_at(0, 0) == CellValue { "abc" })); // the draft was not committed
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
  CHECK((model->get_value_at(0, 0) == CellValue { "99" }));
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
  frame->set_visible(false);
  drain();
}
