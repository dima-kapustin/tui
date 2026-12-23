#pragma once

#include <tui++/lookandfeel/TableUI.h>
#include <tui++/lookandfeel/TreeGuide.h>
#include <tui++/TreeTable.h>
#include <tui++/tree/TreeNode.h>

#include <cstddef>

namespace tui::laf {

// The table delegate with tree decorations in the tree column: guides, the
// expand/collapse handle and the renderer's text at the depth-adjusted origin.
// The text backend draws the guides as glyphs; the sixel subclass overrides
// paint_guides with pixel lines.
class TreeTableUI: public TableUI {
protected:
  void key_pressed(KeyEvent &e) override;
  void mouse_pressed(MousePressEvent &e) override;
  void mouse_clicked(MouseClickEvent &e) override;

  void paint_cell(Graphics &g, Table const &table, size_t row, size_t column, Rectangle const &cell_bounds, bool selected) const override {
    auto const &tree_table = static_cast<TreeTable const &>(table);
    if (column != tree_table.get_tree_column()) {
      TableUI::paint_cell(g, table, row, column, cell_bounds, selected);
      return;
    }

    auto node = tree_table.get_node_at_row(row);
    if (not node) {
      return;
    }
    auto depth = tree_table.get_row_depth(row);
    auto local_bounds = Rectangle { 0, 0, cell_bounds.width, cell_bounds.height };
    auto foreground = g.get_foreground_color();

    // The cell graphics has its origin at the cell, so the guides, the handle
    // and the text all use cell-local coordinates and stay inside the column.
    // The guides use the tree's hash color; the handle and text keep the
    // cell's foreground (selection included).
    g.set_foreground_color(LookAndFeel::get<Color>(&tree_table, "Tree.HashColor", Color { 128, 128, 128 }));
    paint_guides(g, tree_table, row, local_bounds);
    g.set_foreground_color(foreground);
    paint_tree_handle(g, node, tree_table.is_expanded(node), depth, local_bounds, tree_table.get_indent());

    auto const &value = tree_table.get_value_at(row, column);
    auto text = tree_table.get_text_at(row, column, value);
    auto has_focus = table.has_cell_focus();
    table.get_cell_renderer(column)->paint_cell(g, //
        TableCellContext { table, local_bounds, tree_table.get_cell_text_x(row, column), tree_table.get_cell_text_width(row, column), row, column, value, text, selected, has_focus });
  }

  virtual void paint_guides(Graphics &g, TreeTable const &table, size_t row, Rectangle const &cell_bounds) const {
    if (auto node = table.get_node_at_row(row)) {
      paint_tree_guides(g, node, table.get_row_depth(row), cell_bounds, table.get_indent(), table.get_cell_width(), table.get_row_height(), table.is_expanded(node));
    }
  }
};

}
