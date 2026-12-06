#pragma once

#include <tui++/CellValue.h>
#include <tui++/Rectangle.h>

#include <cstddef>
#include <string>

namespace tui {

class Graphics;
class Tree;
class TreeNode;

// What one tree row is painted with. The rectangle and the text origin are in
// the tree's own coordinates, so a renderer does not translate.
//
// `value` is the model's raw value for the node and `text` its formatted text;
// both are valid only for the duration of the call, so a renderer that keeps
// either copies it.
struct TreeCellContext {
  Tree const &tree;
  TreeNode const &node;
  CellValue const &value;
  std::string const &text;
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
// for the cell content. The default measures and paints the node's formatted
// text; a program subclasses it to draw icons or colors.
class TreeCellRenderer {
public:
  virtual ~TreeCellRenderer() = default;

  // The width of the formatted text in the screen's units, without the
  // indentation and the handle column (the tree adds those itself). The node
  // stays available for an icon or a marker the renderer measures beside it.
  virtual int get_preferred_width(Tree const &tree, TreeNode const &node, std::string const &text) const;

  virtual void paint_cell(Graphics &g, TreeCellContext const &context) const;
};

}
