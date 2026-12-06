#include <tui++/table/TableCellRenderer.h>

#include <tui++/Graphics.h>

namespace tui {

void TableCellRenderer::paint_cell(Graphics &g, TableCellContext const &context) const {
  g.draw_string(context.text, context.text_x, 0);
}

}
