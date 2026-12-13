#include <tui++/table/TableCellRenderer.h>

#include <tui++/Graphics.h>
#include <tui++/Table.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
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

int TableCellRenderer::get_preferred_width(TableCellMeasure const &measure) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return 0;
  }
  auto width = 0;
  for (auto const &line : util::wrap_text(measure.text, 0, *metrics)) {
    width = std::max(width, line.width);
  }
  return width;
}

int TableCellRenderer::get_preferred_height(TableCellMeasure const &measure) const {
  auto metrics = screen.get_text_metrics();
  auto height = line_height();
  if (metrics and measure.table.is_cell_wrapped(measure.column)) {
    height = std::max(1, int(util::wrap_text(measure.text, measure.text_width, *metrics).size())) * height;
  }
  return height;
}

void TableCellRenderer::paint_cell(Graphics &g, TableCellContext const &context) const {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    g.draw_string(context.text, context.text_x, 0, context.attributes);
    return;
  }
  auto step = line_height();
  auto x = [&context](int width) {
    if (context.horizontal == HorizontalAlignment::CENTER) {
      return context.text_x + std::max(0, (context.text_width - width) / 2);
    }
    if (context.horizontal == HorizontalAlignment::RIGHT or context.horizontal == HorizontalAlignment::TRAILING) {
      return context.text_x + std::max(0, context.text_width - width);
    }
    return context.text_x;
  };
  auto top = [&context](int height) {
    if (context.vertical == VerticalAlignment::CENTER) {
      return std::max(0, (context.cell_bounds.height - height) / 2);
    }
    if (context.vertical == VerticalAlignment::BOTTOM) {
      return std::max(0, context.cell_bounds.height - height);
    }
    return 0;
  };

  if (not context.table.is_cell_wrapped(context.column)) {
    g.draw_string(context.text, x(metrics->get_width(context.text)), top(step), context.attributes);
    return;
  }
  auto lines = util::wrap_text(context.text, context.text_width, *metrics);
  auto y = top(int(lines.size()) * step);
  for (auto const &line : lines) {
    g.draw_string(line.text, x(line.width), y, context.attributes);
    y += step;
  }
}

}
