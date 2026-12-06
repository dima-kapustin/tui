#pragma once

#include <cstddef>

namespace tui {

// One cell's position in the table's view: the visible row and the displayed
// column. The selection and the editor both address cells this way.
struct TableCell {
  size_t row = 0;
  size_t column = 0;

  bool operator==(TableCell const &) const = default;
};

}
