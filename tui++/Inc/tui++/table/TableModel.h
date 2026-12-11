#pragma once

#include <tui++/CellFormat.h>
#include <tui++/CellValue.h>
#include <tui++/Object.h>
#include <tui++/table/TableRow.h>
#include <tui++/table/TableSpan.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace tui {

// The table's model: the rows and values a Table shows. Column count, titles
// and widths belong to the table's column model, not here.
class TableModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<TableModel> {
public:
  virtual ~TableModel() = default;

  virtual size_t get_row_count() const = 0;

  // An identity for a row that stays with the row's data across a model
  // change. The view keeps its selection on the same data by remembering this
  // value before a change and finding it again after (a sorted or filtered
  // proxy names its source row here). The default is the row index: a plain
  // model's rows are their data's identity.
  virtual std::size_t get_row_identity(std::size_t row) const {
    return row;
  }

  // The value semantics of one column. The default handles the built-in
  // CellValue types; a custom column overrides it with a CellFormat.
  virtual CellFormat const &get_column_format(size_t column) const {
    (void) column;
    return default_cell_format();
  }

  // The value of one cell, or null when the model has none. A row whose
  // stored values are shorter yields null rather than an error, so a ragged
  // model still paints a missing cell. The model owns the value; the pointer
  // is valid until the model changes or removes that value.
  virtual CellValue const *get_value_at(size_t row, size_t column) const = 0;

  // The text the view shows for a value. The default formats the value into
  // the caller's `scratch` and returns a view of it; a model with its own
  // display text returns a view of its own string and leaves the buffer alone.
  // The view is valid until the next text fetch on the same view.
  virtual std::string_view get_text_at(size_t, size_t column, CellValue const &value, std::string &scratch) const {
    get_column_format(column).format_text(value, scratch);
    return scratch;
  }

  // The value an in-place edit produces. The default keeps the cell's
  // type when the text parses as that type.
  virtual CellValue value_from_text(size_t row, size_t column, std::string_view text) const {
    auto const *value = get_value_at(row, column);
    return get_column_format(column).get_value(text, value ? *value : empty_cell_value());
  }

  // A read-only model keeps the default; DefaultTableModel edits every cell.
  virtual bool is_cell_editable(size_t row, size_t column) const {
    (void) row;
    (void) column;
    return false;
  }

  // The row's layout rule. The default sizes the row by its content. A model
  // that keeps per-row rules overrides this: the view cannot key a rule to a
  // row across an insert or a remove, because a ChangeEvent carries no index.
  virtual TableRow get_row_rule(size_t row) const {
    (void) row;
    return { };
  }

  // Stores a row's layout rule; the default ignores the write, as
  // value_changed does for a read-only model.
  virtual void set_row_rule(size_t row, TableRow rule) {
    (void) row;
    (void) rule;
  }

  // The declared cell spans, in model coordinates and in declaration order.
  // Only anchors are declared; a 1x1 span is no span. The view clamps a span
  // to the rows and columns displayed next to its anchor, so a sort or a
  // column move can shorten it. The default declares none.
  virtual size_t get_cell_span_count() const {
    return 0;
  }

  virtual TableSpan get_cell_span_at(size_t index) const {
    (void) index;
    return { };
  }

  // Declares a block at its anchor. A 1x1 declaration removes only a block
  // anchored at that cell; a larger one replaces every block it intersects.
  // The default ignores the write, as value_changed does for a read-only
  // model.
  virtual void set_cell_span(TableSpan span) {
    (void) span;
  }

  // Writes an edited value back to the model. The default is a no-op: a
  // read-only model ignores the edit; a mutable model overrides this and
  // fires the ChangeEvent that rebuilds the views.
  virtual void value_changed(size_t row, size_t column, CellValue value) {
    (void) row;
    (void) column;
    (void) value;
  }
};

}
