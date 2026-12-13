// Tests of the glyph boxes the metrics report. The text metrics reports the
// character cell; the pixel metrics reports the ink box of the screen's raster
// font, so an indicator can be centered by its visible ink.
#include <tui++/TextMetrics.h>
#include <tui++/terminal/sixel/SixelFont.h>
#include <tui++/terminal/sixel/SixelTextMetrics.h>


#include <cassert>
#include <cstdio>
#include <memory>

void test_TextMetrics() {
  std::fprintf(stderr, "test_TextMetrics: the text cell and the pixel ink box\n");

  auto cell = tui::TextMetrics { tui::Font { } };
  auto cell_box = cell.get_glyph_bounds(U'x');
  assert(cell_box.x == 0 and cell_box.y == 0 and cell_box.width == 1 and cell_box.height == 1);

  auto font = std::make_shared<tui::SixelFont>();
  auto pixel = tui::SixelTextMetrics { tui::Font { "Monospaced", 16 }, font };
  auto const &mask = font->get(0x2610, 16, tui::Font::PLAIN);
  auto ink = pixel.get_glyph_bounds(0x2610);
  assert(ink.x == mask.left and ink.y == mask.top and ink.width == mask.width and ink.height == mask.height);

  // Without a raster font the pixel metrics can only report the line box; the
  // indicator formula then centers the line box in itself and does not move.
  auto boxed = tui::SixelTextMetrics { tui::Font { "Monospaced", 16 } };
  auto line = boxed.get_glyph_bounds(U'x');
  assert(line.x == 0 and line.y == 0);
  assert(line.width == boxed.get_char_width(U'x') and line.height == boxed.get_line_height());

  std::fprintf(stderr, "test_TextMetrics: ok\n");
}
