#pragma once

namespace tui {

// One table row's layout rule. The default measures the row's content; a
// weight above zero makes the row flexible: the height left after the content
// and fixed rows is shared here in proportion. A fitted weighted row ignores
// its measured content and uses `height` as its floor. A row rule
// belongs to the model, which is the only owner of a row's identity across a
// sort, an insert and a remove.
struct TableRow {
  // The row's height in text lines (multiples of the table's line height); 0
  // measures the content. A non-zero height is exact and the renderer clips
  // what does not fit; a weighted row never goes below one line.
  int height = 0;
  // A weight above zero shares the table's spare height; 0 keeps the fixed
  // or content height.
  double weight = 0;

  bool operator==(TableRow const &) const = default;
};

}
