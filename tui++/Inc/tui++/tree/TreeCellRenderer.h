#pragma once

#include <tui++/Rectangle.h>

#include <cstddef>

namespace tui {

class Graphics;
class Tree;
class TreeNode;

// What one tree row is painted with. The rectangle and the text origin are in
// the tree's own coordinates, so a renderer does not translate.
struct TreeCellContext {
  Tree const &tree;
  TreeNode const &node;
  Rectangle row_bounds;
  int text_x;
  size_t row;
  size_t depth;
  bool selected;
  bool expanded;
  bool has_focus;
};

// Draws one tree row's content. The look-and-feel paints the row background
// or selection, the guides, the elbow and the handle, then calls the renderer
// for the cell content. The default measures and paints the node's text; a
// program subclasses it to draw icons or colors.
class TreeCellRenderer {
public:
  virtual ~TreeCellRenderer() = default;

  // The text's width in the screen's units, without the indentation and the
  // handle column (the tree adds those itself).
  virtual int get_preferred_width(Tree const &tree, TreeNode const &node) const;

  virtual void paint_cell(Graphics &g, TreeCellContext const &context) const;
};

}
