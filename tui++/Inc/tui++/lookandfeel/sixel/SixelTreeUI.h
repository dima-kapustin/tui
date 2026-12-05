#pragma once

#include <tui++/lookandfeel/TreeUI.h>

#include <tui++/Graphics.h>
#include <tui++/Symbols.h>
#include <tui++/Tree.h>
#include <tui++/tree/TreeCellRenderer.h>
#include <tui++/tree/TreeNode.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>

namespace tui::laf {

// Pixel version of the tree renderer: the guide lines and the elbow are
// drawn as lines through the middle of the indent cells, while the handle
// triangle and the text keep the text renderer's origins.
class SixelTreeUI: public TreeUI {
protected:
  void paint_row(Graphics &g, Tree const &tree, size_t row, Rectangle const &bounds, bool selected) const override {
    auto node = tree.get_node_for_row(row);
    auto depth = tree.get_row_depth(row);

    auto indent = tree.get_indent();
    auto cell = tree.get_cell_width();
    auto row_height = tree.get_row_height();
    auto foreground = selected
        ? LookAndFeel::get<Color>(&tree, "Tree.SelectionForeground", Color { WHITE_COLOR })
        : tree.get_foreground_color().value_or(Color { WHITE_COLOR });

    g.set_foreground_color(LookAndFeel::get<Color>(&tree, "Tree.HashColor", Color { 128, 128, 128 }));
    auto path = path_to(node, depth);
    for (auto k = size_t { 0 }; k + 1 < depth; ++k) {
      if (k + 1 < path.size() and has_next_sibling(path[k + 1])) {
        g.draw_vline(int(k) * indent + cell / 2, bounds.y, row_height);
      }
    }

    if (depth > 0) {
      auto x = int(depth - 1) * indent + cell / 2;
      auto mid_y = bounds.y + row_height / 2;
      auto handle_center = int(depth) * indent + cell / 2;
      // A last sibling's elbow stops at the row's middle; a continuing one
      // keeps the vertical line down to the next row.
      g.draw_vline(x, bounds.y, has_next_sibling(node) ? row_height : std::max(1, row_height / 2));
      g.draw_hline(x, mid_y, handle_center - x);
    }

    g.set_foreground_color(foreground);
    if (not node->is_leaf()) {
      auto handle = tree.is_expanded(node) //
          ? Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK //
          : Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK;
      g.draw_char(handle, int(depth) * indent, bounds.y);
    }

    tree.get_cell_renderer()->paint_cell(g, //
        TreeCellContext { tree, *node, bounds, tree.get_text_x(depth), row, depth, selected, tree.is_expanded(node), tree.is_focus_owner() });
  }
};

}
