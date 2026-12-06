#pragma once

#include <cstddef>
#include <memory>
#include <string>

namespace tui {

class TableCellEditor;
class TableCellRenderer;

// One displayed table column. The width is measured in character cells, so a
// live backend switch keeps the column proportions: the text backend's cell
// is one unit and the sixel cell is its pixel width. A zero width is measured
// from the title by the table; auto_width measures the title and every cell.
//
// `model_column` is the column's identity in the TableModel: the column model
// assigns it when it is UNASSIGNED and keeps it across a reorder, so moving a
// displayed column moves its data, title and renderer together. A program
// that removes and re-adds a column passes the old identity explicitly.
struct TableColumn {
  inline static constexpr size_t UNASSIGNED_MODEL_COLUMN = size_t(-1);

  std::string title;
  int width = 0;
  std::shared_ptr<TableCellRenderer> renderer;
  size_t model_column = UNASSIGNED_MODEL_COLUMN;
  // The column's own in-place editor; null uses the table's default editor.
  std::shared_ptr<TableCellEditor> editor;
  // Measure the title and every cell; `width` is ignored.
  bool auto_width = false;
  // Content cap for an auto-width column, in character cells; 0 is unlimited.
  int max_width = 0;
  // Wrap the cell text at the column's content width; the row grows to fit.
  bool wrap = false;
};

}
