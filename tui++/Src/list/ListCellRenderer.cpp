#include <tui++/list/ListCellRenderer.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

#include <algorithm>

namespace tui {

int ListCellRenderer::get_preferred_width(ListCellMeasure const &measure) const {
  if (auto metrics = screen.get_text_metrics()) {
    return metrics->get_width(measure.text);
  }
  return 0;
}

int ListCellRenderer::get_preferred_height(ListCellMeasure const &) const {
  if (auto metrics = screen.get_text_metrics()) {
    return std::max(1, metrics->get_line_height());
  }
  return 1;
}

void ListCellRenderer::paint_cell(Graphics &g, ListCellContext const &context) const {
  g.draw_string(context.text, context.text_x, 0);
}

}
