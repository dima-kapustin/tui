// Exercises the Table view on the text screen: column and row geometry, fixed,
// content and weighted sizing, the pinned header, sorting and reordering,
// selection, keyboard navigation, the mouse gestures, the Scrollable contract,
// the in-place editor and custom column formats. The LaF painting is covered by
// test_TableUI.
#include <tui++/Frame.h>
#include <tui++/Messages.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Table.h>
#include <tui++/TextField.h>
#include <tui++/Viewport.h>

#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/table/TableCellEditor.h>

#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>

#include <charconv>
#include <chrono>
#include <compare>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

using namespace tui;

// A value the built-in alternatives do not cover: a column format supplies its
// text, parsing and order.
struct Money {
  int64_t cents = 0;

  bool operator==(Money const &) const = default;
  auto operator<=>(Money const &) const = default;
};

static void money_text(Money const &money, std::string &out) {
  auto cents = money.cents < 0 ? -money.cents : money.cents;
  auto fraction = std::to_string(cents % 100);
  if (money.cents < 0) {
    out += '-';
  }
  out += std::to_string(cents / 100);
  out += '.';
  if (fraction.size() < 2) {
    out += '0';
  }
  out += fraction;
}

// A view that keeps its column order: the header still moves the focus, but
// Ctrl+Left/Right leaves the columns where they are.
class FixedColumnTable: public Table {
public:
  FixedColumnTable() = default;

  bool is_column_reorder_enabled() const override {
    return false;
  }
};

static std::optional<Money> parse_money(std::string_view text) {
  auto begin = text.data();
  auto end = begin + text.size();
  auto negative = begin != end and *begin == '-';
  if (negative) {
    ++begin;
  }
  auto dollars = int64_t { };
  auto whole = std::from_chars(begin, end, dollars);
  if (whole.ec != std::errc { } or whole.ptr == end or *whole.ptr != '.' or end - whole.ptr != 3) {
    return std::nullopt;
  }
  auto cents = int64_t { };
  auto fraction = std::from_chars(whole.ptr + 1, end, cents);
  if (fraction.ec != std::errc { } or fraction.ptr != end) {
    return std::nullopt;
  }
  return Money { (negative ? -1 : 1) * (dollars * 100 + cents) };
}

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

static void dispatch_press(std::shared_ptr<Table> const &table, int x, int y, MouseEvent::Button button = MouseEvent::LEFT_BUTTON) {
  auto event = MousePressEvent { table, MousePressEvent::MOUSE_PRESSED, button, to_modifiers(button), x, y, false };
  table->dispatch_event(event);
}

static void dispatch_click(std::shared_ptr<Table> const &table, int x, int y, unsigned click_count, MouseEvent::Button button = MouseEvent::LEFT_BUTTON) {
  auto event = MouseClickEvent { table, button, to_modifiers(button), x, y, click_count, false };
  table->dispatch_event(event);
}

void test_Table() {
  terminal.set_type("text");
  auto cell = 1; // the text screen's single-cell glyph

  auto model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "b", "2" },
      { "a", "1" },
      { "c", "3" },
  });
  auto columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 8, { } },
      { "Size", 6, { } },
  });

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto pane = make_component<ScrollPane>();
  frame->add(pane);
  auto table = make_component<Table>();
  pane->set_viewport_view(table);
  table->set_model(model);
  table->set_column_model(columns);

  auto row_height = table->get_row_height();
  cell = table->get_cell_width();
  CHECK(cell >= 1);
  CHECK(row_height >= 1);

  // ---- geometry: the header band precedes the rows ----
  CHECK(table->get_header_height() == row_height);
  CHECK(table->get_row_height() == row_height);
  CHECK(table->get_column_width(0) == 8 * cell);
  CHECK(table->get_column_width(1) == 6 * cell);
  CHECK(table->get_column_x(0) == 0);
  CHECK(table->get_column_x(1) == 8 * cell);
  CHECK(table->get_total_width() == 14 * cell);
  CHECK(table->get_preferred_size().height == row_height + 3 * row_height);
  CHECK(table->get_row_bounds(0).y == row_height);
  CHECK(table->get_cell_bounds(1, 1).y == row_height + row_height);
  CHECK(table->get_row_at(row_height - 1) == -1); // header
  CHECK(table->get_row_at(row_height) == 0);
  CHECK(table->get_column_at(0) == 0);
  CHECK(table->get_column_at(8 * cell - 1) == 0);
  CHECK(table->get_column_at(8 * cell) == 1);
  CHECK(table->get_column_at(14 * cell) == -1);
  CHECK(not table->get_cell_at(cell, row_height / 2)); // header band
  CHECK((table->get_cell_at(cell, row_height + row_height / 2) == TableCell { 0, 0 }));

  // ---- a hidden header gives its band back to the rows ----
  table->set_header_visible(false);
  CHECK(table->get_header_height() == 0);
  CHECK(table->get_row_y(0) == 0);
  CHECK((table->get_cell_at(cell, row_height / 2) == TableCell { 0, 0 }));
  table->set_header_visible(true);
  CHECK(table->get_header_height() == row_height);
  CHECK(table->get_row_y(0) == row_height);
  CHECK((table->get_cell_at(9 * cell, row_height + row_height / 2) == TableCell { 0, 1 }));

  // ---- Scrollable ----
  CHECK(table->get_scrollable_unit_increment({ }, Orientation::VERTICAL) == row_height);
  CHECK(table->get_scrollable_unit_increment({ }, Orientation::HORIZONTAL) == cell);
  CHECK(table->get_scrollable_tracks_viewport_width(1000));
  CHECK(not table->get_scrollable_tracks_viewport_width(2 * cell));
  CHECK(not table->get_scrollable_tracks_viewport_height());

  frame->set_visible(true);
  table->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(table->is_focus_owner());

  // The body paints the focus face; the header takes it away while it holds
  // the header sub-focus.
  CHECK(table->has_cell_focus());

  // Row selection paints one band per row; it is off by default and does not
  // move the selected cell.
  CHECK(not table->is_row_selection_enabled());
  table->set_row_selection_enabled(true);
  CHECK(table->is_row_selection_enabled());
  table->set_row_selection_enabled(false);
  CHECK(not table->is_row_selection_enabled());

  // A press selects a cell; the header is not a cell.
  dispatch_press(table, cell, row_height + row_height / 2);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 0 }));
  dispatch_press(table, cell, row_height / 2);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 0 }));
  CHECK(table->is_header_focused());
  table->focus_body();

  // ---- keyboard: rows and columns ----
  table->select_cell(0, 0);
  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 0 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 1 }));
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 1 }));
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 0 }));
  dispatch_key(frame, KeyEvent::VK_HOME);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 0 }));
  dispatch_key(frame, KeyEvent::VK_END);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 1 }));
  dispatch_key(frame, KeyEvent::VK_PAGE_UP);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 1 }));
  dispatch_key(frame, KeyEvent::VK_PAGE_DOWN);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 2, 1 }));

  // Up from the first row enters the header; Down returns to the body.
  table->select_cell(0, 1);
  dispatch_key(frame, KeyEvent::VK_UP);
  CHECK(table->is_header_focused());
  CHECK(not table->has_cell_focus());
  CHECK(table->get_header_focused_column() == 1);
  dispatch_key(frame, KeyEvent::VK_LEFT);
  CHECK(table->get_header_focused_column() == 0);
  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK(not table->is_header_focused());
  CHECK(table->has_cell_focus());
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 1 }));

  // ---- header sorting: click toggles the direction ----
  auto header_y = row_height / 2;
  dispatch_click(table, cell, header_y, 1);
  CHECK((table->get_sort_key() == Table::SortKey { 0, true }));
  CHECK((table->get_value_at(0, 0) == CellValue { "a" }));
  dispatch_click(table, cell, header_y, 1);
  CHECK((table->get_sort_key() == Table::SortKey { 0, false }));
  CHECK((table->get_value_at(0, 0) == CellValue { "c" }));

  // Sorting keeps the selection on its model row.
  table->clear_sort();
  table->select_cell(0, 1); // the row with "b"
  auto const &name_of_selected = table->get_value_at(table->get_selection_model()->get_selected_cell()->row, 0);
  CHECK((name_of_selected == CellValue { "b" }));
  table->sort_by_column(1);
  CHECK((table->get_value_at(0, 1) == CellValue { "1" }));
  CHECK((table->get_value_at(table->get_selection_model()->get_selected_cell()->row, 0) == CellValue { "b" }));
  CHECK(table->get_selection_model()->get_selected_cell()->row == 1);
  table->clear_sort();

  // ---- an opt-in cycle restores the model order after both directions ----
  CHECK(not table->is_sort_cycle_including_original_order());
  table->set_sort_cycle_including_original_order(true);
  CHECK(table->is_sort_cycle_including_original_order());
  table->select_cell(0, 0); // model row 0, "b"

  // The terminal reports a rapid triple click as counts 1, 2, 1; with the
  // cycle enabled every count is a sort gesture.
  dispatch_click(table, cell, header_y, 1);
  CHECK((table->get_sort_key() == Table::SortKey { 0, true }));
  CHECK((table->get_value_at(0, 0) == CellValue { "a" }));
  dispatch_click(table, cell, header_y, 2);
  CHECK((table->get_sort_key() == Table::SortKey { 0, false }));
  CHECK((table->get_value_at(0, 0) == CellValue { "c" }));
  dispatch_click(table, cell, header_y, 1);
  CHECK(not table->get_sort_key());
  CHECK((table->get_value_at(0, 0) == CellValue { "b" }));
  CHECK((table->get_value_at(1, 0) == CellValue { "a" }));
  CHECK((table->get_value_at(2, 0) == CellValue { "c" }));
  // The selection followed its model row through all three states.
  auto cycle_selected = table->get_selection_model()->get_selected_cell();
  CHECK(cycle_selected);
  CHECK(cycle_selected->row == 0);
  CHECK((table->get_value_at(cycle_selected->row, 0) == CellValue { "b" }));

  // A new gesture starts ascending; the keyboard uses the same cycle.
  dispatch_click(table, cell, header_y, 1);
  CHECK((table->get_sort_key() == Table::SortKey { 0, true }));
  table->focus_header(0);
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((table->get_sort_key() == Table::SortKey { 0, false }));
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->get_sort_key());
  CHECK((table->get_value_at(0, 0) == CellValue { "b" }));

  // With the option off the count-1 gate and the two-state toggle return.
  table->set_sort_cycle_including_original_order(false);
  table->clear_sort();
  dispatch_click(table, cell, header_y, 1);
  CHECK((table->get_sort_key() == Table::SortKey { 0, true }));
  dispatch_click(table, cell, header_y, 2);
  CHECK((table->get_sort_key() == Table::SortKey { 0, true }));
  dispatch_click(table, cell, header_y, 1);
  CHECK((table->get_sort_key() == Table::SortKey { 0, false }));
  table->clear_sort();

  // ---- header reordering keeps the selected column with its data ----
  table->select_cell(0, 0);
  table->focus_header(0);
  dispatch_key(frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(columns->get_column(0).title == "Size");
  CHECK(columns->get_column(1).title == "Name");
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 1 }));
  CHECK(table->get_header_focused_column() == 1);
  // The data followed the titles: display 0 is the model's Size column and
  // display 1 its Name column.
  CHECK((table->get_value_at(0, 0) == CellValue { "2" }));
  CHECK((table->get_value_at(0, 1) == CellValue { "b" }));

  // Sorting uses the model column behind the displayed one.
  table->sort_by_column(1);
  CHECK((table->get_value_at(0, 1) == CellValue { "a" }));
  CHECK((table->get_value_at(table->get_selection_model()->get_selected_cell()->row, 1) == CellValue { "b" }));
  table->clear_sort();

  // An edit in the moved column writes its own model column.
  table->select_cell(0, 1);
  table->start_editing();
  table->get_cell_editor()->get_text_field()->set_text("renamed");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK((table->get_value_at(0, 1) == CellValue { "renamed" }));
  CHECK((table->get_value_at(0, 0) == CellValue { "2" }));

  // The field's focus loss returned the table to the body; focus the header
  // again before the reorder gesture.
  table->focus_header(1);
  dispatch_key(frame, KeyEvent::VK_LEFT, InputEvent::CTRL_DOWN);
  CHECK(columns->get_column(0).title == "Name");
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 0 }));
  CHECK((table->get_value_at(0, 0) == CellValue { "renamed" }));
  table->focus_body();

  // ---- editing ----
  table->select_cell(0, 0);
  table->start_editing();
  CHECK(table->is_editing());
  auto editor = table->get_cell_editor();
  CHECK(editor);
  auto field = editor->get_text_field();
  CHECK(field);
  field->set_text("edited");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK((table->get_value_at(0, 0) == CellValue { "edited" }));
  CHECK(table->is_focus_owner());

  // Escape cancels through the editor's window forwarder.
  table->start_editing();
  field->set_text("nope");
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not table->is_editing());
  CHECK((table->get_value_at(0, 0) == CellValue { "edited" }));

  // A double-click starts editing; F2 does too.
  dispatch_click(table, cell, row_height + row_height / 2, 2);
  CHECK(table->is_editing());
  table->stop_editing(false);
  dispatch_key(frame, KeyEvent::VK_F2);
  CHECK(table->is_editing());
  table->stop_editing(false);

  // A press elsewhere commits the edit.
  table->start_editing();
  field->set_text("committed");
  dispatch_press(table, 9 * cell, row_height + row_height / 2);
  CHECK(not table->is_editing());
  CHECK((table->get_value_at(0, 0) == CellValue { "committed" }));
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 1 }));

  // A model change cancels the edit: a row has no identity, so the field
  // cannot stay over an index that may now hold another row.
  table->start_editing();
  CHECK(table->is_editing());
  model->add_row({ "d", "4" });
  drain();
  CHECK(not table->is_editing());
  CHECK((table->get_value_at(0, 0) == CellValue { "committed" }));
  model->remove_row(3);
  drain();

  // ---- a UI reinstall while focused keeps the delegate's keys, mouse and
  // header focus, and an edit in flight keeps its observer ----
  laf::update_ui_tree(*table);
  drain();
  CHECK(table->is_focus_owner());
  table->select_cell(0, 0);
  dispatch_key(frame, KeyEvent::VK_DOWN);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 0 }));
  dispatch_press(table, cell, row_height / 2);
  CHECK(table->is_header_focused());
  dispatch_key(frame, KeyEvent::VK_RIGHT);
  CHECK(table->get_header_focused_column() == 1);
  table->focus_body();
  table->select_cell(2, 0);
  table->start_editing();
  CHECK(table->is_editing());
  laf::update_ui_tree(*table);
  drain();
  CHECK(table->is_editing());
  field->set_text("kept");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK((table->get_value_at(2, 0) == CellValue { "kept" }));
  table->select_cell(2, 0);
  table->start_editing();
  field->set_text("dropped");
  laf::update_ui_tree(*table);
  drain();
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not table->is_editing());
  CHECK((table->get_value_at(2, 0) == CellValue { "kept" }));

  // ---- a listener that reinstalls the UI in the middle of a click dispatch:
  // the event still reaches the live delegate, so the double-click starts its
  // edit on the new UI instead of a destroyed one ----
  auto reinstall = [&table](MouseClickEvent &) {
    laf::update_ui_tree(*table);
  };
  table->add_listener(reinstall);
  laf::update_ui_tree(*table); // move the delegate's listener after the application listener
  drain();
  table->select_cell(0, 0);
  dispatch_click(table, cell, row_height + row_height / 2, 2);
  CHECK(table->is_editing());
  dispatch_key(frame, KeyEvent::VK_ESCAPE);
  CHECK(not table->is_editing());
  table->remove_listener(reinstall);
  table->select_cell(0, 1); // the selection the column checks below start from

  // A column width change rewrites the content size and the editor bounds.
  auto width_before = table->get_preferred_size().width;
  columns->set_column_width(0, 12);
  drain();
  CHECK(table->get_preferred_size().width == width_before + 4 * cell);
  columns->set_column_width(0, 8);
  drain();

  // A structural column change shifts the selection with its column, and the
  // displayed index still reads the model column behind the descriptor.
  columns->insert_column(0, TableColumn { "Index", 4, { } });
  CHECK(columns->get_column_count() == 3);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 2 }));
  CHECK((table->get_value_at(0, 1) == CellValue { "committed" }));
  CHECK((table->get_value_at(0, 2) == CellValue { "2" }));
  columns->remove_column(0);
  CHECK(columns->get_column_count() == 2);
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 0, 1 }));
  CHECK((table->get_value_at(0, 1) == CellValue { "2" }));

  // ---- typed sorting: numbers order numerically, not as text ----
  auto typed_table = make_component<Table>();
  auto typed_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "two", int64_t { 2 }, 2.5 },
      { "ten", int64_t { 10 }, 1.5 },
      { "minus", int64_t { -1 }, 10.5 },
      { "two again", int64_t { 2 }, 0.5 },
  });
  auto typed_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 10, { } },
      { "Count", 6, { } },
      { "Ratio", 6, { } },
  });
  typed_table->set_model(typed_model);
  typed_table->set_column_model(typed_columns);

  // Lexicographic text would put "10" before "2"; int64 compares 2 < 10.
  typed_table->set_sort_key(Table::SortKey { 1, true });
  CHECK((typed_table->get_value_at(0, 1) == CellValue { int64_t { -1 } }));
  CHECK((typed_table->get_value_at(1, 1) == CellValue { int64_t { 2 } }));
  CHECK((typed_table->get_value_at(1, 0) == CellValue { "two" }));
  CHECK((typed_table->get_value_at(2, 0) == CellValue { "two again" }));
  CHECK((typed_table->get_value_at(3, 1) == CellValue { int64_t { 10 } }));
  CHECK(text_at(*typed_table, 3, 1) == "10");

  typed_table->set_sort_key(Table::SortKey { 1, false });
  CHECK((typed_table->get_value_at(0, 1) == CellValue { int64_t { 10 } }));
  CHECK((typed_table->get_value_at(3, 1) == CellValue { int64_t { -1 } }));

  // Equal keys keep their model order in both directions (stable sort).
  CHECK((typed_table->get_value_at(1, 0) == CellValue { "two" }));
  CHECK((typed_table->get_value_at(2, 0) == CellValue { "two again" }));

  // Doubles compare numerically too.
  typed_table->set_sort_key(Table::SortKey { 2, true });
  CHECK((typed_table->get_value_at(0, 2) == CellValue { 0.5 }));
  CHECK((typed_table->get_value_at(1, 2) == CellValue { 1.5 }));
  CHECK((typed_table->get_value_at(2, 2) == CellValue { 2.5 }));
  CHECK((typed_table->get_value_at(3, 2) == CellValue { 10.5 }));
  typed_table->set_sort_key(Table::SortKey { 2, false });
  CHECK((typed_table->get_value_at(0, 2) == CellValue { 10.5 }));
  CHECK((typed_table->get_value_at(3, 2) == CellValue { 0.5 }));

  // The selection follows its model row through the typed sort.
  typed_table->clear_sort();
  typed_table->select_cell(1, 0); // "ten"
  typed_table->set_sort_key(Table::SortKey { 1, true });
  CHECK((typed_table->get_selection_model()->get_selected_cell() == TableCell { 3, 0 }));
  CHECK((typed_table->get_value_at(3, 0) == CellValue { "ten" }));
  typed_table->clear_sort();

  // ---- a column format: formatted text, numeric sorting and a parsed edit ----
  auto money_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "plus", Money { 125 } },
      { "minus", Money { -100 } },
      { "half", Money { 50 } },
      { "ten", Money { 1000 } },
      { "two", Money { 200 } },
  });
  money_model->set_column_format(1, cell_format_of<Money>(money_text, parse_money, std::compare_three_way { }));
  auto money_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 8, { } },
      { "Amount", 8, { } },
  });
  table->set_model(money_model);
  table->set_column_model(money_columns);
  drain();

  // The column format supplies the display text.
  CHECK(text_at(*table, 0, 1) == "1.25");
  CHECK(text_at(*table, 1, 1) == "-1.00");
  CHECK(text_at(*table, 2, 1) == "0.50");
  CHECK(text_at(*table, 3, 1) == "10.00");
  CHECK(text_at(*table, 4, 1) == "2.00");

  // Money orders by cents. Formatted text would put "10.00" before "2.00".
  table->set_sort_key(Table::SortKey { 1, true });
  CHECK(text_at(*table, 0, 1) == "-1.00");
  CHECK(text_at(*table, 1, 1) == "0.50");
  CHECK(text_at(*table, 2, 1) == "1.25");
  CHECK(text_at(*table, 3, 1) == "2.00");
  CHECK(text_at(*table, 4, 1) == "10.00");

  table->set_sort_key(Table::SortKey { 1, false });
  CHECK(text_at(*table, 0, 1) == "10.00");
  CHECK(text_at(*table, 1, 1) == "2.00");
  CHECK(text_at(*table, 2, 1) == "1.25");
  CHECK(text_at(*table, 3, 1) == "0.50");
  CHECK(text_at(*table, 4, 1) == "-1.00");

  // The selection follows its model row across the Money sort.
  table->clear_sort();
  table->select_cell(2, 0); // "half"
  table->set_sort_key(Table::SortKey { 1, true });
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 1, 0 }));
  CHECK((table->get_value_at(1, 0) == CellValue { "half" }));
  table->set_sort_key(Table::SortKey { 1, false });
  CHECK((table->get_selection_model()->get_selected_cell() == TableCell { 3, 0 }));
  CHECK((table->get_value_at(3, 0) == CellValue { "half" }));

  // An edit commits through the column format: "2.50" parses back to Money and
  // the formatted display follows the stored value.
  table->clear_sort();
  table->select_cell(1, 1); // "minus"
  table->start_editing();
  CHECK(table->is_editing());
  table->get_cell_editor()->get_text_field()->set_text("2.50");
  dispatch_key(frame, KeyEvent::VK_ENTER);
  CHECK(not table->is_editing());
  CHECK((value_at(*money_model, 1, 1) == CellValue { Money { 250 } }));
  CHECK(text_at(*table, 1, 1) == "2.50");

  // ---- pinned header: rows scroll, the header stays at the visible top ----
  auto tall_model = std::make_shared<DefaultTableModel>();
  for (auto index = 0; index < 60; ++index) {
    tall_model->add_row({ "row", std::to_string(index) });
  }
  table->set_model(tall_model);
  table->set_visible_row_count(10);
  drain();

  auto viewport = pane->get_viewport();
  viewport->set_view_position(0, 10);
  drain();
  CHECK(table->get_header_top() == 10);
  CHECK(table->get_header_bounds().y == 10);
  CHECK(table->get_header_cell_bounds(0).y == 10);
  CHECK(not table->get_cell_at(cell, 10 + row_height / 2)); // the pinned header
  CHECK(table->get_cell_at(cell, 10 + row_height + row_height / 2).has_value());

  // Revealing a cell below the pinned header scrolls it clear of the band.
  viewport->set_view_position(0, 30);
  drain();
  table->scroll_cell_to_visible(20, 0);
  drain();
  auto row_20 = table->get_row_bounds(20);
  auto position = viewport->get_view_position();
  CHECK(row_20.y >= position.y + table->get_header_height());
  CHECK(position.y == row_20.y - table->get_header_height());

  // An edit scrolled under the pinned header ends: its field is a child and
  // would otherwise paint over the header and take its clicks.
  table->select_cell(20, 0);
  table->start_editing();
  CHECK(table->is_editing());
  // A reveal the table performs itself is not the user scrolling the edit
  // under the header; only an external view-position change ends it.
  table->scroll_cell_to_visible(25, 0);
  drain();
  CHECK(table->is_editing());
  table->scroll_cell_to_visible(20, 0);
  drain();
  CHECK(table->is_editing());
  viewport->set_view_position(0, row_20.y);
  drain();
  CHECK(not table->is_editing());

  // ---- column policy: auto widths, a cap and wrapping ----
  auto policy_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcde", "1234" },
      { "ab", "1" },
  });
  auto policy_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
      { "Size", 0, { } },
  });
  policy_columns->set_column_auto_width(0, true);
  policy_columns->set_column_auto_width(1, true);
  auto policy = make_component<Table>();
  policy->set_model(policy_model);
  policy->set_column_model(policy_columns);

  // The header counts too: "Name" is 4 wide and the widest cell 5, so the
  // content takes 5 cells plus two padding cells and the separator.
  CHECK(policy->get_column_width(0) == (5 + 2 + 1) * cell);
  CHECK(policy->get_column_width(1) == (4 + 2) * cell);
  CHECK(policy->get_cell_preferred_width(0, 0) == 5 * cell);
  CHECK(policy->get_cell_preferred_width(1, 0) == 2 * cell);

  // max_width caps the content before the padding is added.
  policy_columns->set_column_max_width(0, 3);
  CHECK(policy->get_column_width(0) == (3 + 2 + 1) * cell);

  // Explicit and title-derived widths keep the old rule, without the extra
  // separator cell an auto width reserves.
  auto plain_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Title", 0, { } },
      { "Fixed", 8, { } },
  });
  auto plain = make_component<Table>();
  plain->set_model(policy_model);
  plain->set_column_model(plain_columns);
  CHECK(plain->get_column_width(0) == (5 + 2) * cell);
  CHECK(plain->get_column_width(1) == 8 * cell);

  // ---- wrapping grows the row and the row bands follow its height ----
  auto wrap_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcdef", "b" },
      { "x", "a" },
  });
  auto wrap_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Text", 6, { } },
      { "Key", 4, { } },
  });
  wrap_columns->set_column_wrap(0, true);
  auto wrapped = make_component<Table>();
  wrapped->set_model(wrap_model);
  wrapped->set_column_model(wrap_columns);

  // The explicit 6-cell column leaves 3 content cells: "abcdef" takes two.
  CHECK(wrapped->get_row_height(0) == 2 * row_height);
  CHECK(wrapped->get_row_height(1) == row_height);
  CHECK(wrapped->get_row_bounds(0).y == row_height);
  CHECK(wrapped->get_row_bounds(1).y == row_height + 2 * row_height);
  CHECK(wrapped->get_row_at(row_height) == 0);
  CHECK(wrapped->get_row_at(row_height + row_height) == 0);
  CHECK(wrapped->get_row_at(row_height + 2 * row_height) == 1);
  CHECK(wrapped->get_row_at(row_height + 3 * row_height) == -1);
  CHECK(wrapped->get_cell_bounds(0, 0).height == 2 * row_height);
  CHECK(wrapped->get_cell_bounds(1, 0).y == row_height + 2 * row_height);

  // A sort reorders the displayed rows, so their heights move with them.
  wrapped->set_sort_key(Table::SortKey { 1, true });
  CHECK(wrapped->get_row_height(0) == row_height);
  CHECK(wrapped->get_row_height(1) == 2 * row_height);
  CHECK(wrapped->get_row_bounds(0).y == row_height);
  CHECK(wrapped->get_row_bounds(1).y == row_height + row_height);

  // ---- fitting shrinks the auto columns and the narrower cells wrap ----
  auto fit_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcdefghij", "abcdefghij" },
  });
  auto fit_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "A", 0, { } },
      { "B", 0, { } },
  });
  fit_columns->set_column_auto_width(0, true);
  fit_columns->set_column_auto_width(1, true);
  fit_columns->set_column_wrap(0, true);
  fit_columns->set_column_wrap(1, true);
  auto fitted = make_component<Table>();
  fitted->set_model(fit_model);
  fitted->set_column_model(fit_columns);

  auto natural_first = fitted->get_column_width(0);
  auto natural_second = fitted->get_column_width(1);
  CHECK(natural_first == (10 + 2 + 1) * cell);
  CHECK(natural_second == (10 + 2) * cell);
  CHECK(fitted->get_row_height(0) == row_height);

  fitted->fit_to_width(12 * cell);
  CHECK(fitted->get_column_width(0) < natural_first);
  CHECK(fitted->get_column_width(1) < natural_second);
  CHECK(fitted->get_column_width(0) >= 3 * cell);
  CHECK(fitted->get_column_width(1) >= 3 * cell);
  CHECK(fitted->get_row_height(0) > row_height);
  CHECK(fitted->get_preferred_size().width <= 12 * cell);

  // Clearing the fit restores the natural widths and the one-line rows.
  fitted->fit_to_width(0);
  CHECK(fitted->get_column_width(0) == natural_first);
  CHECK(fitted->get_column_width(1) == natural_second);
  CHECK(fitted->get_row_height(0) == row_height);

  // ---- flexible columns: the weighted ones share what the fixed and content
  // columns leave, and a lone weight fills the rest ----
  auto flex_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcdef", "12" },
      { "ab", "3" },
  });
  auto flex_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
      { "Size", 6, { } },
      { "Tag", 4, { } },
  });
  flex_columns->set_column_weight(0, 2.0);
  flex_columns->set_column_weight(2, 1.0);
  auto flex = make_component<Table>();
  flex->set_model(flex_model);
  flex->set_column_model(flex_columns);

  // With no fitted width a weighted column measures like a fixed one.
  CHECK(flex->get_column_width(0) == (4 + 2) * cell);
  flex->fit_to_width(30 * cell);
  CHECK(flex->get_column_width(1) == 6 * cell);
  CHECK(flex->get_column_width(0) == 14 * cell);
  CHECK(flex->get_column_width(2) == 10 * cell);
  CHECK(flex->get_total_width() == 30 * cell);
  CHECK(flex->get_preferred_size().width == 30 * cell);

  // A wider target grows the weighted columns in proportion; a narrow one
  // leaves them at their floors and the table keeps the floors' width.
  flex->fit_to_width(26 * cell);
  CHECK(flex->get_column_width(0) == 12 * cell);
  CHECK(flex->get_column_width(2) == 8 * cell);
  flex->fit_to_width(13 * cell);
  CHECK(flex->get_column_width(0) == 3 * cell);
  CHECK(flex->get_column_width(2) == 4 * cell);
  CHECK(flex->get_scrollable_tracks_viewport_width(13 * cell));
  CHECK(not flex->get_scrollable_tracks_viewport_width(12 * cell));
  flex->fit_to_width(10 * cell);
  CHECK(flex->get_column_width(0) == 3 * cell);
  CHECK(flex->get_total_width() == 13 * cell);
  CHECK(flex->get_preferred_size().width == 13 * cell);

  // The manual resize moves a weighted column's share against the other
  // weights, and both directions return to the same ratios.
  flex->fit_to_width(30 * cell);
  flex->resize_column(0, 3);
  CHECK(flex->get_column_width(0) == 17 * cell);
  CHECK(flex->get_column_width(2) == 7 * cell);
  flex->resize_column(0, -3);
  CHECK(flex->get_column_width(0) == 14 * cell);
  CHECK(flex->get_column_width(2) == 10 * cell);

  // A content column pins to a fixed width when resized.
  auto pin_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
  });
  pin_columns->set_column_auto_width(0, true);
  auto pin = make_component<Table>();
  pin->set_model(flex_model);
  pin->set_column_model(pin_columns);
  auto pin_natural = pin->get_column_width(0);
  pin->resize_column(0, 1);
  CHECK(not pin->get_column_model()->get_column(0).auto_width);
  CHECK(pin->get_column_width(0) == pin_natural + cell);

  // A lone weighted column takes the whole remainder whatever its weight, so
  // the gesture pins it to a fixed width instead.
  auto fill_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
      { "Size", 6, { } },
  });
  fill_columns->set_column_weight(0, 1.0);
  auto fill = make_component<Table>();
  fill->set_model(flex_model);
  fill->set_column_model(fill_columns);
  fill->fit_to_width(20 * cell);
  CHECK(fill->get_column_width(0) == 14 * cell);
  fill->resize_column(0, 2);
  CHECK(fill->get_column_model()->get_column(0).weight == 0.0);
  CHECK(fill->get_column_model()->get_column(0).width == 16);
  CHECK(fill->get_total_width() == 22 * cell);

  // ---- a flexible table follows the pane it is the view of ----
  auto flex_pane = make_component<ScrollPane>();
  auto pane_table = make_component<Table>();
  auto pane_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
      { "Size", 6, { } },
  });
  pane_columns->set_column_weight(0, 1.0);
  pane_table->set_model(flex_model);
  pane_table->set_column_model(pane_columns);
  flex_pane->set_viewport_view(pane_table);
  flex_pane->set_bounds(0, 0, 30, 8);
  flex_pane->validate();
  drain();
  auto flex_viewport = flex_pane->get_viewport();
  CHECK(pane_table->get_width() == flex_viewport->get_width());
  CHECK(pane_table->get_total_width() == flex_viewport->get_width());
  auto narrow_width = pane_table->get_column_width(0);
  flex_pane->set_bounds(0, 0, 40, 8);
  flex_pane->validate();
  drain();
  CHECK(pane_table->get_width() == flex_viewport->get_width());
  CHECK(pane_table->get_column_width(0) > narrow_width);
  CHECK(pane_table->get_total_width() == flex_viewport->get_width());

  // A weight added or removed flips the fill contract even when the measured
  // size does not change: the pane must re-resolve the view and its bar.
  auto narrow_pane = make_component<ScrollPane>();
  auto narrow_table = make_component<Table>();
  auto narrow_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
      { "Size", 10, { } },
  });
  narrow_columns->set_column_weight(0, 1.0);
  narrow_table->set_model(flex_model);
  narrow_table->set_column_model(narrow_columns);
  narrow_pane->set_viewport_view(narrow_table);
  narrow_pane->set_bounds(0, 0, 14, 6);
  narrow_pane->validate();
  drain();
  CHECK(narrow_table->get_total_width() == 14 * cell);
  CHECK(not narrow_pane->get_horizontal_scroll_bar()->is_visible());
  narrow_columns->set_column_weight(0, 0.0);
  // A bare pane has no parent to revalidate it, so the test asks itself.
  narrow_pane->invalidate();
  narrow_pane->validate();
  drain();
  CHECK(narrow_table->get_total_width() == 16 * cell);
  CHECK(narrow_pane->get_horizontal_scroll_bar()->is_visible());
  narrow_columns->set_column_weight(0, 1.0);
  narrow_pane->invalidate();
  narrow_pane->validate();
  drain();
  CHECK(narrow_table->get_total_width() == 14 * cell);
  CHECK(not narrow_pane->get_horizontal_scroll_bar()->is_visible());

  // ---- flexible rows: a fixed row and content rows keep their height, the
  // weighted rows share the rest ----
  auto row_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "fixed" },
      { "a" },
      { "b" },
      { "content" },
  });
  row_model->set_row_rule(0, TableRow { 3, 0 });
  row_model->set_row_rule(1, TableRow { 0, 1 });
  row_model->set_row_rule(2, TableRow { 0, 2 });
  auto row_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Value", 8, { } },
  });
  auto row_table = make_component<Table>();
  row_table->set_model(row_model);
  row_table->set_column_model(row_columns);

  CHECK(row_table->get_row_height(0) == 3 * row_height);
  CHECK(row_table->get_row_height(1) == row_height);
  CHECK(row_table->get_row_height(3) == row_height);
  row_table->fit_to_height(10 * row_height);
  CHECK(row_table->get_row_height(1) == 2 * row_height);
  CHECK(row_table->get_row_height(2) == 3 * row_height);
  CHECK(row_table->get_preferred_size().height == 10 * row_height);
  row_table->fit_to_height(12 * row_height);
  CHECK(row_table->get_row_height(1) == 3 * row_height);
  CHECK(row_table->get_row_height(2) == 4 * row_height);
  CHECK(row_table->get_preferred_size().height == 12 * row_height);

  // A manual row resize moves the weighted row's share like the column form.
  row_table->resize_row(1, 1);
  CHECK(row_table->get_row_height(1) == 4 * row_height);
  CHECK(row_table->get_row_height(2) == 3 * row_height);
  CHECK(row_table->get_preferred_size().height == 12 * row_height);

  // A target below the floors leaves the rows there and the table taller.
  row_table->fit_to_height(5 * row_height);
  CHECK(row_table->get_preferred_size().height == 7 * row_height);

  // Clearing the fit restores the content heights; a fixed row keeps its own.
  row_table->fit_to_height(0);
  CHECK(row_table->get_row_height(0) == 3 * row_height);
  CHECK(row_table->get_row_height(1) == row_height);
  CHECK(row_table->get_row_height(3) == row_height);

  // A sort moves the display row but keeps the rule with its model row.
  auto sort_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "b" },
      { "a" },
      { "c" },
  });
  sort_model->set_row_rule(0, TableRow { 2, 0 });
  auto sort_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Value", 4, { } },
  });
  auto sorted = make_component<Table>();
  sorted->set_model(sort_model);
  sorted->set_column_model(sort_columns);
  sorted->set_sort_key(Table::SortKey { 0, false });
  CHECK(sorted->get_row_height(1) == 2 * row_height);

  // ---- a pane sizes the rows to its own height while the floors fit ----
  row_model->set_row_rule(1, TableRow { 0, 1 });
  row_model->set_row_rule(2, TableRow { 0, 2 });
  auto row_pane = make_component<ScrollPane>();
  row_pane->set_viewport_view(row_table);
  row_pane->set_bounds(0, 0, 20, 9);
  row_pane->validate();
  drain();
  auto row_viewport = row_pane->get_viewport();
  CHECK(row_table->get_height() == row_viewport->get_height());
  CHECK(row_table->get_preferred_size().height == row_viewport->get_height());
  CHECK(row_table->get_row_height(1) == 2 * row_height);
  CHECK(row_table->get_row_height(2) == 2 * row_height);
  row_pane->set_bounds(0, 0, 20, 12);
  row_pane->validate();
  drain();
  CHECK(row_table->get_row_height(1) == 3 * row_height);
  CHECK(row_table->get_row_height(2) == 4 * row_height);
  CHECK(row_table->get_preferred_size().height == row_viewport->get_height());

  // A content row pins to a fixed height when resized.
  row_model->set_row_rule(3, TableRow { });
  CHECK(row_table->get_row_height(3) == row_height);
  row_table->resize_row(3, 1);
  CHECK((row_model->get_row_rule(3) == TableRow { 2, 0 }));
  CHECK(row_table->get_row_height(3) == 2 * row_height);

  // ---- cell spans: the anchor owns the merged face and every gesture ----
  auto span_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "a0", "b0", "c0", "d0" },
      { "a1", "b1", "c1", "d1" },
      { "a2", "b2", "c2", "d2" },
      { "a3", "b3", "c3", "d3" },
  });
  span_model->set_cell_span(TableSpan { 1, 1, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER });
  auto span_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "A", 5, { } },
      { "B", 6, { } },
      { "C", 7, { } },
      { "D", 8, { } },
  });
  auto span_table = make_component<Table>();
  span_table->set_model(span_model);
  span_table->set_column_model(span_columns);
  auto span_cell = span_table->get_cell_width();

  // The block adds the covered columns and rows, including the inner
  // separator cells and row bands.
  CHECK(span_table->get_span_count() == 1);
  CHECK((span_table->get_cell_span(2, 2) == TableSpan { 1, 1, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER }));
  auto span_bounds = span_table->get_cell_bounds(1, 1);
  CHECK(span_bounds.x == 5 * span_cell);
  CHECK(span_bounds.width == (6 + 7) * span_cell);
  CHECK(span_bounds.y == span_table->get_row_y(1));
  CHECK(span_bounds.height == span_table->get_row_y(3) - span_table->get_row_y(1));
  CHECK(span_table->get_cell_bounds(2, 2).empty());
  CHECK(span_table->is_cell_covered(2, 2));
  CHECK(not span_table->is_cell_covered(1, 1));
  CHECK((span_table->get_span_anchor(2, 2) == std::optional<TableCell> { TableCell { 1, 1 } }));
  CHECK(not span_table->get_span_anchor(0, 0));
  CHECK((span_table->get_cell_at(span_bounds.x + 1, span_bounds.y + 1) == TableCell { 1, 1 }));
  CHECK(span_table->get_cell_text_width(1, 1) > span_table->get_cell_text_width(0, 0));
  span_table->select_cell(2, 2);
  CHECK((span_table->get_selection_model()->get_selected_cell() == TableCell { 1, 1 }));

  // Arrow keys leave the block by its extent and come back to its anchor.
  auto span_frame = make_component<Frame>();
  span_frame->set_size(screen.get_size());
  auto span_pane = make_component<ScrollPane>();
  span_frame->add(span_pane);
  span_pane->set_viewport_view(span_table);
  span_frame->set_visible(true);
  span_table->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  span_table->select_cell(1, 1);
  dispatch_key(span_frame, KeyEvent::VK_RIGHT);
  CHECK((span_table->get_selection_model()->get_selected_cell() == TableCell { 1, 3 }));
  dispatch_key(span_frame, KeyEvent::VK_LEFT);
  CHECK((span_table->get_selection_model()->get_selected_cell() == TableCell { 1, 1 }));
  dispatch_key(span_frame, KeyEvent::VK_DOWN);
  CHECK((span_table->get_selection_model()->get_selected_cell() == TableCell { 3, 1 }));
  dispatch_key(span_frame, KeyEvent::VK_UP);
  CHECK((span_table->get_selection_model()->get_selected_cell() == TableCell { 1, 1 }));

  // Editing a covered cell edits the anchor and the field spans the block.
  span_table->start_editing(2, 2);
  CHECK(span_table->is_editing());
  CHECK((span_table->get_edited_cell() == TableCell { 1, 1 }));
  if (auto field = span_table->get_cell_editor()->get_text_field()) {
    CHECK(field->get_width() == span_bounds.width - span_cell);
    CHECK(field->get_height() == row_height);
  }
  span_table->stop_editing(false);

  // A sort that separates the covered rows cuts the block down to its anchor;
  // restoring the order brings it back. The same holds for a column move.
  span_table->set_sort_key(Table::SortKey { 0, false });
  CHECK((span_table->get_cell_span(2, 1) == TableSpan { 2, 1, 1, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER }));
  span_table->clear_sort();
  CHECK((span_table->get_cell_span(1, 1) == TableSpan { 1, 1, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER }));
  span_table->move_column(1, 3);
  CHECK((span_table->get_cell_span(1, 3) == TableSpan { 1, 3, 2, 1, HorizontalAlignment::CENTER, VerticalAlignment::CENTER }));
  span_table->move_column(3, 1);
  CHECK((span_table->get_cell_span(1, 1) == TableSpan { 1, 1, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER }));
  span_frame->set_visible(false);

  // A colspan's preferred width is measured at the merged width and goes to
  // the anchor column; a wrapped rowspan makes its anchor row grow.
  auto auto_span_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcdefghij", "x" },
  });
  auto_span_model->set_cell_span(TableSpan { 0, 0, 1, 2 });
  auto auto_span_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "A", 0, { } },
      { "B", 0, { } },
  });
  auto_span_columns->set_column_auto_width(0, true);
  auto_span_columns->set_column_auto_width(1, true);
  auto auto_span = make_component<Table>();
  auto_span->set_model(auto_span_model);
  auto_span->set_column_model(auto_span_columns);
  CHECK(auto_span->get_column_width(0) >= 10 * auto_span->get_cell_width());
  auto auto_span_bounds = auto_span->get_cell_bounds(0, 0);
  CHECK(auto_span_bounds.width > auto_span->get_column_width(0));

  auto wrapped_span_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "abcdefgh" },
      { "" },
  });
  wrapped_span_model->set_cell_span(TableSpan { 0, 0, 2, 1 });
  auto wrapped_span_columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "T", 4, { } },
  });
  wrapped_span_columns->set_column_wrap(0, true);
  auto wrapped_span = make_component<Table>();
  wrapped_span->set_model(wrapped_span_model);
  wrapped_span->set_column_model(wrapped_span_columns);
  CHECK(wrapped_span->get_row_height(0) >= 4 * row_height);
  CHECK(wrapped_span->get_cell_bounds(0, 0).height >= 4 * row_height);

  // ---- a table nested inside the viewport's view is not the scrolled view ----
  auto nested_frame = make_component<Frame>();
  nested_frame->set_size(screen.get_size());
  auto nested_pane = make_component<ScrollPane>();
  nested_frame->add(nested_pane);
  auto host = make_component<Panel>();
  auto inner = make_component<Panel>();
  host->add(inner);
  auto nested_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "a" },
  });
  auto nested_table = make_component<Table>();
  inner->add(nested_table);
  nested_table->set_model(nested_model);
  nested_table->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "N", 4, { } },
  }));
  nested_pane->set_viewport_view(host);
  auto nested_viewport = nested_pane->get_viewport();
  nested_viewport->set_view_size(40, 10);
  nested_viewport->set_view_position(0, 5);
  // A pinned header would follow the view position; the nested table keeps 0.
  CHECK(nested_table->get_header_top() == 0);
  nested_viewport->set_view_position(0, 0);

  // The table's own content change must neither pin its header nor clobber the
  // document viewport size. The check runs before the pending layout pass,
  // which belongs to the pane and not to the table.
  nested_model->add_row({ "b" });
  CHECK(nested_table->get_header_top() == 0);
  CHECK(nested_viewport->get_view_size().width == 40);
  CHECK(nested_viewport->get_view_size().height == 10);
  drain();
  CHECK(nested_table->get_header_top() == 0);

  // ---- a view can keep Ctrl+Left/Right from reordering the columns ----
  auto fixed_frame = make_component<Frame>();
  fixed_frame->set_size(screen.get_size());
  auto fixed_pane = make_component<ScrollPane>();
  fixed_frame->add(fixed_pane);
  auto fixed = make_component<FixedColumnTable>();
  fixed_pane->set_viewport_view(fixed);
  fixed->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "One", 4, { } },
      { "Two", 4, { } },
  }));
  fixed_frame->set_visible(true);
  fixed->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(not fixed->is_column_reorder_enabled());
  fixed->focus_header(0);
  dispatch_key(fixed_frame, KeyEvent::VK_RIGHT, InputEvent::CTRL_DOWN);
  CHECK(fixed->get_column_model()->get_column(0).title == "One");
  CHECK(fixed->get_column_model()->get_column(1).title == "Two");
  // The plain Right still moves the header focus.
  dispatch_key(fixed_frame, KeyEvent::VK_RIGHT);
  CHECK(fixed->get_header_focused_column() == 1);
  fixed_frame->set_visible(false);

  // ---- a drag on a header boundary resizes the column beside it ----
  auto resize_frame = make_component<Frame>();
  resize_frame->set_size(screen.get_size());
  auto resize_pane = make_component<ScrollPane>();
  resize_frame->add(resize_pane);
  auto resize_model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "a", "b" },
  });
  auto resized = make_component<Table>();
  resized->set_model(resize_model);
  resized->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "A", 8, { } },
      { "B", 8, { } },
  }));
  resize_pane->set_viewport_view(resized);
  resize_frame->set_visible(true);
  drain();
  auto resize_header_y = row_height / 2;
  auto resize_boundary = resized->get_column_x(0) + resized->get_column_width(0);
  auto resize_width_before = resized->get_column_width(0);
  dispatch_press(resized, resize_boundary, resize_header_y);
  CHECK(not resized->is_header_focused());
  auto drag = MouseDragEvent { resized, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), resize_boundary + 3 * cell, resize_header_y };
  screen.notify_listeners(drag);
  auto release = MousePressEvent { resized, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON, to_modifiers(MouseEvent::LEFT_BUTTON), resize_boundary + 3 * cell, resize_header_y, false };
  screen.notify_listeners(release);
  drain();
  CHECK(resized->get_column_width(0) == resize_width_before + 3 * cell);
  // The click that ends the gesture is a resize, not a header sort.
  dispatch_click(resized, resize_boundary, resize_header_y, 1);
  CHECK(not resized->get_sort_key());
  resize_frame->set_visible(false);
  drain();

  // ---- column titles are translated, and the table can opt out ----
  auto localized = make_component<Table>();
  localized->set_column_model(std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 8, { } },
      { "Size", 6, { } },
  }));
  auto previous_locale = std::string(Messages::get_locale());
  Messages::put("table_test", "Name", "Nom");
  Messages::set_locale("table_test");
  CHECK(localized->get_column_title(0) == "Nom");
  CHECK(localized->get_column_title(1) == "Size");
  localized->set_client_property(Messages::TRANSLATABLE_PROPERTY, false);
  CHECK(localized->get_column_title(0) == "Name");
  Messages::set_locale(previous_locale);
  Messages::clear("table_test");
  drain();

  frame->set_visible(false);
}
