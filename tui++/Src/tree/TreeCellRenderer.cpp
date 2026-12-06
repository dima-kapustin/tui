#include <tui++/tree/TreeCellRenderer.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

namespace tui {

int TreeCellRenderer::get_preferred_width(Tree const &, TreeNode const &, std::string const &text) const {
  if (auto metrics = screen.get_text_metrics()) {
    return metrics->get_width(text);
  }
  return 0;
}

void TreeCellRenderer::paint_cell(Graphics &g, TreeCellContext const &context) const {
  g.draw_string(context.text, context.text_x, context.row_bounds.y);
}

}
