#include <tui++/tree/TreeCellRenderer.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Tree.h>
#include <tui++/util/TextLayout.h>

#include <algorithm>

namespace tui {

namespace {

int line_height() {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_line_height());
  }
  return 1;
}

}

int TreeCellRenderer::get_preferred_width(Tree const &, TreeNode const &, std::string const &text) const {
  if (auto metrics = screen.get_text_metrics()) {
    return metrics->get_width(text);
  }
  return 0;
}

int TreeCellRenderer::get_preferred_height(TreeCellMeasure const &measure) const {
  auto metrics = screen.get_text_metrics();
  auto height = line_height();
  if (metrics and measure.tree.is_line_wrap()) {
    height = std::max(1, int(util::wrap_text(measure.text, measure.text_width, *metrics).size())) * height;
  }
  return height;
}

void TreeCellRenderer::paint_cell(Graphics &g, TreeCellContext const &context) const {
  auto metrics = screen.get_text_metrics();
  if (not context.tree.is_line_wrap() or not metrics) {
    g.draw_string(context.text, context.text_x, context.row_bounds.y);
    return;
  }
  auto step = line_height();
  auto y = context.row_bounds.y;
  for (auto const &line : util::wrap_text(context.text, context.text_width, *metrics)) {
    g.draw_string(line.text, context.text_x, y);
    y += step;
  }
}

}
