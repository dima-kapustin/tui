#pragma once

#include <cctype>
#include <optional>
#include <string_view>

namespace tui {

// A unit-less spacing a theme value may name: a small scale of the screen's
// cells, resolved by the component that reads it, so the same theme text
// spaces equally on the text and the pixel backend. The sixel cell is the
// glyph box there, which makes MEDIUM a pixel gap instead of a count.
enum class Spacing {
  NONE = 0,
  NARROW = 1,
  MEDIUM = 2,
  WIDE = 3
};

// The theme spelling (case-insensitive): NONE, NARROW, MEDIUM or WIDE.
inline std::optional<Spacing> parse_spacing(std::string_view text) {
  auto equals = [text](std::string_view word) {
    if (text.size() != word.size()) {
      return false;
    }
    for (auto i = size_t { 0 }; i != text.size(); ++i) {
      if (std::toupper(static_cast<unsigned char>(text[i])) != word[i]) {
        return false;
      }
    }
    return true;
  };
  if (equals("NONE")) {
    return Spacing::NONE;
  }
  if (equals("NARROW")) {
    return Spacing::NARROW;
  }
  if (equals("MEDIUM")) {
    return Spacing::MEDIUM;
  }
  if (equals("WIDE")) {
    return Spacing::WIDE;
  }
  return std::nullopt;
}

// The spacing in screen units, `unit` being one cell (the glyph box on the
// pixel backend). An unknown or missing value takes `fallback`.
inline int spacing_units(std::string_view text, int unit, Spacing fallback = Spacing::MEDIUM) {
  return int(parse_spacing(text).value_or(fallback)) * unit;
}

}
