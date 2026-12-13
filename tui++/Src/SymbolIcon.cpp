#include <tui++/SymbolIcon.h>

#include <tui++/Graphics.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>

namespace tui {

void SymbolIcon::paint_icon(Component const *c, Graphics &g, int x, int y) const {
  g.draw_char(this->symbol, x, y);
}

int SymbolIcon::get_icon_width() const {
  // The icon is one glyph the screen's font paints, so it occupies exactly the
  // glyph's advance: a cell on the text screen and the raster cell on the
  // sixel one. A fixed width of one unit reserved a pixel beside a 16-pixel
  // glyph there, and the label overlapped the icon.
  auto const metrics = screen.get_text_metrics();
  if (not metrics) {
    return 1; // a screen still under construction has no metrics yet
  }
  auto const width = metrics->get_char_width(this->symbol.get_code());
  return width > 0 ? width : 1;
}

int SymbolIcon::get_icon_height() const {
  auto const metrics = screen.get_text_metrics();
  return metrics ? metrics->get_line_height() : 1;
}

}
