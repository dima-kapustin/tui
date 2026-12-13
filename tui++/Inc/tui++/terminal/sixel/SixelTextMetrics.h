#pragma once

#include <tui++/TextMetrics.h>

#include <memory>
#include <utility>

namespace tui {

class SixelFont;

// Measures text in pixels. The line box is twice the font size, so a font of
// size S draws a glyph S pixels wide and 2*S tall; a size-16 font fills the
// 16x32 terminal cell exactly. The sixel renderer scales its outline face so
// one advance is S pixels.
class SixelTextMetrics: public TextMetrics {
public:
  // `glyph_font` is the pixel theme's raster font; without one the metrics
  // can only report the line box as the glyph's box. The shared pointer keeps
  // the font alive while a component still holds these metrics.
  SixelTextMetrics(const Font &font, std::shared_ptr<SixelFont> glyph_font = { }) :
      TextMetrics(font), glyph_font(std::move(glyph_font)) {
  }

  virtual int get_char_width(char32_t ch) const override {
    return util::unicode::glyph_width(ch) * this->font.get_size();
  }

  virtual Rectangle get_glyph_bounds(char32_t ch) const override;

  virtual int get_line_height() const override {
    return 2 * this->font.get_size();
  }

  virtual int get_width(std::string_view text) const override {
    return int(detail::max_line_glyph_width(text) * this->font.get_size());
  }

  virtual int get_height(std::string_view text) const override {
    return text.empty() ? 0 : int(detail::count_lines(text) * get_line_height());
  }

  // Aspect-fits the image's own pixels into the bounds (0 means unlimited).
  //
  //   - Never upscales past the image's pixel size.
  //   - Never returns less than one pixel per side.
  virtual Dimension get_image_size(Image const &image, int max_width, int max_height = 0) const override {
    auto width = image.get_width();
    auto height = image.get_height();
    if (max_width > 0 and width > max_width) {
      height = std::max(1, int(std::int64_t(height) * max_width / width));
      width = max_width;
    }
    if (max_height > 0 and height > max_height) {
      width = std::max(1, int(std::int64_t(width) * max_height / height));
      height = max_height;
    }
    return { width, height };
  }

private:
  std::shared_ptr<SixelFont> glyph_font;
};

}
