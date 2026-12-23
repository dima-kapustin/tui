#pragma once

#include <tui++/Attributes.h>
#include <tui++/Char.h>
#include <tui++/Color.h>
#include <tui++/Dimension.h>

#include <optional>
#include <string_view>
#include <vector>

namespace tui::effects {

// One cell of a CellGrid: the glyph and the optional colors and attributes it
// is drawn with. An empty cell paints nothing, so the content beneath the
// view shows through there.
struct EffectCell {
  Char glyph { ' ' };
  std::optional<Color> foreground;
  std::optional<Color> background;
  Attributes attributes { };

  bool is_empty() const {
    return this->glyph.get_code() == U' ' and not this->background and not this->attributes;
  }

  bool operator==(EffectCell const &) const = default;
};

// A grid of EffectCells an effect transforms in place. Effects address cells
// by column and row, and TextEffectView paints the grid on either backend.
class CellGrid {
public:
  CellGrid() = default;
  CellGrid(int columns, int rows);

  int get_columns() const {
    return this->columns;
  }

  int get_rows() const {
    return this->rows;
  }

  Dimension get_size() const {
    return { this->columns, this->rows };
  }

  // A cell outside the grid reads as an empty cell and accepts writes that
  // are dropped, so effects can sample neighbours without bounds checks.
  EffectCell& at(int column, int row);
  EffectCell const& at(int column, int row) const;

  // Resets every cell to empty, keeping the grid's size.
  void clear();

  // Writes `text` starting at (column, row); a newline returns to `column` on
  // the next row. A wide glyph advances two columns and resets the cell after
  // it, which the view paints as the glyph's continuation.
  void set_text(int column, int row, std::string_view text, std::optional<Color> foreground = std::nullopt, std::optional<Color> background = std::nullopt, Attributes attributes = Attributes::NONE);

private:
  int columns = 0;
  int rows = 0;
  std::vector<EffectCell> cells;
  EffectCell empty_cell;
};

}
