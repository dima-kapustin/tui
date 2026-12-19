#pragma once

#include <tui++/terminal/text/TextTheme.h>

#include <tui++/Dimension.h>
#include <tui++/terminal/sixel/SixelCell.h>
#include <tui++/terminal/sixel/SixelFont.h>
#include <tui++/terminal/sixel/SixelTextMetrics.h>

#include <functional>
#include <memory>
#include <utility>

namespace tui {

// Theme installed alongside the "sixel" terminal. Its built-in defaults are a
// Zed/One Dark-like scheme with the pixel metrics of the graphic screen:
// the cell size is part of the theme's input, so the font, the insets and the
// other cell-derived pixel metrics scale with it. The theme also owns the
// raster font and text metrics derived from those values, so a theme selected
// for a preview carries its own font while the installed theme keeps its own.
class SixelTheme: public TextTheme {
public:
  // A theme asks the look-and-feel for its raster font, so themes with the
  // same antialiasing and stem darkening share one glyph cache.
  using GlyphFontProvider = std::function<std::shared_ptr<SixelFont>(int levels, int stem_darkening)>;

private:
  Dimension cell_size;
  GlyphFontProvider glyph_font_provider;
  std::shared_ptr<SixelFont> glyph_font;
  std::shared_ptr<TextMetrics> text_metrics;

public:
  explicit SixelTheme(Dimension cell_size = Dimension { SIXEL_CELL_WIDTH, SIXEL_CELL_HEIGHT }, GlyphFontProvider glyph_font_provider = { }) :
      cell_size(cell_size),
      glyph_font_provider(std::move(glyph_font_provider)) {
  }

  std::shared_ptr<TextMetrics> get_text_metrics() const {
    return this->text_metrics;
  }

  std::shared_ptr<SixelFont> get_glyph_font() const {
    return this->glyph_font;
  }

protected:
  virtual void init() override;
  virtual void finalize() override;
};

}
