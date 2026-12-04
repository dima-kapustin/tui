#pragma once

#include <tui++/Font.h>
#include <tui++/Dimension.h>

#include <tui++/util/utf-8.h>
#include <tui++/util/unicode.h>

#include <algorithm>
#include <string_view>

namespace tui {

// Default size of one terminal cell in the "sixel" (sixel) renderer, in
// pixels. The real size is queried from the terminal at startup (see
// SixelScreen::get_cell_width); these are only the fallback defaults.
constexpr int SIXEL_CELL_WIDTH = 16;
constexpr int SIXEL_CELL_HEIGHT = 32;

// Measures the dimensions of a (possibly multi-line) piece of text in the
// screen's units: terminal cells for the text screen, pixels for the graphic
// screen. The font is passed in at construction because the string size may
// depend on font properties.
class TextMetrics {
public:
  TextMetrics(const Font &font) :
      font(font) {
  }

  virtual ~TextMetrics() = default;

  // Width of the widest line of `text`.
  virtual int get_width(std::string_view text) const = 0;

  // Total height of `text` (line count times the line height); 0 for empty.
  virtual int get_height(std::string_view text) const = 0;

  // Height of a single line.
  virtual int get_line_height() const = 0;

  // Width of a single character.
  virtual int get_char_width(char32_t ch) const = 0;

  Dimension get_size(std::string_view text) const {
    return { get_width(text), get_height(text) };
  }

  const Font& get_font() const {
    return this->font;
  }

protected:
  Font font;
};

namespace detail {

inline std::size_t count_lines(std::string_view text) {
  auto lines = std::size_t(1);
  for (auto ch : text) {
    if (ch == '\n') {
      ++lines;
    }
  }
  return lines;
}

// Width, in glyphs, of the widest line of `text`.
inline std::size_t max_line_glyph_width(std::string_view text) {
  if (text.empty()) {
    return 0;
  }
  auto max_width = std::size_t(0);
  auto pos = std::size_t(0);
  while (true) {
    auto start = pos;
    while (pos < text.size() and text[pos] != '\n') {
      ++pos;
    }
    max_width = std::max(max_width, util::glyph_width(text.substr(start, pos - start)));
    if (pos == text.size()) {
      break;
    }
    ++pos;
  }
  return max_width;
}

}

// Measures text in terminal cells (one unit per character cell).
class CellTextMetrics: public TextMetrics {
public:
  using TextMetrics::TextMetrics;

  virtual int get_char_width(char32_t ch) const override {
    return util::unicode::glyph_width(ch);
  }

  virtual int get_line_height() const override {
    return 1;
  }

  virtual int get_width(std::string_view text) const override {
    return int(detail::max_line_glyph_width(text));
  }

  virtual int get_height(std::string_view text) const override {
    return text.empty() ? 0 : int(detail::count_lines(text) * get_line_height());
  }
};

// Measures text in pixels. The line box is twice the font size, so a font of
// size S draws a glyph S pixels wide and 2*S tall; a size-16 font fills the
// 16x32 terminal cell exactly. The sixel renderer scales its outline face so
// one advance is S pixels.
class PixelTextMetrics: public TextMetrics {
public:
  PixelTextMetrics(const Font &font) :
      TextMetrics(font) {
  }

  virtual int get_char_width(char32_t ch) const override {
    return util::unicode::glyph_width(ch) * this->font.get_size();
  }

  virtual int get_line_height() const override {
    return 2 * this->font.get_size();
  }

  virtual int get_width(std::string_view text) const override {
    return int(detail::max_line_glyph_width(text) * this->font.get_size());
  }

  virtual int get_height(std::string_view text) const override {
    return text.empty() ? 0 : int(detail::count_lines(text) * get_line_height());
  }
};

}
