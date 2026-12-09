#pragma once

#include <tui++/HorizontalAlignment.h>
#include <tui++/VerticalAlignment.h>

#include <cstddef>

namespace tui {

// One cell block in model coordinates: the anchor row and column and the
// rows and columns it covers. A cell in no block is a 1x1 span at itself.
// The anchor's text is placed in the merged rectangle with the alignment
// below; the covered cells keep their values but are not painted, selected
// or edited. A span is honored only while its covered rows and columns are
// contiguous in display order (see Table::get_cell_span).
struct TableSpan {
  size_t row = 0;
  size_t column = 0;
  size_t rows = 1;
  size_t columns = 1;
  HorizontalAlignment horizontal = HorizontalAlignment::LEFT;
  VerticalAlignment vertical = VerticalAlignment::TOP;

  bool operator==(TableSpan const &) const = default;

  bool is_multi_cell() const {
    return rows > 1 or columns > 1;
  }
};

// Whether two blocks share at least one cell.
inline bool spans_intersect(TableSpan const &left, TableSpan const &right) {
  return left.row < right.row + right.rows and right.row < left.row + left.rows and //
      left.column < right.column + right.columns and right.column < left.column + left.columns;
}

}
