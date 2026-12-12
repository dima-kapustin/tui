#pragma once

#include <tui++/Color.h>
#include <tui++/Graphics.h>
#include <tui++/Tree.h>
#include <tui++/tree/TreeCellRenderer.h>
#include <tui++/tree/TreeNode.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/TreeGuide.h>

#include <algorithm>
#include <memory>

namespace tui::laf {

// Paints a Tree's visible rows on the character-cell screen: the ancestor
// guide lines, the elbow into the row, the expand/collapse triangle and the
// cell renderer's text. A guide continues past an ancestor only while a later
// sibling follows it, so the lines trace the tree instead of a plain grid.
class TreeUI: public ComponentUI {
public:
  void install_ui(std::shared_ptr<Component> const &c) override {
    LookAndFeel::install(c.get(), "Opaque", LookAndFeel::get<bool>("Tree.Opaque", true));
    LookAndFeel::install_colors(c.get(), "Tree.BackgroundColor", "Tree.ForegroundColor");
  }

  void uninstall_ui(std::shared_ptr<Component> const &c) override {
  }

protected:
  void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
    auto const &tree = static_cast<Tree const &>(*c);
    auto row_count = tree.get_row_count();
    if (row_count == 0) {
      return;
    }

    // The clip is in the tree's local coordinates, the same space
    // get_row_bounds returns, so the first visible row is the band containing
    // the clip top and the last is the first band starting at or below its
    // bottom. Rows have their own heights, so neither end is a division.
    auto clip = g.get_clip_rect();
    auto first = tree.get_row_at(std::max(0, clip.y));
    if (first < 0) {
      return;
    }
    auto selected_node = tree.get_selection_model()->get_selected_node();
    for (auto row = size_t(first); row < row_count; ++row) {
      auto node = tree.get_node_for_row(row);
      auto bounds = tree.get_row_bounds(row);
      if (bounds.y >= clip.y + clip.height) {
        break;
      }
      auto selected = node and selected_node == node;

      // The background is set for every row, not only the selected one: the
      // text backend stores it with each glyph, so a row painted after the
      // selection would otherwise keep the selection band's color.
      if (selected) {
        g.set_background_color(selection_background(tree));
        g.fill_rect(bounds);
      } else {
        g.set_background_color(tree.get_background_color());
      }
      paint_row(g, tree, row, bounds, selected);
    }
  }

  virtual void paint_row(Graphics &g, Tree const &tree, size_t row, Rectangle const &bounds, bool selected) const {
    auto node = tree.get_node_for_row(row);
    auto depth = tree.get_row_depth(row);
    auto const &value = tree.get_value(node);
    auto text = tree.get_text(node, value);

    auto indent = tree.get_indent();
    auto cell = tree.get_cell_width();
    auto foreground = selected
        ? selection_foreground(tree)
        : tree.get_foreground_color().value_or(Color { WHITE_COLOR });

    g.set_foreground_color(LookAndFeel::get<Color>(&tree, "Tree.HashColor", Color { 128, 128, 128 }));
    paint_tree_guides(g, node, depth, bounds, indent, cell, tree.get_row_height(), tree.is_expanded(node));

    g.set_foreground_color(foreground);
    paint_tree_handle(g, node, tree.is_expanded(node), depth, bounds, indent);

    tree.get_cell_renderer()->paint_cell(g, //
        TreeCellContext { tree, *node, value, text, bounds, tree.get_text_x(depth), tree.get_cell_text_width(row), row, depth, selected, tree.is_expanded(node), tree.is_focus_owner() });
  }

  // The selection follows the keyboard focus: the focused pair while the tree
  // owns it, the quieter inactive pair while another component does.
  Color selection_background(Tree const &tree) const {
    return tree.is_focus_owner()
        ? LookAndFeel::get<Color>(&tree, "Tree.SelectionBackgroundColor", Color { 0, 0, 128 })
        : LookAndFeel::get<Color>(&tree, "Tree.InactiveSelectionBackgroundColor", Color { 192, 192, 192 });
  }

  Color selection_foreground(Tree const &tree) const {
    return tree.is_focus_owner()
        ? LookAndFeel::get<Color>(&tree, "Tree.SelectionForegroundColor", Color { WHITE_COLOR })
        : LookAndFeel::get<Color>(&tree, "Tree.InactiveSelectionForegroundColor", Color { BLACK_COLOR });
  }
};

}
