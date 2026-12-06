#pragma once

#include <tui++/CellFormat.h>
#include <tui++/CellValue.h>
#include <tui++/Object.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <cstddef>
#include <string>

namespace tui {

// Swing's TableModel: the rows and values a Table shows. Column count, titles
// and widths belong to the table's column model, not here.
class TableModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<TableModel> {
public:
  virtual ~TableModel() = default;

  virtual size_t get_row_count() const = 0;

  // The value semantics of one column. The default handles the built-in
  // CellValue types; a custom column overrides it with a CellFormat.
  virtual CellFormat const &get_column_format(size_t column) const {
    (void) column;
    return default_cell_format();
  }

  // The value of one cell. A row whose stored values are shorter yields an
  // empty value rather than an error, so a ragged model still paints.
  virtual CellValue get_value_at(size_t row, size_t column) const = 0;

  // The text the view shows for a value. The default formats the value; a
  // model with its own display text overrides it.
  virtual std::string get_text_at(size_t row, size_t column) const {
    return get_column_format(column).get_text(get_value_at(row, column));
  }

  // The value an in-place edit produces. The default keeps the cell's
  // type when the text parses as that type.
  virtual CellValue value_from_text(size_t row, size_t column, std::string text) const {
    return get_column_format(column).get_value(text, get_value_at(row, column));
  }

  // A read-only model keeps the default; DefaultTableModel edits every cell.
  virtual bool is_cell_editable(size_t row, size_t column) const {
    (void) row;
    (void) column;
    return false;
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
