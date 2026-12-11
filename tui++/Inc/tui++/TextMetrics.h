#pragma once

#include <tui++/Font.h>
#include <tui++/Dimension.h>
#include <tui++/Image.h>
#include <tui++/Rectangle.h>

#include <tui++/util/utf-8.h>
#include <tui++/util/unicode.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace tui {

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

// Measures the dimensions of a (possibly multi-line) piece of text in the
// screen's units. The base measures in terminal cells (one unit per character
// cell); a pixel backend overrides the sizes and the glyph bounds. The font is
// passed in at construction because the string size may depend on font
// properties.
class TextMetrics {
public:
  TextMetrics(const Font &font) :
      font(font) {
  }

  virtual ~TextMetrics() = default;

  // Width of the widest line of `text`.
  virtual int get_width(std::string_view text) const {
    return int(detail::max_line_glyph_width(text));
  }

  // Total height of `text` (line count times the line height); 0 for empty.
  virtual int get_height(std::string_view text) const {
    return text.empty() ? 0 : int(detail::count_lines(text) * get_line_height());
  }

  // Height of a single line.
  virtual int get_line_height() const {
    return 1;
  }

  // Width of a single character.
  virtual int get_char_width(char32_t ch) const {
    return util::unicode::glyph_width(ch);
  }

  // The ink box of `ch` in this metrics' units, relative to the pen and the
  // top of the line box:
  //
  //   - The base reports the cell: the terminal font's ink is not ours to
  //     measure, so the caller leaves the placement to the terminal.
  //   - A pixel backend reports the rasterized glyph's ink, so the caller can
  //     center the visible glyph.
  virtual Rectangle get_glyph_bounds(char32_t ch) const {
    (void)ch;
    return { 0, 0, 1, 1 };
  }

  Dimension get_size(std::string_view text) const {
    return { get_width(text), get_height(text) };
  }

  // The longest glyph prefix of `text` that fits `max_width`, followed by
  // U+2026 when anything was cut. A prefix that cannot hold the ellipsis
  // itself yields an empty string; a grapheme cluster (an emoji sequence) is
  // never split. The text is expected to be one line: a newline counts as an
  // ordinary glyph here.
  std::string elide(std::string_view text, int max_width) const {
    if (max_width <= 0) {
      return { };
    }
    if (get_width(text) <= max_width) {
      return std::string(text);
    }

    constexpr auto ELLIPSIS = std::string_view { "\xE2\x80\xA6" };
    auto ellipsis_width = get_width(ELLIPSIS);
    if (max_width < ellipsis_width) {
      return { };
    }

    auto result = std::string { };
    auto room = max_width - ellipsis_width;
    auto used = 0;
    for (auto offset = std::size_t { 0 }; offset < text.size();) {
      auto cluster = util::cluster_at(text, offset);
      if (cluster.length == 0) {
        break;
      }
      auto part = text.substr(offset, cluster.length);
      auto width = get_width(part);
      if (used + width > room) {
        break;
      }
      used += width;
      result.append(part);
      offset += cluster.length;
    }
    result.append(ELLIPSIS);
    return result;
  }

  // Size, in this metrics' units, at which `image` is drawn, fitted into the
  // bounds (0 means unlimited).
  //
  //   - The base reserves a placeholder box 40 characters wide and three lines
  //     tall, capped by the bounds.
  //   - A pixel backend overrides it with the image's own pixels.
  virtual Dimension get_image_size(Image const &image, int max_width, int max_height = 0) const {
    (void)image;
    auto natural = 40 * get_char_width('M');
    auto width = max_width > 0 ? std::min(max_width, natural) : natural;
    auto height = 3 * get_line_height();
    if (max_height > 0) {
      height = std::min(height, max_height);
    }
    return { width, height };
  }

  const Font& get_font() const {
    return this->font;
  }

protected:
  Font font;
};

}
