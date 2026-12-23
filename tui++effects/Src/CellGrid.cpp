#include <tui++/effects/CellGrid.h>

#include <tui++/CharIterator.h>

#include <algorithm>
#include <cstdint>

namespace tui::effects {

CellGrid::CellGrid(int columns, int rows) :
    columns(std::max(0, columns)),
    rows(std::max(0, rows)),
    cells(std::size_t(this->columns) * std::size_t(this->rows)) {
}

EffectCell& CellGrid::at(int column, int row) {
  if (column < 0 or row < 0 or column >= this->columns or row >= this->rows) {
    // Reset the scratch cell on every out-of-range access: a write lands
    // there and is dropped, and a later read sees an empty cell again.
    this->empty_cell = EffectCell { };
    return this->empty_cell;
  }
  return this->cells[std::size_t(row) * std::size_t(this->columns) + std::size_t(column)];
}

EffectCell const& CellGrid::at(int column, int row) const {
  static auto const EMPTY = EffectCell { };
  if (column < 0 or row < 0 or column >= this->columns or row >= this->rows) {
    return EMPTY;
  }
  return this->cells[std::size_t(row) * std::size_t(this->columns) + std::size_t(column)];
}

void CellGrid::clear() {
  std::fill(this->cells.begin(), this->cells.end(), EffectCell { });
}

void CellGrid::set_text(int column, int row, std::string_view text, std::optional<Color> foreground, std::optional<Color> background, Attributes attributes) {
  auto current_column = column;
  auto current_row = row;
  for (auto &&ch : to_chars(text)) {
    if (ch.get_code() == U'\n') {
      current_column = column;
      ++current_row;
      continue;
    }
    auto const width = std::max(1, ch.glyph_width());
    if (current_column >= 0 and current_column < this->columns and current_row >= 0 and current_row < this->rows) {
      auto &cell = this->at(current_column, current_row);
      cell.glyph = ch;
      cell.foreground = foreground;
      cell.background = background;
      cell.attributes = attributes;
      if (width == 2 and current_column + 1 < this->columns) {
        this->at(current_column + 1, current_row) = EffectCell { };
      }
    }
    current_column += width;
  }
}

}
