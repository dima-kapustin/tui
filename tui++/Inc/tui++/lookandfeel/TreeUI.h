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
    auto row_height = tree.get_row_height();
    auto row_count = tree.get_row_count();
    if (row_count == 0) {
      return;
    }

    // The clip is in the tree's local coordinates, the same space
    // get_row_bounds returns, so the visible bands are an index range.
    auto clip = g.get_clip_rect();
    auto first = size_t(std::max(0, clip.y / row_height));
    auto last = std::min(row_count, size_t(std::max(0, (clip.y + clip.height + row_height - 1) / row_height)));

    auto selected_node = tree.get_selection_model()->get_selected_node();
    for (auto row = first; row < last; ++row) {
      auto node = tree.get_node_for_row(row);
      auto bounds = tree.get_row_bounds(row);
      auto selected = node and selected_node == node;

      // The background is set for every row, not only the selected one: the
      // text backend stores it with each glyph, so a row painted after the
      // selection would otherwise keep the selection band's color.
      if (selected) {
        g.set_background_color(LookAndFeel::get<Color>(&tree, "Tree.SelectionBackground", Color { 0, 0, 128 }));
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
    auto value = tree.get_model()->get_value(node);
    auto text = tree.get_model()->get_text(node);

    auto indent = tree.get_indent();
    auto cell = tree.get_cell_width();
    auto foreground = selected
        ? LookAndFeel::get<Color>(&tree, "Tree.SelectionForeground", Color { WHITE_COLOR })
        : tree.get_foreground_color().value_or(Color { WHITE_COLOR });

    g.set_foreground_color(LookAndFeel::get<Color>(&tree, "Tree.HashColor", Color { 128, 128, 128 }));
    paint_tree_guides(g, node, depth, bounds, indent, cell);

    g.set_foreground_color(foreground);
    paint_tree_handle(g, node, tree.is_expanded(node), depth, bounds, indent);

    tree.get_cell_renderer()->paint_cell(g, //
        TreeCellContext { tree, *node, value, text, bounds, tree.get_text_x(depth), row, depth, selected, tree.is_expanded(node), tree.is_focus_owner() });
  }
};

}
