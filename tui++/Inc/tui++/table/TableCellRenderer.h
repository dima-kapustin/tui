#pragma once

#include <tui++/CellValue.h>
#include <tui++/Rectangle.h>

#include <cstddef>
#include <string>

namespace tui {

class Graphics;
class Table;

// What one table cell is painted with. The bounds and the text origin are in
// the cell's own coordinates: the look-and-feel hands the renderer a graphics
// clipped to the cell, so a renderer never translates or overwrites a
// neighbouring column. While the cell is edited, the bounds still cover the
// whole cell but the clip ends before its last character cell, which the
// editor leaves to the table as the delimiter.
//
// `value` is the model's raw value and `text` its formatted text; both are
// valid only for the duration of the call, so a renderer that keeps either
// copies it.
struct TableCellContext {
  Table const &table;
  Rectangle cell_bounds;
  int text_x;
  size_t row;
  size_t column;
  CellValue const &value;
  std::string const &text;
  bool selected;
  bool has_focus;
};

// Draws one cell's content. The look-and-feel paints the row background, the
// selection, the grid and the column clip, then calls the renderer for the
// content. A program subclasses it for icons, colors or alignment; the column
// model can install a different renderer per column.
class TableCellRenderer {
public:
  virtual ~TableCellRenderer() = default;

  virtual void paint_cell(Graphics &g, TableCellContext const &context) const;
};

}
