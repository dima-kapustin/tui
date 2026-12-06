#pragma once

#include <tui++/lookandfeel/TreeUI.h>

#include <tui++/Graphics.h>
#include <tui++/Tree.h>
#include <tui++/tree/TreeCellRenderer.h>
#include <tui++/tree/TreeNode.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TreeGuide.h>

namespace tui::laf {

// Pixel version of the tree renderer: the guide lines and the elbow are
// drawn as lines through the middle of the indent cells, while the handle
// triangle and the text keep the text renderer's origins.
class SixelTreeUI: public TreeUI {
protected:
  void paint_row(Graphics &g, Tree const &tree, size_t row, Rectangle const &bounds, bool selected) const override {
    auto node = tree.get_node_for_row(row);
    auto depth = tree.get_row_depth(row);
    auto value = tree.get_model()->get_value(node);
    auto text = tree.get_model()->get_text(node);

    auto indent = tree.get_indent();
    auto cell = tree.get_cell_width();
    auto row_height = tree.get_row_height();
    auto foreground = selected
        ? LookAndFeel::get<Color>(&tree, "Tree.SelectionForeground", Color { WHITE_COLOR })
        : tree.get_foreground_color().value_or(Color { WHITE_COLOR });

    g.set_foreground_color(LookAndFeel::get<Color>(&tree, "Tree.HashColor", Color { 128, 128, 128 }));
    paint_sixel_tree_guides(g, node, depth, bounds, indent, cell, row_height);

    g.set_foreground_color(foreground);
    paint_tree_handle(g, node, tree.is_expanded(node), depth, bounds, indent);

    tree.get_cell_renderer()->paint_cell(g, //
        TreeCellContext { tree, *node, value, text, bounds, tree.get_text_x(depth), row, depth, selected, tree.is_expanded(node), tree.is_focus_owner() });
  }
};

}
