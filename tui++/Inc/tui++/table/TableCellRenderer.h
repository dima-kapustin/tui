#pragma once

#include <tui++/Attributes.h>
#include <tui++/CellValue.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/Rectangle.h>
#include <tui++/VerticalAlignment.h>

#include <cstddef>
#include <string>
#include <string_view>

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
// copies it. Fetching text from the same table while using `text` clobbers a
// derived text's buffer.
struct TableCellContext {
  Table const &table;
  Rectangle cell_bounds;
  int text_x;
  // The content width the cell is painted into, in screen units.
  int text_width;
  size_t row;
  size_t column;
  CellValue const &value;
  std::string_view text;
  bool selected;
  bool has_focus;
  // Where the content sits inside a cell taller or wider than the text. A
  // span's anchor carries its declared alignment; an ordinary cell is
  // LEFT/TOP, which keeps a renderer's own positioning unchanged.
  HorizontalAlignment horizontal = HorizontalAlignment::LEFT;
  VerticalAlignment vertical = VerticalAlignment::TOP;
  // Extra glyph attributes the content carries (a removed row's strike, for
  // instance). The renderer passes them to every `draw_string`.
  Attributes attributes = Attribute::NONE;
};

// One cell's content for a renderer's size measurement. `text_width` is the
// content width the cell is painted into, in screen units. `value` and `text`
// follow the same call-scoped rule as TableCellContext.
struct TableCellMeasure {
  Table const &table;
  size_t row;
  size_t column;
  CellValue const &value;
  std::string_view text;
  int text_width;
};

// Draws one cell's content. The look-and-feel paints the row background, the
// selection, the grid and the column clip, then calls the renderer for the
// content. A program subclasses it for icons, colors or alignment; the column
// model can install a different renderer per column.
class TableCellRenderer {
public:
  virtual ~TableCellRenderer() = default;

  // The widest line of the text, in screen units. The default expands tabs
  // and control characters the way the painter does.
  virtual int get_preferred_width(TableCellMeasure const &measure) const;
  // The height the cell needs at `measure.text_width`: the wrapped line count
  // for a wrapping column, one line otherwise; never below one line.
  virtual int get_preferred_height(TableCellMeasure const &measure) const;

  virtual void paint_cell(Graphics &g, TableCellContext const &context) const;
};

}
