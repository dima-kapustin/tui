#pragma once

#include <tui++/CellValue.h>
#include <tui++/Rectangle.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace tui {

class Graphics;
class Tree;
class TreeNode;

// What one tree row is painted with. The rectangle and the text origin are in
// the tree's own coordinates, so a renderer does not translate.
//
// `value` is the model's raw value for the node and `text` its formatted text;
// both are valid only for the duration of the call, so a renderer that keeps
// either copies it. Fetching text from the same tree while using `text`
// clobbers a derived text's buffer.
struct TreeCellContext {
  Tree const &tree;
  TreeNode const &node;
  CellValue const &value;
  std::string_view text;
  Rectangle row_bounds;
  int text_x;
  // The content width the row is painted into, in screen units.
  int text_width;
  size_t row;
  size_t depth;
  bool selected;
  bool expanded;
  bool has_focus;
};

// One row's content for a renderer's size measurement. `text_width` is the
// content width the row is painted into, in screen units. `value` and `text`
// follow the same call-scoped rule as TreeCellContext.
struct TreeCellMeasure {
  Tree const &tree;
  TreeNode const &node;
  CellValue const &value;
  std::string_view text;
  int text_width;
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
  virtual int get_preferred_width(Tree const &tree, TreeNode const &node, std::string_view text) const;
  // The height the row needs at `measure.text_width`: the wrapped line count
  // for a wrapping tree, one line otherwise; never below one line.
  virtual int get_preferred_height(TreeCellMeasure const &measure) const;

  virtual void paint_cell(Graphics &g, TreeCellContext const &context) const;
};

}
