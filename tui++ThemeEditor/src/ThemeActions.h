#pragma once

#include <tui++/Char.h>

#include <cstddef>
#include <vector>

namespace editor {

class ThemeItemNode;

// The command a row's hover overlay offers. The set depends on the row: a
// block or property can add a property to its block, a global declaration can
// be renamed and removed, a component's inline Border/Shadow/Margin can be
// removed, and an own property can be reverted.
enum class RowAction {
  ADD_PROPERTY,
  RENAME,
  REMOVE_DECLARATION,
  REVERT_PROPERTY,
  REMOVE_BORDER,
  REMOVE_SHADOW,
  REMOVE_INSETS
};

struct RowActionButton {
  RowAction action;
  tui::Char glyph;
};

// The actions offered on `item`'s row, in draw order (left to right). The add
// action is last so it keeps a fixed position; nearly every row offers it.
std::vector<RowActionButton> row_actions(ThemeItemNode const *item);

// The tree-column overlay layout: one cell of padding and the column's
// separator cell stay free at the right, and the glyphs are one cell apart.
// All positions are in screen units from the cell's left edge.
inline int row_action_right(int cell_width, int unit) {
  return cell_width - 2 * unit;
}

inline int row_action_start(int cell_width, int unit, size_t count) {
  return row_action_right(cell_width, unit) - int(2 * (count - 1)) * unit;
}

}
