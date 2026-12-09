// Exercises the table data layer: the default row model's typed values, column
// formats and change events, the column model's widths/order and the
// single-cell selection model with its old/new event.
#include <tui++/table/DefaultTableColumnModel.h>
#include <tui++/table/DefaultTableModel.h>
#include <tui++/table/TableColumn.h>
#include <tui++/table/TableSelectionModel.h>

#include <tui++/event/TableColumnModelEvent.h>
#include <tui++/event/TableSelectionEvent.h>

#include <charconv>
#include <compare>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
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

static std::string text_at(TableModel const &model, size_t row, size_t column) {
  auto scratch = std::string { };
  return std::string(model.get_text_at(row, column, value_at(model, row, column), scratch));
}

void test_TableModel() {
  // ---- DefaultTableModel: rows, ragged values and change events ----
  auto model = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "alpha", "1" },
      { "beta" },
  });
  CHECK(model->get_row_count() == 2);
  CHECK((value_at(*model, 0, 0) == CellValue { "alpha" }));
  CHECK((value_at(*model, 0, 1) == CellValue { "1" }));
  CHECK(value_at(*model, 1, 1).empty());
  CHECK(value_at(*model, 9, 0).empty());
  CHECK(value_at(*model, 0, 9).empty());
  CHECK(model->is_cell_editable(0, 0));
  CHECK(model->is_cell_editable(1, 9));
  CHECK(not model->is_cell_editable(2, 0));

  auto changes = 0;
  model->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });

  // An edit pads a short row up to the written column and fires once. The
  // same text again is not a change.
  model->value_changed(1, 2, CellValue { "extra" });
  CHECK((value_at(*model, 1, 0) == CellValue { "beta" }));
  CHECK((value_at(*model, 1, 2) == CellValue { "extra" }));
  CHECK(changes == 1);
  model->value_changed(1, 2, CellValue { "extra" });
  CHECK(changes == 1);
  model->value_changed(9, 0, CellValue { "missing" });
  CHECK(changes == 1);

  model->add_row({ "gamma", "3" });
  CHECK(model->get_row_count() == 3);
  CHECK((value_at(*model, 2, 0) == CellValue { "gamma" }));
  CHECK(changes == 2);

  model->insert_row(0, { "first" });
  CHECK(model->get_row_count() == 4);
  CHECK((value_at(*model, 0, 0) == CellValue { "first" }));
  CHECK(changes == 3);

  model->remove_row(0);
  CHECK(model->get_row_count() == 3);
  CHECK((value_at(*model, 0, 0) == CellValue { "alpha" }));
  CHECK(changes == 4);
  model->remove_row(99);
  CHECK(changes == 4);

  model->set_rows({ { "only" } });
  CHECK(model->get_row_count() == 1);
  CHECK((value_at(*model, 0, 0) == CellValue { "only" }));
  CHECK(changes == 5);

  // ---- a row rule stays with its row through insert and remove ----
  model->add_row({ "second" });
  CHECK(changes == 6);
  model->set_row_rule(1, TableRow { 2, 1.5 });
  CHECK(changes == 7);
  CHECK((model->get_row_rule(1) == TableRow { 2, 1.5 }));
  model->set_row_rule(1, TableRow { 2, 1.5 });
  CHECK(changes == 7);
  model->insert_row(0, { "first" });
  CHECK(changes == 8);
  CHECK((model->get_row_rule(0) == TableRow { }));
  CHECK((model->get_row_rule(2) == TableRow { 2, 1.5 }));
  model->remove_row(0);
  CHECK(changes == 9);
  CHECK((model->get_row_rule(1) == TableRow { 2, 1.5 }));
  model->set_row_rule(9, TableRow { 3, 1.0 });
  CHECK(changes == 9);

  // ---- cell spans: declaration, overlap and structural shifts ----
  auto spanning = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "a" }, { "b" }, { "c" },
  });
  auto span_changes = 0;
  spanning->add_listener([&span_changes](ChangeEvent &) {
    ++span_changes;
  });
  spanning->set_cell_span(TableSpan { 0, 0, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER });
  CHECK(span_changes == 1);
  CHECK(spanning->get_cell_span_count() == 1);
  CHECK((spanning->get_cell_span_at(0) == TableSpan { 0, 0, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER }));
  spanning->set_cell_span(TableSpan { 0, 0, 2, 2, HorizontalAlignment::CENTER, VerticalAlignment::CENTER });
  CHECK(span_changes == 1);

  // A 1x1 at a covered cell clears nothing; a larger block replaces the one
  // it intersects (last write wins).
  spanning->set_cell_span(TableSpan { 1, 1, 1, 1 });
  CHECK(span_changes == 1);
  CHECK(spanning->get_cell_span_count() == 1);
  spanning->set_cell_span(TableSpan { 1, 1, 1, 2, HorizontalAlignment::RIGHT, VerticalAlignment::TOP });
  CHECK(span_changes == 2);
  CHECK((spanning->get_cell_span_at(0) == TableSpan { 1, 1, 1, 2, HorizontalAlignment::RIGHT, VerticalAlignment::TOP }));
  spanning->set_cell_span(TableSpan { 1, 1, 1, 1 });
  CHECK(span_changes == 3);
  CHECK(spanning->get_cell_span_count() == 0);

  // A row inserted inside a block grows it; one inserted at or before the
  // anchor moves the anchor. Removing the anchor drops the block; removing a
  // covered row shrinks it back to a single cell and drops it.
  spanning->set_cell_span(TableSpan { 1, 1, 2, 2 });
  CHECK(span_changes == 4);
  spanning->insert_row(2, { "inside" });
  CHECK(span_changes == 5);
  CHECK((spanning->get_cell_span_at(0) == TableSpan { 1, 1, 3, 2 }));
  spanning->remove_row(2);
  CHECK(span_changes == 6);
  CHECK((spanning->get_cell_span_at(0) == TableSpan { 1, 1, 2, 2 }));
  spanning->insert_row(1, { "before" });
  CHECK(span_changes == 7);
  CHECK((spanning->get_cell_span_at(0) == TableSpan { 2, 1, 2, 2 }));
  spanning->remove_row(2);
  CHECK(span_changes == 8);
  CHECK(spanning->get_cell_span_count() == 0);
  spanning->set_rows({ { "only" } });
  CHECK(span_changes == 9);
  CHECK(spanning->get_cell_span_count() == 0);

  // ---- typed raw values: default formatting, edit coercion and no-op edits ----
  auto typed = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { CellValue { }, true, int64_t { 42 }, 2.5, "text" },
  });
  CHECK(text_at(*typed, 0, 0).empty());
  CHECK(text_at(*typed, 0, 1) == "true");
  CHECK(text_at(*typed, 0, 2) == "42");
  CHECK(text_at(*typed, 0, 3) == "2.5");
  CHECK(text_at(*typed, 0, 4) == "text");
  CHECK((value_at(*typed, 0, 2) == CellValue { int64_t { 42 } }));

  // An edit keeps the stored alternative while the text parses as that type;
  // otherwise it becomes text.
  CHECK((typed->value_from_text(0, 2, "42") == CellValue { int64_t { 42 } }));
  CHECK((typed->value_from_text(0, 2, "abc") == CellValue { "abc" }));
  CHECK((typed->value_from_text(0, 1, "false") == CellValue { false }));
  CHECK((typed->value_from_text(0, 1, "0") == CellValue { "0" }));
  CHECK((typed->value_from_text(0, 3, "2.25") == CellValue { 2.25 }));
  CHECK((typed->value_from_text(0, 4, "42") == CellValue { "42" }));

  auto typed_changes = 0;
  typed->add_listener([&typed_changes](ChangeEvent &) {
    ++typed_changes;
  });
  typed->value_changed(0, 2, CellValue { int64_t { 42 } });
  CHECK(typed_changes == 0);
  typed->value_changed(0, 2, CellValue { int64_t { 43 } });
  CHECK(typed_changes == 1);
  CHECK((value_at(*typed, 0, 2) == CellValue { int64_t { 43 } }));
  CHECK(text_at(*typed, 0, 2) == "43");

  // ---- a column format: custom text, parsing and equality ----
  auto money = std::make_shared<DefaultTableModel>(std::vector<std::vector<CellValue>> {
      { "price", Money { 125 } },
  });
  auto money_changes = 0;
  money->add_listener([&money_changes](ChangeEvent &) {
    ++money_changes;
  });
  money->set_column_format(1, cell_format_of<Money>(money_text, parse_money, std::compare_three_way { }));
  CHECK(money_changes == 1); // the format change rebuilds the views
  CHECK(text_at(*money, 0, 1) == "1.25");
  CHECK((money->value_from_text(0, 1, "2.50") == CellValue { Money { 250 } }));
  CHECK((money->value_from_text(0, 1, "bad") == CellValue { Money { 125 } }));

  // A no-op edit is suppressed through the format's equality; a new value fires.
  money->value_changed(0, 1, CellValue { Money { 125 } });
  CHECK(money_changes == 1);
  money->value_changed(0, 1, CellValue { Money { 250 } });
  CHECK(money_changes == 2);
  CHECK((value_at(*money, 0, 1) == CellValue { Money { 250 } }));
  CHECK(text_at(*money, 0, 1) == "2.50");

  // ---- DefaultTableColumnModel: widths, titles and order ----
  auto columns = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      { "Name", 0, { } },
      { "Size", 0, { } },
  });
  CHECK(columns->get_column_count() == 2);
  CHECK(columns->get_column(0).title == "Name");
  CHECK(columns->get_column(1).title == "Size");
  CHECK(columns->get_column(2).title.empty());
  CHECK(columns->get_column(0).model_column == 0);
  CHECK(columns->get_column(1).model_column == 1);

  auto column_changes = 0;
  auto last_column_event = TableColumnModelEvent::COLUMN_CHANGED;
  columns->add_listener([&](TableColumnModelEvent &e) {
    ++column_changes;
    last_column_event = e.id;
  });

  columns->set_column_width(0, 12);
  CHECK(columns->get_column(0).width == 12);
  CHECK(column_changes == 1);
  CHECK(last_column_event == TableColumnModelEvent::COLUMN_CHANGED);
  columns->set_column_width(0, 12);
  CHECK(column_changes == 1);

  // Zero restores the title-derived width; a negative width is zero too.
  columns->set_column_width(1, 5);
  CHECK(columns->get_column(1).width == 5);
  CHECK(column_changes == 2);
  columns->set_column_width(1, 0);
  CHECK(columns->get_column(1).width == 0);
  CHECK(column_changes == 3);

  // The move is one erase and one insert; the model identity travels with
  // the column so the data moves with the title.
  columns->move_column(0, 1);
  CHECK(columns->get_column(0).title == "Size");
  CHECK(columns->get_column(1).title == "Name");
  CHECK(columns->get_column(0).model_column == 1);
  CHECK(columns->get_column(1).model_column == 0);
  CHECK(columns->get_column(1).width == 12);
  CHECK(column_changes == 4);
  CHECK(last_column_event == TableColumnModelEvent::COLUMN_MOVED);
  columns->move_column(0, 0);
  columns->move_column(0, 9);
  CHECK(column_changes == 4);

  columns->add_column(TableColumn { "Date", 0, { } });
  CHECK(columns->get_column_count() == 3);
  CHECK(columns->get_column(2).title == "Date");
  CHECK(columns->get_column(2).model_column == 2);
  CHECK(column_changes == 5);
  CHECK(last_column_event == TableColumnModelEvent::COLUMN_INSERTED);

  columns->insert_column(0, TableColumn { "Index", 0, { } });
  CHECK(columns->get_column(0).title == "Index");
  CHECK(columns->get_column(0).model_column == 3);
  CHECK(column_changes == 6);

  columns->remove_column(0);
  CHECK(columns->get_column(0).title == "Size");
  CHECK(column_changes == 7);
  CHECK(last_column_event == TableColumnModelEvent::COLUMN_REMOVED);
  columns->remove_column(99);
  CHECK(column_changes == 7);

  columns->set_column_title(0, "Bytes");
  CHECK(columns->get_column(0).title == "Bytes");
  CHECK(column_changes == 8);
  columns->set_column_title(0, "Bytes");
  CHECK(column_changes == 8);

  // A weight makes the column flexible; zero restores the fixed or content
  // sizing, and a negative weight is zero too.
  columns->set_column_weight(0, 1.5);
  CHECK(columns->get_column(0).weight == 1.5);
  CHECK(column_changes == 9);
  columns->set_column_weight(0, 1.5);
  CHECK(column_changes == 9);
  columns->set_column_weight(0, -2.0);
  CHECK(columns->get_column(0).weight == 0.0);
  CHECK(column_changes == 10);

  // An explicit model identity survives a remove/re-add; an auto-assigned
  // identity takes the first unused slot, not just the column count.
  auto manual = std::make_shared<DefaultTableColumnModel>(std::initializer_list<TableColumn> {
      TableColumn { "One", 5, { }, 4 },
  });
  CHECK(manual->get_column(0).model_column == 4);
  manual->add_column(TableColumn { "Auto", 5, { } });
  CHECK(manual->get_column(1).model_column == 0);
  auto saved = manual->get_column(1);
  manual->remove_column(1);
  manual->add_column(saved);
  CHECK(manual->get_column(1).model_column == 0);
  manual->add_column(TableColumn { "Next", 5, { } });
  CHECK(manual->get_column(2).model_column == 1);

  // ---- TableSelectionModel: one cell and its old/new event ----
  auto selection = std::make_shared<TableSelectionModel>();
  CHECK(not selection->is_selected());
  CHECK(not selection->get_selected_cell());

  auto selection_events = 0;
  auto last_old = std::optional<TableCell> { TableCell { 99, 99 } };
  auto last_new = std::optional<TableCell> { TableCell { 99, 99 } };
  selection->add_listener([&](TableSelectionEvent &e) {
    ++selection_events;
    last_old = e.old_cell;
    last_new = e.new_cell;
  });

  selection->set_selected_cell(1, 2);
  CHECK(selection->is_selected());
  CHECK((selection->get_selected_cell() == TableCell { 1, 2 }));
  CHECK(selection_events == 1);
  CHECK(not last_old);
  CHECK((last_new == TableCell { 1, 2 }));

  selection->set_selected_cell(1, 2);
  CHECK(selection_events == 1);

  selection->set_selected_cell(TableCell { 2, 0 });
  CHECK(selection_events == 2);
  CHECK((last_old == TableCell { 1, 2 }));
  CHECK((last_new == TableCell { 2, 0 }));

  selection->clear_selection();
  CHECK(not selection->is_selected());
  CHECK(selection_events == 3);
  CHECK((last_old == TableCell { 2, 0 }));
  CHECK(not last_new);

  selection->clear_selection();
  CHECK(selection_events == 3);
}
