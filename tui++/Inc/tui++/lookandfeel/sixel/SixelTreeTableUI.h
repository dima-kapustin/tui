#pragma once

#include <tui++/lookandfeel/TreeTableUI.h>

#include <tui++/Graphics.h>
#include <tui++/lookandfeel/TreeGuide.h>

namespace tui::laf {

// Pixel version of the tree-table delegate: only the guides change, from
// glyphs to lines through the indent cells; the handle and the text keep the
// text renderer's origins.
class SixelTreeTableUI: public TreeTableUI {
protected:
  void paint_guides(Graphics &g, TreeTable const &table, size_t row, Rectangle const &cell_bounds) const override {
    if (auto node = table.get_node_at_row(row)) {
      paint_sixel_tree_guides(g, node, table.get_row_depth(row), cell_bounds, table.get_indent(), table.get_cell_width(), cell_bounds.height, table.get_row_height(), table.is_expanded(node));
    }
  }
};

}
