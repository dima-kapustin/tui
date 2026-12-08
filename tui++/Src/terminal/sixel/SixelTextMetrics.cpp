#include <tui++/terminal/sixel/SixelTextMetrics.h>
#include <tui++/terminal/sixel/SixelFont.h>

#include <algorithm>

namespace tui {

Rectangle SixelTextMetrics::get_glyph_bounds(char32_t ch) const {
  if (not this->glyph_font) {
    return { 0, 0, get_char_width(ch), get_line_height() };
  }
  auto size = std::max(this->font.get_size(), 1);
  auto const &mask = this->glyph_font->get(ch, size, this->font.get_style());
  return { mask.left, mask.top, mask.width, mask.height };
}

}
