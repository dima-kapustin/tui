#pragma once

#include <tui++/Color.h>
#include <tui++/Graphics.h>
#include <tui++/Symbols.h>
#include <tui++/Tree.h>
#include <tui++/tree/TreeCellRenderer.h>
#include <tui++/tree/TreeNode.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <memory>
#include <vector>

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

    auto indent = tree.get_indent();
    auto cell = tree.get_cell_width();
    auto foreground = selected
        ? LookAndFeel::get<Color>(&tree, "Tree.SelectionForeground", Color { WHITE_COLOR })
        : tree.get_foreground_color().value_or(Color { WHITE_COLOR });

    g.set_foreground_color(LookAndFeel::get<Color>(&tree, "Tree.HashColor", Color { 128, 128, 128 }));
    auto path = path_to(node, depth);
    for (auto k = size_t { 0 }; k + 1 < depth; ++k) {
      if (k + 1 < path.size() and has_next_sibling(path[k + 1])) {
        g.draw_char(Symbols::VERTICAL_LIGHT, int(k) * indent, bounds.y);
      }
    }

    if (depth > 0) {
      auto x = int(depth - 1) * indent;
      g.draw_char(has_next_sibling(node) ? Symbols::T_LEFT_LIGHT : Symbols::UP_AND_RIGHT_LIGHT, x, bounds.y);
      g.draw_char(Symbols::HORIZONTAL_LIGHT, x + cell, bounds.y);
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

  // Whether a later sibling follows the node under its parent. A node the
  // parent does not list (a broken chain) has no successor.
  static bool has_next_sibling(std::shared_ptr<TreeNode> const &node) {
    if (auto parent = node->get_parent()) {
      auto seen = false;
      for (auto index = size_t { 0 }; index < parent->get_child_count(); ++index) {
        if (parent->get_child(index) == node) {
          seen = true;
        } else if (seen) {
          return true;
        }
      }
    }
    return false;
  }

  // The node and its ancestors up to the root, root first. The walk is capped
  // at `depth` steps, so a chain that is shorter than the row's depth yields
  // what exists instead of overrunning.
  static std::vector<std::shared_ptr<TreeNode>> path_to(std::shared_ptr<TreeNode> const &node, size_t depth) {
    auto path = std::vector<std::shared_ptr<TreeNode>> { };
    auto current = node;
    for (auto level = size_t { 0 }; current and level <= depth; ++level) {
      path.push_back(current);
      current = current->get_parent();
    }
    std::reverse(path.begin(), path.end());
    return path;
  }
};

}
