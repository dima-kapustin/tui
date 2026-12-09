#pragma once

#include <tui++/Graphics.h>
#include <tui++/Rectangle.h>
#include <tui++/Symbols.h>
#include <tui++/tree/TreeNode.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

namespace tui::laf {

// Whether a later sibling follows the node under its parent. A node the
// parent does not list (a broken chain) has no successor.
inline bool has_next_sibling(std::shared_ptr<TreeNode> const &node) {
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
inline std::vector<std::shared_ptr<TreeNode>> tree_path(std::shared_ptr<TreeNode> const &node, size_t depth) {
  auto path = std::vector<std::shared_ptr<TreeNode>> { };
  auto current = node;
  for (auto level = size_t { 0 }; current and level <= depth; ++level) {
    path.push_back(current);
    current = current->get_parent();
  }
  std::reverse(path.begin(), path.end());
  return path;
}

// The text backend's guides: vertical glyphs down the ancestor columns and an
// elbow into the row. `row_bounds` is in the caller's coordinate space (the
// tree row, or a tree-table cell with its origin at 0); a tall row draws the
// verticals on every `line_height` line, while the elbow and its connector
// stay on the first line. An expanded node draws its own child column from the
// second line down, so the connection from its handle to the children's elbows
// spans the tall row instead of leaving a gap in it.
inline void paint_tree_guides(Graphics &g, std::shared_ptr<TreeNode> const &node, size_t depth, Rectangle const &row_bounds, int indent, int cell_width, int line_height, bool expanded) {
  auto path = tree_path(node, depth);
  line_height = std::max(1, line_height);
  for (auto y = row_bounds.y; y < row_bounds.y + row_bounds.height; y += line_height) {
    for (auto k = size_t { 0 }; k + 1 < depth; ++k) {
      if (k + 1 < path.size() and has_next_sibling(path[k + 1])) {
        g.draw_char(Symbols::VERTICAL_LIGHT, int(k) * indent, y);
      }
    }
  }
  if (expanded and not node->is_leaf()) {
    for (auto y = row_bounds.y + line_height; y < row_bounds.y + row_bounds.height; y += line_height) {
      g.draw_char(Symbols::VERTICAL_LIGHT, int(depth) * indent, y);
    }
  }
  // A tall row with a following sibling keeps the elbow's vertical through
  // the whole row, so the sibling below connects to it across the gap.
  if (depth > 0 and has_next_sibling(node)) {
    for (auto y = row_bounds.y + line_height; y < row_bounds.y + row_bounds.height; y += line_height) {
      g.draw_char(Symbols::VERTICAL_LIGHT, int(depth - 1) * indent, y);
    }
  }
  if (depth > 0) {
    auto x = int(depth - 1) * indent;
    g.draw_char(has_next_sibling(node) ? Symbols::T_LEFT_LIGHT : Symbols::UP_AND_RIGHT_LIGHT, x, row_bounds.y);
    g.draw_char(Symbols::HORIZONTAL_LIGHT, x + cell_width, row_bounds.y);
  }
}

// The sixel backend's guides: pixel lines through the middle of the indent
// cells. A last sibling's elbow stops at the elbow line; a continuing one
// keeps the vertical line down to the next row. `row_height` is the whole tall
// row (or tree-table cell), so the verticals span it. The elbow sits on the
// handle line, not the row's middle: a tall row's name and handle stay at the
// top, and a mid-row elbow would read as the next row's guide.
inline void paint_sixel_tree_guides(Graphics &g, std::shared_ptr<TreeNode> const &node, size_t depth, Rectangle const &row_bounds, int indent, int cell_width, int row_height, int line_height, bool expanded) {
  auto path = tree_path(node, depth);
  line_height = std::max(1, line_height);
  for (auto k = size_t { 0 }; k + 1 < depth; ++k) {
    if (k + 1 < path.size() and has_next_sibling(path[k + 1])) {
      g.draw_vline(int(k) * indent + cell_width / 2, row_bounds.y, row_height);
    }
  }
  if (expanded and not node->is_leaf() and row_height > line_height) {
    g.draw_vline(int(depth) * indent + cell_width / 2, row_bounds.y + line_height, row_height - line_height);
  }
  if (depth > 0) {
    auto x = int(depth - 1) * indent + cell_width / 2;
    auto elbow_y = row_bounds.y + std::min(line_height, row_height) / 2;
    auto handle_center = int(depth) * indent + cell_width / 2;
    g.draw_vline(x, row_bounds.y, has_next_sibling(node) ? row_height : std::max(1, elbow_y - row_bounds.y));
    g.draw_hline(x, elbow_y, handle_center - x);
  }
}

// The expand/collapse triangle in the indent column; the same glyph on both
// backends (the sixel tree paints only its guides as pixel lines).
inline void paint_tree_handle(Graphics &g, std::shared_ptr<TreeNode> const &node, bool expanded, size_t depth, Rectangle const &row_bounds, int indent) {
  if (node->is_leaf()) {
    return;
  }
  auto handle = expanded //
      ? Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK //
      : Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK;
  g.draw_char(handle, int(depth) * indent, row_bounds.y);
}

}
