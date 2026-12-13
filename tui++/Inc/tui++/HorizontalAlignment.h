#pragma once

#include <cstddef>
#include <string_view>

namespace tui {

enum class HorizontalAlignment {
  LEFT,
  CENTER,
  RIGHT,
  LEADING,
  TRAILING
};

// The alignment a theme value names. LEADING/TRAILING resolve to LEFT/RIGHT,
// the directions the toolkit draws in; unknown text is `fallback`.
inline HorizontalAlignment parse_horizontal_alignment(std::string_view text, HorizontalAlignment fallback = HorizontalAlignment::LEFT) {
  auto equals = [text](std::string_view word) {
    if (text.size() != word.size()) {
      return false;
    }
    for (auto i = std::size_t { 0 }; i != text.size(); ++i) {
      auto c = text[i];
      if (c >= 'a' and c <= 'z') {
        c = char(c - 'a' + 'A');
      }
      if (c != word[i]) {
        return false;
      }
    }
    return true;
  };
  if (equals("LEFT") or equals("LEADING")) {
    return HorizontalAlignment::LEFT;
  }
  if (equals("RIGHT") or equals("TRAILING")) {
    return HorizontalAlignment::RIGHT;
  }
  if (equals("CENTER")) {
    return HorizontalAlignment::CENTER;
  }
  return fallback;
}

}

